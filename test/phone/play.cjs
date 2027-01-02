// Runs on the ARM phone that setup.sh makes: plays Swirlwind without drawing, as in the one-minute check, and marks
// the fields that count. By then the game is on and the browser's engine is done with the code that is needed.
// play.cjs first count
const fs = require('fs');
const path = require('path');
const { startCore } = require('../../core/gpu.js');
const { Check } = require('../../app/hand.js');
const root = path.join(__dirname, '../..');
const [first, count] = process.argv.slice(2).map(Number);

(async () => {
  const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
  const core = await startCore(require('../../core/out/core.js'), { wasmBinary, print() {}, printErr() {} });
  // One ARM instruction reaches what lies below 32 KB: there the registers of both processors have to be (core/build.sh).
  if (core._web_reach() >= 32768) throw new Error(`The registers have moved out of reach, up to ${core._web_reach()}.`);
  const rom = fs.readFileSync(process.env.ROM || path.join(root, 'game/swirlwind.z64'));
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  core._web_clock(0);
  for (let p = 0; p < 4; p++) core._web_port(p, Check.ports[p]);
  core._web_recompiler(1);
  core._web_power();
  let field = 0;
  const run = fields => {
    for (const end = field + fields; field < end; field++) {
      for (let p = 0; p < 4; p++) core.HEAPU32[(core._web_pads() >>> 2) + p] = Check.hand(field, p);
      core._web_run();
      core._web_audio_count();
    }
  };
  const mark = () => process.kill(process.pid, 0);
  run(first);
  await new Promise(done => setTimeout(done, 3000));
  run(20);
  mark();
  run(count);
  mark();
  console.log('memory', core._web_checksum(1) >>> 0);
  process.exit(0);
})();
