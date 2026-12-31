// The one-minute check without a browser: Bumper Stars, played by the fixed hand of app/hand.js.
// 1. The console's memory has to match app/check.json at every stop. The page compares phones with the same numbers.
// 2. What the screen shows at the same stops has to be the same, dot by dot, on every graphics card and system. The numbers
//    are in test/core/screens.json.
// 3. The amount of work may not grow by more than 5% over test/core/work.json. It doesn't depend on the machine.
// check.cjs            compares, once with JSPI and once without
// check.cjs --write    writes all three files. Only after a change that is meant to change them.
const fs = require('fs');
const path = require('path');
const { crc32 } = require('zlib');
const { N64GPU, startCore } = require('../../core/gpu.js');
const { Check } = require('../../app/hand.js');

const root = path.join(__dirname, '../..');
const known = { sums: path.join(root, 'app/check.json'), work: path.join(__dirname, 'work.json'), screens: path.join(__dirname, 'screens.json') };
const Counters = { blocks: 0, bytes: 1, rspInUse: 2, inUse: 3, stops: 4, programs: 5, lookups: 6, starts: 16 }; // web_stat() in port.cpp
const Watched = ['blocks', 'bytes', 'stops', 'starts', 'programs', 'lookups', 'passes', 'tiles', 'filtered', 'submits', 'sent', 'uploads', 'copies', 'waits'];
const Allowed = 1.05;

async function play(noJSPI) {
  const { create, globals } = await import('webgpu');
  Object.assign(globalThis, globals);
  globalThis.dawn ??= create([]);
  const { vendor, architecture, description } = (await dawn.requestAdapter())?.info || {};
  if (noJSPI) console.log('    ', ['drawn by', vendor, architecture, description].filter(Boolean).join(' '));
  const shaders = JSON.parse(fs.readFileSync(path.join(root, 'core/rdp/out/shaders.json')));
  const gpu = await N64GPU.create(dawn, shaders);
  const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
  const core = await startCore(require('../../core/out/core.js'), { wasmBinary, print() {}, printErr: s => console.error(s), noJSPI }, gpu);
  const rom = fs.readFileSync(path.join(root, 'demo/bumper.z64'));
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  core._web_rollback(0);
  core._web_clock(0);
  for (let p = 0; p < 4; p++) core._web_port(p, 1);
  core._web_recompiler(1);
  core._web_power();
  const sums = [];
  const screens = [];
  const times = [];
  for (let i = 0; i < Check.fields; i++) {
    for (let p = 0; p < 4; p++) core.HEAPU32[(core._web_pads() >>> 2) + p] = Check.hand(i, p);
    const t = performance.now();
    await core.run();
    times.push(performance.now() - t);
    core._web_audio_count();
    if (i % 2) await gpu.queue.onSubmittedWorkDone();
    if ((i + 1) % Check.every == 0) {
      await core.sync();
      sums.push(core._web_checksum(1) >>> 0);
      const shot = await gpu.capture();
      screens.push(`${shot.width} by ${shot.height}, ${crc32(shot.data).toString(16)}`);
      if (process.env.PICTURES) save(shot, i + 1);
    }
  }
  const work = { ...gpu.stats };
  for (const name in Counters) work[name] = core._web_stat(Counters[name]) >>> 0;
  times.sort((a, b) => a - b);
  if (!core.direct) delete work.starts; // Safari's engine: every function comes back, which costs less there
  return { sums, screens, work, typical: times[times.length >> 1], slow: times[Math.floor(times.length * 0.99)], jspi: core.jspi };
}

function save(shot, field) {
  // PICTURES=folder keeps what the screen shows at every stop
  const rgb = Buffer.alloc(shot.width * shot.height * 3);
  for (let i = 0; i < shot.width * shot.height; i++) for (let k = 0; k < 3; k++) rgb[i * 3 + k] = shot.data[i * 4 + k];
  fs.writeFileSync(path.join(process.env.PICTURES, field + '.ppm'), Buffer.concat([Buffer.from(`P6 ${shot.width} ${shot.height} 255\n`), rgb]));
}

(async () => {
  const write = process.argv.includes('--write');
  let bad = 0;
  const modes = typeof WebAssembly.Suspending == 'function' ? [false, true] : [true];
  if (modes.length == 1) console.log('This Node has no JSPI (it needs --experimental-wasm-jspi), so only the way without it is tested.');
  for (const noJSPI of modes) {
    const r = await play(noJSPI);
    const way = noJSPI ? 'without JSPI' : 'with JSPI';
    if (write && !noJSPI) {
      const { fields, every } = Check;
      fs.writeFileSync(known.sums, JSON.stringify({ fields, every, sums: r.sums }) + '\n');
      const work = Object.fromEntries(Watched.map(n => [n, +(r.work[n] / fields).toFixed(3)]));
      fs.writeFileSync(known.work, JSON.stringify(work, null, 2) + '\n');
      fs.writeFileSync(known.screens, JSON.stringify({ ...JSON.parse(fs.readFileSync(known.screens)), check: r.screens }, null, 1) + '\n');
    }
    const sums = JSON.parse(fs.readFileSync(known.sums)).sums;
    const same = r.sums.filter((s, i) => s === sums[i]).length;
    if (same != sums.length || r.sums.length != sums.length) bad++;
    console.log(same == sums.length ? 'ok  ' : 'FAIL', `${way}: memory the same at ${same} of ${sums.length} stops`);
    const seen = JSON.parse(fs.readFileSync(known.screens)).check;
    const right = r.screens.filter((s, i) => s === seen[i]).length;
    if (right != seen.length) bad++;
    console.log(right == seen.length ? 'ok  ' : 'FAIL', `${way}: the screen the same at ${right} of ${seen.length} stops`);
    if (!noJSPI) {
      const limits = JSON.parse(fs.readFileSync(known.work));
      for (const [name, was] of Object.entries(limits)) {
        if (!(name in r.work)) continue;
        const now = r.work[name] / Check.fields;
        const more = now > was * Allowed + 0.002;
        if (more) bad++;
        const change = was ? ` (${now >= was ? '+' : ''}${((now / was - 1) * 100).toFixed(1)}%)` : '';
        console.log(more ? 'FAIL' : 'ok  ', `${name} per field: ${now.toFixed(2)}, known ${was}${change}`);
      }
    }
    console.log(`     ${way}: a field takes ${r.typical.toFixed(1)} ms, the slowest 1% ${r.slow.toFixed(1)} ms or more`);
  }
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error('FAIL', error);
  process.exit(1);
});
