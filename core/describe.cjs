// Writes down what this core is, next to it: a short name made from its contents, and a number that changes when kept
// moments of other cores can no longer be read (web_state_layout in state.cpp). describe.cjs [folder of core.js]
const fs = require('fs');
const path = require('path');
const { createHash } = require('crypto');

(async () => {
  const dir = path.resolve(process.argv[2] || path.join(__dirname, 'out'));
  const wasmBinary = fs.readFileSync(path.join(dir, 'core.wasm'));
  const rom = fs.readFileSync(path.join(__dirname, '../demo/bumper.z64'));
  const core = await require(path.join(dir, 'core.js'))({ wasmBinary, print() {}, printErr() {} });
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  core._web_power();
  const about = {
    core: createHash('sha256').update(wasmBinary).digest('hex').slice(0, 7),
    states: (core._web_state_layout() >>> 0).toString(16).padStart(8, '0'),
  };
  fs.writeFileSync(path.join(dir, 'about.json'), JSON.stringify(about) + '\n');
  console.log(JSON.stringify(about));
})().catch(error => {
  console.error(error);
  process.exit(1);
});
