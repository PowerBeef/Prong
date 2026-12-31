// temporary: where does Direct3D in software fall over on Windows on ARM?
const fs = require('fs'), path = require('path'), { N64GPU, startCore } = require('../core/gpu.js'), { Check } = require('../app/hand.js');
let armLast = 0; const say = (...a) => fs.writeSync(1, a.join(' ') + '\n');
(async () => {
  const flags = process.argv.slice(2).filter(a => !a.startsWith('no:')), off = process.argv.slice(2).filter(a => a.startsWith('no:')).map(a => a.slice(3));
  const { create, globals } = await import('webgpu'); Object.assign(globalThis, globals);
  const gpuApi = create(flags); say('flags', flags.join(' '));
  const a = await gpuApi.requestAdapter(); say('adapter', a && [a.info.vendor, a.info.architecture, a.info.description].join(' '));
  const shaders = JSON.parse(fs.readFileSync(path.join(__dirname, '../core/rdp/out/shaders.json')));
  for (const k of off) shaders[k] = '@compute @workgroup_size(8,8) fn main() {}'; say('left out', off.join(' '));
  const d = await a.requestDevice(); d.lost.then(i => say('LOST', i.reason, i.message)); d.addEventListener('uncapturederror', e => say('ERROR', e.error.message));
  for (const [k, code] of Object.entries(shaders)) {
    if (!/@compute/.test(code)) continue;
    say('compiling', k); const t = performance.now();
    await d.createComputePipelineAsync({ layout: 'auto', compute: { module: d.createShaderModule({ code }), entryPoint: 'main' } }).then(() => say('  fine', (performance.now() - t).toFixed(0), 'ms'), e => say('  refused', e.message));
  }
  d.destroy();
  const gpu = await N64GPU.create(gpuApi, shaders); say('renderer ready', gpu.openMs.toFixed(0), 'ms');
  const core = await startCore(require('../core/out/core.js'), { wasmBinary: fs.readFileSync(path.join(__dirname, '../core/out/core.wasm')), print() {}, printErr: s => say(s) }, gpu); say('core ready, jspi', core.jspi);
  const rom = fs.readFileSync(path.join(__dirname, '../demo/bumper.z64')); core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0); core._web_load(0, 1); core._web_clock(0); core._web_recompiler(+(process.env.TRANSLATE ?? 1)); core._web_power();
  for (let i = 0; i < 400; i++) { core.HEAPU32[core._web_pads() >>> 2] = Check.hand(i, 0); armLast = gpu.stats.passes; await core.run(); core._web_audio_count(); await gpu.queue.onSubmittedWorkDone(); if (gpu.stats.passes && gpu.stats.passes != armLast || i % 20 == 0) say('field', i, 'passes', gpu.stats.passes, 'tiles', gpu.stats.tiles, 'filtered', gpu.stats.filtered); }
  await core.sync(); say('memory', (core._web_checksum(1) >>> 0)); process.exit(0);
})().catch(e => { say('FAIL', e.stack); process.exit(1); });
