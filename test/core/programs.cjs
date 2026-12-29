// Runs PeterLemon's test programs for the processor and the RSP (public domain), and reads the PASS and FAIL words off
// their screens. No graphics device is needed. What does not pass today is written down in programs.json; anything else
// that fails, or passes less often than written there, is an error.
// RSPXBUSRDP is the one that needs a graphics device to show anything: here its screen stays black.
// programs.cjs [part of a name]    --write writes programs.json
// The programs are fetched once, into test/out/programs. PROGRAMS names another folder that has them.
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const from = 'https://github.com/PeterLemon/N64.git';
const commit = '7085543e4a19d8c539fc9e0a4d2869e788b4ed4b';
const folder = process.env.PROGRAMS || path.join(__dirname, '../out/programs');
const known = path.join(__dirname, 'programs.json');
const Fields = 200;

// The two words as they are drawn: # is a white dot, . one of the coloured background
const Words = {
  pass: `
.#####.....##.....####....####..
.##..##...####...##...#..##...#.
.######...#..#...#####...#####..
.#####...######...#####...#####.
.##......##..##..#...##..#...##.
.##......##..##...####....####..
................................
................................`,
  fail: `
.######....##....######..##.....
.##.......####.....##....##.....
.#####....#..#.....##....##.....
.##......######....##....##.....
.##......##..##..######..######.
.##......##..##..######..######.
................................
................................`,
};
const [White, Red, Green] = [1, 2, 3];
const masks = Object.entries(Words).map(([word, text]) => {
  const back = word == 'pass' ? Green : Red;
  return Uint8Array.from(text.replace(/\n/g, ''), c => (c == '#' ? White : back));
});

function programs() {
  if (!fs.existsSync(path.join(folder, 'CPUTest'))) {
    console.log('fetching the programs');
    const git = (...a) => execFileSync('git', a, { stdio: ['ignore', 'ignore', 'inherit'] });
    git('clone', '--quiet', '--filter=blob:none', '--no-checkout', from, folder);
    git('-C', folder, 'sparse-checkout', 'set', 'CPUTest', 'RSPTest');
    git('-C', folder, 'checkout', '--quiet', commit);
  }
  const walk = dir =>
    fs.readdirSync(path.join(folder, dir), { withFileTypes: true }).flatMap(e => {
      const name = dir + '/' + e.name;
      return e.isDirectory() ? walk(name) : /\.n64$/i.test(e.name) ? [name] : [];
    });
  return ['CPUTest', 'RSPTest'].flatMap(walk).sort();
}

// What the picture in the console's memory says: how often each word stands on it.
function count(core) {
  const H = core.HEAPU8;
  const ram = core._web_rdram() >>> 0;
  const type = core._web_vi(0) & 3;
  const origin = core._web_vi(1) & 0xfff000;
  const width = core._web_vi(2) & 0xfff;
  const height = width >= 640 ? 480 : 240;
  const dots = new Uint8Array(width * height);
  for (let i = 0; i < dots.length; i++) {
    let r, g, b;
    if (type == 3) [b, g, r] = H.subarray(ram + origin + i * 4 + 1, ram + origin + i * 4 + 4);
    else {
      const at = ram + ((origin + i * 2) ^ 2);
      const v = H[at] | (H[at + 1] << 8);
      [r, g, b] = [v >> 8 & 0xf8, (v >> 3) & 0xf8, (v << 2) & 0xf8];
    }
    dots[i] = r > 200 && g > 200 && b > 200 ? White : r > 200 && g < 60 ? Red : g > 90 && r < 60 && b < 60 ? Green : 0;
  }
  const found = [0, 0];
  for (let y = 0; y + 8 <= height; y++)
    for (let x = 0; x + 32 <= width; x++)
      for (let k = 0; k < 2; k++) {
        let same = true;
        for (let j = 0; same && j < 256; j++) same = dots[(y + (j >> 5)) * width + x + (j & 31)] == masks[k][j];
        if (same) found[k]++;
      }
  if (found[0] || found[1]) return { pass: found[0], fail: found[1], says: `${found[0]} pass, ${found[1]} fail` };
  let sum = 2166136261;
  let lit = false;
  for (let i = 0; i < width * height * (type == 3 ? 4 : 2); i++) {
    const v = H[ram + origin + i];
    lit ||= v > 1;
    sum = Math.imul(sum ^ v, 16777619);
  }
  // some draw the results of a calculation and leave the judgement to the reader: then the picture itself has to stay
  return { says: lit ? 'no words, picture ' + (sum >>> 0).toString(16) : 'a black screen' };
}

(async () => {
  const [part] = process.argv.slice(2).filter(a => !a.startsWith('--'));
  const write = process.argv.includes('--write');
  const dir = path.join(__dirname, '../../core/out');
  const factory = require(path.join(dir, 'core.js'));
  const wasmBinary = fs.readFileSync(path.join(dir, 'core.wasm'));
  const all = programs().filter(n => !part || n.includes(part));
  const before = fs.existsSync(known) ? JSON.parse(fs.readFileSync(known)) : {};
  const now = {};
  let passed = 0;
  let bad = 0;
  const run = async (name, skipIdle) => {
    const core = await factory({ wasmBinary, print() {}, printErr() {} });
    const rom = fs.readFileSync(path.join(folder, name));
    core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
    if (core._web_load(0, 1)) return null;
    core._web_recompiler(1);
    core._web_idle(skipIdle);
    if (name.startsWith('RSPTest')) core._web_threshold(1); // they run everything once, and it is to be translated
    core._web_power();
    for (let i = 0; i < Fields; i++) {
      core._web_run();
      core._web_audio_count();
    }
    return core;
  };
  for (const name of all) {
    const core = await run(name, 1);
    let says = 'does not load';
    if (core) {
      const screen = count(core);
      says = screen.says;
      if (screen.pass && !screen.fail) passed++;
      // Loops that wait for the next interrupt are skipped. These programs end in one, and the outcome has to be the same.
      if (name.includes('/Exceptions/') && core._web_checksum(1) != (await run(name, 0))._web_checksum(1)) {
        bad++;
        console.log('FAIL', `${name}: skipping its idle loop makes a difference`);
      }
    }
    if (!/^\d+ pass, 0 fail$/.test(says)) now[name] = says;
    const numbers = s => (/^\d/.test(s) ? s.match(/\d+/g).map(Number) : null);
    const [a, b] = [numbers(says), numbers(before[name] || '')];
    const better = before[name] == 'a black screen' || (a && b && a[0] >= b[0] && a[1] <= b[1]);
    const worse = now[name] && now[name] != before[name] && !better;
    if (worse && !write) {
      bad++;
      console.log('FAIL', `${name}: ${says}, known: ${before[name] || 'passes'}`);
    } else if (!now[name] && before[name]) console.log('     better now:', name);
  }
  if (write) fs.writeFileSync(known, JSON.stringify(now, null, 1) + '\n');
  console.log(bad ? 'FAIL' : 'ok  ', `${passed} of ${all.length} programs pass, ${Object.keys(now).length} are known not to`);
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error('FAIL', error);
  process.exit(1);
});
