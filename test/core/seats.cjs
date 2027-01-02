// Swirlwind online: every player gets a picture of their own, and what nobody will see is not even drawn. Two consoles play
// the same race for the two players, and the second one often works as it does when it corrects a guess. Whatever they draw,
// the race has to stay the same on both, which the game tells with a checksum of its own (game/main.c).
const fs = require('fs');
const path = require('path');
const { N64GPU, startCore } = require('../../core/gpu.js');

const root = path.join(__dirname, '../..');
const rom = fs.readFileSync(path.join(root, 'game/swirlwind.z64'));
const A = 0x80000000;
const Fields = 1700;
const Pick = 2; // the screen where everybody chooses a marble, and the one of the race
const Drive = 5;

async function start() {
  globalThis.dawn ??= require('./dawn.cjs');
  const gpu = await N64GPU.create(dawn, JSON.parse(fs.readFileSync(path.join(root, 'core/rdp/out/shaders.json'))));
  delete require.cache[require.resolve('../../core/out/core.js')]; // each console gets its own
  const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
  const core = await startCore(require('../../core/out/core.js'), { wasmBinary, print() {}, printErr: s => console.error(s) }, gpu);
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  for (let p = 0; p < 2; p++) core._web_port(p, 1);
  core._web_clock(0);
  core._web_recompiler(1);
  core._web_power();
  return { core, gpu, ms: 0, tiles: 0 };
}

(async () => {
  const two = [await start(), await start()];
  let bad = 0;
  const ok = (name, good, what = '') => {
    console.log(good ? 'ok  ' : 'FAIL', name, good ? '' : what);
    if (!good) bad++;
  };
  ok('the cartridge has the letter box', two.every(k => k.core._web_mail(0)));
  let seed = 7,
    hidden = 0,
    unseen = 0,
    pads = [0, 0],
    apart = 0,
    raced = 0;
  const dice = n => (seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) % 65521 % n;
  const word = (k, at) => k.core.HEAPU32[((k.core._web_rdram() >>> 0) + at) >>> 2] >>> 0;
  for (let f = 1; f <= Fields; f++) {
    const seen = word(two[0], 0x308),
      screen = seen & 255;
    // through the menus with the first controller, the second one is there where it is needed, and then all kinds of things
    if (screen != Drive) pads = [0, 1].map(p => (f > 200 && f % 40 < 6 && (!p || screen == Pick) ? A : 0));
    else if (f % 15 == 0) pads = [0, 1].map(() => (dice(3) ? 0 : A) | (dice(3) ? 0 : 0x40000000) | (dice(4) ? 0 : 0x20000000) | ((((dice(3) - 1) * 70) & 255) << 8) | (dice(5) ? 80 : 0));
    hidden = hidden ? hidden - 1 : dice(6) ? 0 : 1 + dice(7);
    for (const [seat, k] of two.entries()) {
      k.core._web_mail(0x8000 | (seat << 8) | (seat ? hidden : 0));
      for (let p = 0; p < 4; p++) k.core.HEAPU32[(k.core._web_pads() >>> 2) + p] = pads[p] || 0;
      const t = performance.now();
      await k.core.run();
      if (seat && hidden) (k.ms += performance.now() - t), unseen++;
      k.core._web_audio_count();
      if (f % 2) await k.gpu.queue.onSubmittedWorkDone();
    }
    if (word(two[0], 0x300) != word(two[1], 0x300)) apart++;
    if (screen == Drive && seen >> 16 == 2 && ((seen >> 8) & 255) == 3) raced++;
  }
  ok('two players in a race', raced > 300, `only for ${raced} fields`);
  ok(`the same race in all ${Fields} fields`, !apart, `${apart} differ`);
  const shots = [];
  for (const k of two) shots.push(Buffer.from((await k.gpu.capture()).data));
  ok('and two different pictures of it', Buffer.compare(...shots) != 0);
  console.log(`     a field that nobody sees takes ${(two[1].ms / unseen).toFixed(1)} ms`);
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.log('FAIL', error);
  process.exit(1);
});
