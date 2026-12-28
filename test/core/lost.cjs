// The graphics device is taken away again and again, between fields and in the middle of a wait for it. The game has to go
// on, and its picture has to come back. A second console that keeps its device shows what it should look like.
// A still picture that a game has drawn only once is lost until it draws the next, so one round may differ.
// lost.cjs rom [state.gz] [nojspi] [rollback]
const fs = require('fs'), zlib = require('zlib'), { N64GPU, startCore } = require('../../core/gpu.js');
(async () => {
  const [rom, ...more] = process.argv.slice(2), state = more.find(a => a.endsWith('.gz')), noJSPI = more.includes('nojspi'), rollback = more.includes('rollback'), every = 40, rounds = 6;
  const { create, globals } = await import('webgpu'); Object.assign(globalThis, globals); globalThis.dawn = create([]);
  const shaders = JSON.parse(fs.readFileSync(__dirname + '/../../core/rdp/out/shaders.json')), dir = __dirname + '/../../core/out', data = fs.readFileSync(rom);
  const start = async () => {
    const gpu = await N64GPU.create(dawn, shaders), core = await startCore(require(dir + '/core.js'), { wasmBinary: fs.readFileSync(dir + '/core.wasm'), print() {}, printErr: s => console.error(s), noJSPI }, gpu);
    core.HEAPU8.set(data, core._web_rom(data.length) >>> 0); core._web_load(0, 1); core._web_recompiler(1); core._web_power(); if (state) { const z = zlib.gunzipSync(fs.readFileSync(state)); await core.run(); core.HEAPU8.set(z, core._web_state_data(z.length) >>> 0); if (await core.state_load()) throw new Error('state'); } if (rollback) core._web_rollback(1); return { core, gpu };
  };
  const a = await start(), b = await start(), bright = d => d ? d.data.reduce((s, v, i) => i % 4 == 3 ? s : s + v, 0) / (d.data.length * .75) : -1; let losses = 0, first = -1, healed = 0, bad = 0, last = false;
  const field = async (x, i) => { x.core.HEAPU32[x.core._web_pads() >>> 2] = i % 90 > 60 && i % 90 < 66 ? 0x80000000 : 0; if (rollback) await x.core.snapshot(i); return x.core.run(); };
  for (let i = 0; i < every * rounds; i++) {
    await field(a, i); const n = i / every | 0, cut = i % every == 20 + n; if (cut && (rollback || n % 2 == 0)) b.gpu.device.destroy(); // before the field
    const r = field(b, i); if (cut && n % 2 && !rollback) { await Promise.resolve(); b.gpu.device.destroy(); } await r; if (cut) await new Promise(r => setTimeout(r, 5));
    if (b.gpu.lost) { losses++; const t = performance.now(); b.core._web_gpu_lost(); await b.gpu.open(); healed += performance.now() - t; }
    if (first < 0 && a.core._web_checksum(0) != b.core._web_checksum(0)) first = i;
    if (i % every == every - 1) { const pa = await a.gpu.capture(), pb = await b.gpu.capture(); let same = 0; if (pa && pb && pa.height == pb.height) for (let k = 0; k < pa.data.length; k += 4) if (Math.abs(pa.data[k] - pb.data[k]) + Math.abs(pa.data[k + 1] - pb.data[k + 1]) + Math.abs(pa.data[k + 2] - pb.data[k + 2]) < 24) same++; const share = same / (pa.data.length / 4); last = share > 0.97; if (!last) bad++; console.log(`field ${i + 1}: ${(share * 100).toFixed(1)}% of the picture the same, brightness ${bright(pa).toFixed(0)} and ${bright(pb).toFixed(0)}`); }
  }
  // what is kept after a loss, before the device is back, has to open again
  b.gpu.device.destroy(); await new Promise(r => setTimeout(r, 5)); await field(b, 1000); b.core._web_gpu_lost(); const n = await b.core.state_save(), q = b.core._web_state_data(0) >>> 0, kept = b.core.HEAPU8.slice(q, q + n), c = await start(); c.core.HEAPU8.set(kept, c.core._web_state_data(n) >>> 0); const r = await c.core.state_load(); for (let i = 0; i < 40; i++) await field(c, i); const pc = await c.gpu.capture();
  console.log(`${losses} losses, ${healed / losses | 0} ms each. Consoles ${first < 0 ? 'stay equal' : 'differ from field ' + first}. Kept without a device: ${r ? 'does not open, ' + r : 'opens, brightness ' + bright(pc).toFixed(0)}`); if (bad > 1 || !last || r || losses < rounds) { console.log('FAIL'); process.exit(1); } process.exit(0);
})().catch(e => { console.error('FAIL', e); process.exit(1); });
