// a state saved in one core and loaded in a new one must continue identically
const fs = require('fs'), path = require('path'); const { N64GPU, startCore } = require('../../core/gpu.js');
(async () => {
  const [rom, at = 90, more = 60] = process.argv.slice(2).map((v, i) => i ? +v : v);
  const { create, globals } = await import('webgpu'); Object.assign(globalThis, globals); globalThis.dawn = create([]);
  const shaders = JSON.parse(fs.readFileSync(__dirname + '/../../core/rdp/out/shaders.json')), dir = __dirname + '/../../core/out', data = fs.readFileSync(rom);
  const start = async () => { const gpu = await N64GPU.create(dawn, shaders); const core = await startCore(require(dir + '/core.js'), { wasmBinary: fs.readFileSync(dir + '/core.wasm'), print() {}, printErr: s => console.error(s) }, gpu);
    core.HEAPU8.set(data, core._web_rom(data.length) >>> 0); core._web_load(0, 1); core._web_recompiler(1); core._web_power(); core.gpu_ = gpu; return core; };
  const end = async core => { await core.sync(); const c = core.gpu_.frame ? await core.gpu_.capture() : { data: [] }; return (core._web_checksum(1) >>> 0).toString(16) + ':' + require('crypto').createHash('md5').update(Buffer.from(c.data)).digest('hex').slice(0, 8); };
  const a = await start(); for (let i = 0; i < at; i++) await a.run();
  let t = performance.now(); const n = await a.state_save(); const ts = performance.now() - t; const q = a._web_state_data(0) >>> 0, state = a.HEAPU8.slice(q, q + n);
  const b = await start(); for (let i = 0; i < 7; i++) await b.run(); t = performance.now(); b.HEAPU8.set(state, b._web_state_data(n) >>> 0); const r = await b.state_load(); const tl = performance.now() - t;
  const look = (x, y, what) => { x._web_rollback(1); y._web_rollback(1); for (let n = 0; x._web_blob(n); n++) { const pa = x._web_blob(n) >>> 0, pb = y._web_blob(n) >>> 0, z = x._web_blob_size(n) >>> 0, d = []; for (let i = 0; i < z; i++) if (x.HEAPU8[pa + i] != y.HEAPU8[pb + i]) d.push(i); if (d.length) console.log(what, `blob ${n} (${z}): ${d.length} bytes at ${d.slice(0, 24)}: ${d.slice(0, 8).map(i => x.HEAPU8[pa + i] + '/' + y.HEAPU8[pb + i])}`); } };
  look(a, b, 'saver against fresh'); const c = await start(); for (let i = 0; i < 200; i++) { c.HEAPU32[c._web_pads() >>> 2] = i % 40 < 4 ? 0x90000000 : 0; await c.run(); } c._web_power(); c.HEAPU8.set(state, c._web_state_data(n) >>> 0); await c.state_load(); look(c, b, 'used against fresh');
  let d1 = -1, d2 = -1; for (let i = 0; i < more; i++) { for (const k of [a, b, c]) { k.HEAPU32[k._web_pads() >>> 2] = 0; await k.run(); } if (d1 < 0 && a._web_checksum(0) != b._web_checksum(0)) d1 = i; if (d2 < 0 && c._web_checksum(0) != b._web_checksum(0)) d2 = i; } console.log('saver and fresh differ after', d1, 'used and fresh after', d2); process.exit(0);
})().catch(e => { console.error(e); process.exit(1); });
