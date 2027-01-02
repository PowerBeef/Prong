// What a picture costs an Android phone: the ARM instructions for a field of Swirlwind, counted on a make-believe
// phone (test/phone/setup.sh). Chrome on Android checks addresses in software, which no PC does, so the engine is told
// to do the same. The count hardly depends on the machine. It may not grow by more than 3% over test/phone/count.json.
// phone.cjs            compares
// phone.cjs --write    writes the file. Only after a change that is meant to change it.
const { execFileSync, spawnSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const here = path.join(__dirname, 'phone');
const phone = path.join(__dirname, 'out/phone');
const known = path.join(here, 'count.json');
const First = 1000; // in the middle of a race
const Count = 300;
const Allowed = 1.03;

execFileSync(path.join(here, 'setup.sh'), { stdio: 'inherit' });
const out = path.join(phone, 'count.txt');
const node = [path.join(phone, 'node'), '--wasm-enforce-bounds-checks', '--experimental-wasm-branch-hinting'];
const flags = ['-tb-size', '512', '-L', process.env.ARM_ROOT || '/usr/aarch64-linux-gnu', '-plugin', `${phone}/count.so,out=${out}`];
const run = spawnSync(path.join(phone, 'qemu'), [...flags, ...node, path.join(here, 'play.cjs'), First, Count], { encoding: 'utf8' });
const counted = fs.readFileSync(out, 'utf8').trim().split('\n').map(Number);
if (run.status !== 0 || counted.length != 2) {
  console.log('FAIL the phone stopped early', run.stdout, run.stderr);
  process.exit(1);
}
const million = +(counted[1] / Count / 1e6).toFixed(2);
if (process.argv.includes('--write')) fs.writeFileSync(known, JSON.stringify({ million }) + '\n');
const before = JSON.parse(fs.readFileSync(known)).million;
const good = million <= before * Allowed;
console.log(good ? 'ok  ' : 'FAIL', `${million} million ARM instructions per field, ${before} is known`);
if (million < before / Allowed) console.log('That is less than before. If it is meant to be, write it down with --write.');
process.exit(good ? 0 : 1);
