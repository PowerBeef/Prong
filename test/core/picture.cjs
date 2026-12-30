// What saves work for the graphics chip may never show.
// 1. A picture that has not changed isn't made again for the screen. A second console makes every one of them from the
//    start. Both have to show the same at every single field of Bumper Stars, and also when the screen shows the place
//    where the game is drawing, or where its processor writes.
// 2. The drawing programs that a game used are compiled before it asks for them at its next start, and draw the same.
const fs = require('fs');
const path = require('path');
const { N64GPU, startCore } = require('../../core/gpu.js');
const { Check } = require('../../app/hand.js');

const root = path.join(__dirname, '../..');
const Fields = 300;
let bad = 0;
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : seen);
};

async function open() {
  const shaders = JSON.parse(fs.readFileSync(path.join(root, 'core/rdp/out/shaders.json')));
  const gpu = await N64GPU.create(dawn, shaders);
  const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
  const core = await startCore(require('../../core/out/core.js'), { wasmBinary, print() {}, printErr: s => console.error(s) }, gpu);
  const rom = fs.readFileSync(path.join(root, 'demo/bumper.z64'));
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  core._web_clock(0);
  core._web_recompiler(1);
  core._web_power();
  return { core, gpu };
}
async function field({ core, gpu }, i, anew) {
  if (anew) core._web_picture_anew();
  core.HEAPU32[core._web_pads() >>> 2] = Check.hand(i, 0);
  await core.run();
  core._web_audio_count();
  const shot = await gpu.capture();
  return shot && gpu.frameInfo.visible ? Buffer.from(shot.data) : null;
}
const same = (a, b) => (a && b ? a.equals(b) : a === b);

(async () => {
  const { create, globals } = await import('webgpu');
  Object.assign(globalThis, globals);
  globalThis.dawn = create([]);

  const [quick, thorough] = [await open(), await open()];
  const pictures = [];
  let differ = 0;
  for (let i = 0; i < Fields; i++) {
    pictures.push(await field(quick, i));
    if (!same(pictures[i], await field(thorough, i, true))) differ++;
  }
  ok(`${Fields} pictures, ${differ} differ from those made anew`, !differ);
  const [made, all] = [quick.gpu.stats.filtered, thorough.gpu.stats.filtered];
  ok(`${made} of ${all} were made`, made < all * 0.8, 'nothing is saved');
  ok('something is to be seen', pictures.at(-1)?.some((v, i) => i % 4 != 3 && v > 60));

  const [Origin, OwnedByCPU] = [1, 1];
  const place = quick.core._web_vi(Origin) >>> 0;
  for (const c of [quick, thorough]) c.core._web_picture_pin(place);
  const seen = new Set();
  differ = 0;
  for (let i = Fields; i < Fields + 60; i++) {
    if (i % 6 == 5)
      for (const { core } of [quick, thorough]) {
        await core.sync();
        const line = place + 640 * (100 + (i % 50));
        core.HEAPU8.fill(i, (core._web_rdram() >>> 0) + line, (core._web_rdram() >>> 0) + line + 640);
        core.HEAPU8.fill(OwnedByCPU, (core._web_page_owner() >>> 0) + (line >>> 6), (core._web_page_owner() >>> 0) + ((line + 640) >>> 6));
      }
    const shown = await field(quick, i);
    seen.add(shown?.toString('latin1'));
    if (!same(shown, await field(thorough, i, true))) differ++;
  }
  ok(`${seen.size} of 60 pictures at a pinned place are different ones, ${differ} are wrong`, !differ && seen.size > 20);
  for (const c of [quick, thorough]) c.core._web_picture_pin(0);

  const list = JSON.parse(JSON.stringify(quick.gpu.drawing.uses()));
  ok(`${list.length} drawing programs were used`, list.length > 1);
  const next = await open();
  await next.gpu.drawing.expect(list);
  ok('all of them are ready at the next start', next.gpu.drawing.expected == list.length, next.gpu.drawing.expected);
  differ = 0;
  let whole = 0;
  const pick = next.gpu.drawing.pick;
  next.gpu.drawing.pick = function (...a) {
    const program = pick.apply(this, a);
    if (program === this.full.pipeline) whole++;
    return program;
  };
  for (let i = 0; i < Fields; i++) if (!same(pictures[i], await field(next, i))) differ++;
  ok(`${Fields} pictures with them, ${differ} differ`, !differ);
  ok(`the whole program was used ${whole} times`, whole < 20);

  const { drawing } = next.gpu;
  drawing.expect([]);
  ok('another game starts without them', !drawing.expected && !drawing.uses().length, drawing.expected);
  // a list that got damaged, or comes from a version of Prong with other bits
  const strange = [
    [-1, -1, -1, -1, 0],
    [1, 2, 3, 99, 9],
  ];
  await drawing.expect(strange).catch(error => ok('a strange list is taken', false, error));
  ok('a strange list does no harm', (await field(next, Fields))?.some((v, i) => i % 4 != 3 && v > 60));
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.log('FAIL', error);
  process.exit(1);
});
