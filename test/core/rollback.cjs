// checks that rolling back and running again gives exactly the state of an undisturbed run
const fs = require('fs'), path = require('path'); const { N64GPU, startCore } = require('../../core/gpu.js');
(async () => {
  const [rom, frames = 200, warm = 60] = process.argv.slice(2).map((v, i) => i ? +v : v);
  const { create, globals } = await import('webgpu'); Object.assign(globalThis, globals); globalThis.dawn = create([]);
  const shaders = JSON.parse(fs.readFileSync(__dirname + '/../../core/rdp/out/shaders.json')); if (process.env.STUB) for (const k of ['ubershader', 'tile_binning_combined', 'span_setup', 'tmem_update', 'vi_filter']) shaders[k] = '@compute @workgroup_size(8,8) fn main() {}'; const dir = __dirname + '/../../core/out', data = fs.readFileSync(rom);
  let seed = 12345; const rnd = () => (seed = Math.imul(seed, 1103515245) + 12345 >>> 0) >>> 8;
  const inputs = Array.from({ length: frames + 20 }, (_, i) => i % 7 ? 0 : 0); { let v = 0; for (let i = 0; i < inputs.length; i++) { if (rnd() % 5 == 0) v = (rnd() & 0xff000000 ^ rnd() << 8) >>> 0; inputs[i] = v; } }
  const start = async rollback => {
    const gpu = await N64GPU.create(dawn, shaders); const core = await startCore(require(dir + '/core.js'), { wasmBinary: fs.readFileSync(dir + '/core.wasm'), print() {}, printErr: s => console.error(s), noJSPI: !!process.env.NOJSPI }, gpu);
    core.HEAPU8.set(data, core._web_rom(data.length) >>> 0); core._web_load(0, 1); core._web_recompiler(1); core._web_power();
    if (process.env.LOAD) { const z = require('zlib').gunzipSync(fs.readFileSync(process.env.LOAD)); await core.run(); core.HEAPU8.set(z, core._web_state_data(z.length) >>> 0); if (await core.state_load()) throw 'state'; }
    for (let i = 0; i < warm; i++) await core.run(); core.gpu_ = gpu; if (rollback) core._web_rollback(1); return core;
  };
  const step = async (core, f, input) => { core.HEAPU32[core._web_pads() >> 2] = input; await core.run(); };
  const end = async core => { await core.sync(); const c = core.gpu_.frame ? await core.gpu_.capture() : { data: [] }; return (core._web_checksum(1) >>> 0).toString(16) + ':' + require('crypto').createHash('md5').update(Buffer.from(c.data)).digest('hex').slice(0, 8); };
  const a = await start(1), sums = []; for (let f = 0; f < frames; f++) { await a.snapshot(f); await step(a, f, inputs[f]); sums.push(a._web_checksum(0)); }
  const ea = await end(a);
  const b = await start(1); let bad = 0, rolls = 0, tSnap = 0, tRest = 0, tRun = 0, failed = 0;
  for (let f = 0; f < frames; f++) {
    let t = performance.now(); await b.snapshot(f); tSnap += performance.now() - t;
    if (f >= 8 && rnd() % 3 == 0) {
      // the last k frames were run on wrong guesses
      const k = 1 + rnd() % 7; t = performance.now(); let ok = await b.restore(f - k); if (!ok) { failed++; } else {
        for (let g = f - k; g < f; g++) { if (g > f - k) await b.snapshot(g); await step(b, g, rnd()); }       // wrong
        await b.restore(f - k); for (let g = f - k; g < f; g++) { if (g > f - k) await b.snapshot(g); await step(b, g, inputs[g]); if (b._web_checksum(0) != sums[g]) { if (bad++ < 5) console.log('mismatch after rollback at', g, 'from', f - k); } }
        await b.snapshot(f); rolls++; }
      tRest += performance.now() - t;
    }
    t = performance.now(); await step(b, f, inputs[f]); tRun += performance.now() - t; if (b._web_checksum(0) != sums[f]) { if (bad++ < 5) console.log('mismatch at', f); }
  }
  const eb = await end(b);
  console.log(path.basename(rom), `${rolls} rollbacks, ${failed} refused, ${bad} mismatches, end ${ea == eb ? 'identical' : 'DIFFERENT ' + ea + ' ' + eb}; snapshot ${(tSnap / frames).toFixed(2)} ms, frame ${(tRun / frames).toFixed(2)} ms`); process.exit(bad || ea != eb ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
