// Test programs that others wrote for the console and for emulators. They print or show their own results. What does not
// pass today is written down in suites.json; anything beyond that is an error.
// - nemu64-test by lemmy: thousands of checks of both processors, memory and the registers. Built from source, which
//   needs Rust (rustup). Without it this one is left out, but never on GitHub.
// - Dillon's n64-tests: the processor's basic instructions with many numbers.
// - Snapper64 by HailToDodongo: draws, and compares each picture with one that a real console drew.
// - n64_controller_test by Ryzee119: buttons, sticks, Rumble Pak and Controller Pak.
// suites.cjs [nemu] [dillon] [snapper] [pad]    --write writes suites.json
// They are fetched once, into test/out/suites. SUITES names another folder that has them. None of them is in this repository.
const fs = require('fs');
const os = require('os');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');
const { execFileSync } = require('child_process');
const { N64GPU, startCore } = require('../../core/gpu.js');

const folder = process.env.SUITES || path.join(__dirname, '../out/suites');
const known = path.join(__dirname, 'suites.json');
const github = 'https://github.com/';
const Nemu = { from: github + 'thelemmy/nemu64-test.git', commit: '2084333b19399632d9f33a734b3c053392d60b65', packer: '0.4.1' };
const Ready = {
  'dillon.zip': ['Dillonb/n64-tests/releases/download/latest/dillon-n64-tests.zip', '28ee0af7a7939bcafb1a35a392243647d01866f56c85d7138de6da0a51ffe490'],
  'snapper64.z64': ['HailToDodongo/snapper64/releases/download/v1.0.0/snapper64.z64', 'dbe5f63413d362ec00408a2b46ee85add66f474b7ce80d890588330d268eac87'],
  'pad.z64': ['Ryzee119/n64_controller_test/releases/download/build-202008190836/main.z64', '6b042a945797401b2fb4f6dea11ace65ea07ebf6557830b7bda665826a0a2b2b'],
};
const [A, B, Z, Start, Up, Down, Right, L, R, CUp, CRight] = [0x8000, 0x4000, 0x2000, 0x1000, 0x800, 0x400, 0x100, 0x20, 0x10, 8, 1];
const [Unplugged, ControllerPak, RumblePak, Bare] = [0, 2, 3, 4];

let bad = 0;
const now = {};
const before = fs.existsSync(known) ? JSON.parse(fs.readFileSync(known)) : {};
const [write, chosen] = [process.argv.includes('--write'), process.argv.slice(2).filter(a => !a.startsWith('--'))];
const say = (good, text) => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', text);
};

// ---- getting them ----

function fetched(name) {
  const [address, sum] = Ready[name];
  const file = path.join(folder, name);
  if (!fs.existsSync(file)) {
    console.log('fetching', name);
    fs.mkdirSync(folder, { recursive: true });
    execFileSync('curl', ['-sSfL', '--retry', '3', '-o', file + '.part', github + address]);
    fs.renameSync(file + '.part', file);
  }
  const data = fs.readFileSync(file);
  if (crypto.createHash('sha256').update(data).digest('hex') != sum) say(false, `${name} is not the file that suites.json was written for`);
  return data;
}

function built() {
  const roms = { base: 'nemu64-test.z64', 'timing,cycle': 'nemu64-test-timing.z64' };
  const file = name => path.join(folder, name);
  if (Object.values(roms).every(name => fs.existsSync(file(name)))) return Object.values(roms).map(name => fs.readFileSync(file(name)));
  try {
    execFileSync('rustup', ['--version'], { stdio: 'ignore' });
  } catch {
    return null;
  }
  console.log('building nemu64-test');
  const place = fs.mkdtempSync(path.join(os.tmpdir(), 'nemu64-'));
  const source = path.join(place, 'source');
  const run = (cwd, program, ...a) => execFileSync(program, a, { cwd, stdio: ['ignore', 'ignore', 'pipe'], maxBuffer: 1 << 26 });
  try {
    run(place, 'git', 'init', '--quiet', source);
    run(source, 'git', 'fetch', '--quiet', '--depth', '1', Nemu.from, Nemu.commit);
    run(source, 'git', 'checkout', '--quiet', 'FETCH_HEAD');
    run(place, 'rustup', 'toolchain', 'install', 'stable', '--profile', 'minimal');
    run(place, 'cargo', '+stable', 'install', 'nust64', '--version', Nemu.packer, '--locked', '--root', place);
    run(source, 'rustup', 'toolchain', 'install');
    fs.mkdirSync(folder, { recursive: true });
    for (const [features, name] of Object.entries(roms)) {
      run(source, 'cargo', 'build', '--release', '--locked', '--no-default-features', '--features', features);
      const made = path.join(source, 'target/mips-nintendo64-none/release/n64-systemtest');
      run(source, path.join(place, 'bin/nust64'), '--elf', made);
      fs.copyFileSync(made + '.z64', file(name));
    }
  } finally {
    fs.rmSync(place, { recursive: true, force: true });
  }
  return Object.values(roms).map(name => fs.readFileSync(file(name)));
}

// The files in a .zip, by name.
function unpack(zip) {
  const files = {};
  let at = zip.lastIndexOf(Buffer.from('PK\x05\x06', 'latin1'));
  const count = zip.readUInt16LE(at + 10);
  at = zip.readUInt32LE(at + 16);
  for (let i = 0; i < count; i++) {
    const [way, size, nameSize, extra, comment, start] = [zip.readUInt16LE(at + 10), zip.readUInt32LE(at + 20), zip.readUInt16LE(at + 28), zip.readUInt16LE(at + 30), zip.readUInt16LE(at + 32), zip.readUInt32LE(at + 42)];
    const from = start + 30 + zip.readUInt16LE(start + 26) + zip.readUInt16LE(start + 28);
    const data = zip.subarray(from, from + size);
    files[zip.toString('latin1', at + 46, at + 46 + nameSize)] = way ? zlib.inflateRawSync(data) : data;
    at += 46 + nameSize + extra + comment;
  }
  return files;
}

// ---- running them ----

const wasmBinary = fs.readFileSync(path.join(__dirname, '../../core/out/core.wasm'));
const factory = require('../../core/out/core.js');

// How a console is started: with or without translated code, and whether everything is translated at once.
const Ways = { 'as games run': [1, 16], interpreted: [0, 16], 'translated at once': [1, 1] };

async function start(rom, [translated, threshold], ports = [1]) {
  const shaders = JSON.parse(fs.readFileSync(path.join(__dirname, '../../core/rdp/out/shaders.json')));
  const gpu = await N64GPU.create(dawn, shaders);
  const core = await startCore(factory, { wasmBinary, print() {}, printErr: s => console.error(s) }, gpu);
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('does not load');
  ports.forEach((kind, i) => core._web_port(i, kind));
  core._web_recompiler(translated);
  core._web_threshold(threshold);
  core._web_listen(1);
  core._web_power();
  let said = '';
  const pads = [0, 0, 0, 0];
  const console64 = {
    core,
    pads,
    get said() {
      return (said += core.UTF8ToString(core._web_said()));
    },
    async run(fields, until) {
      for (let i = 0; i < fields; i++) {
        pads.forEach((pad, n) => (core.HEAPU32[(core._web_pads() >>> 2) + n] = pad));
        await core.run();
        core._web_audio_count();
        if (until && i % 20 == 19 && until()) return true;
      }
      return !until;
    },
    end: () => gpu.device.destroy(),
  };
  return console64;
}

// The results of one suite: how many failed, by group. Fewer than before is good news, more is an error.
function compare(name, tests, failed) {
  now[name] = { tests, failed };
  const old = before[name] || { tests: 0, failed: {} };
  const sum = list => Object.values(list).reduce((a, b) => a + b, 0);
  const more = Object.keys(failed).filter(group => failed[group] > (old.failed[group] || 0));
  const fewer = Object.keys(old.failed).filter(group => (failed[group] || 0) < old.failed[group]);
  const good = write || (!more.length && tests == old.tests);
  const beyond = more.map(group => `${group}: ${failed[group]} fail, known: ${old.failed[group] || 0}`);
  say(good, `${name}: ${tests - sum(failed)} of ${tests} pass${good ? '' : `, there were ${old.tests}. ${beyond.join('; ')}`}`);
  for (const group of fewer) console.log('     better now:', group);
}

async function nemu() {
  const roms = built();
  if (!roms) return say(!process.env.GITHUB_ACTIONS, 'nemu64-test: left out, it needs Rust (https://rustup.rs)');
  const [base, timing] = roms;
  let first;
  for (const [way, settings] of Object.entries(Ways)) {
    const it = await start(base, settings);
    const ended = await it.run(6000, () => /Slowest tests|storm detected/.test(it.said));
    const result = /Base: Failed (\d+) of (\d+)/.exec(it.said);
    const failed = {};
    for (const [, name] of it.said.matchAll(/^Test '(.*?)'(?: with .*)? failed/gm)) failed[name] = (failed[name] || 0) + 1;
    if (!ended || !result) say(false, `nemu64-test, ${way}: does not get to its end. ${it.said.trim().split('\n').at(-1).slice(0, 200)}`);
    else if (!first) compare('nemu64-test', +result[2], (first = failed));
    else say(JSON.stringify(failed) == JSON.stringify(first), `nemu64-test, ${way}: ${result[1]} of ${result[2]} fail, the same ones`);
    it.end();
  }
  const it = await start(timing, Ways['as games run']);
  await it.run(6000, () => /Slowest tests|storm detected/.test(it.said));
  const count = kind => (new RegExp(kind + ': Failed (\\d+) of (\\d+)').exec(it.said) || [0, -1, -1]).slice(1).map(Number);
  const [t, c] = [count('Timing'), count('Cycle')];
  compare('nemu64-test, exact timing', t[1] + c[1], { timing: t[0], cycle: c[0] });
  it.end();
}

async function dillon() {
  const failed = {};
  const roms = unpack(fetched('dillon.zip'));
  for (const [name, rom] of Object.entries(roms))
    for (const [way, settings] of Object.entries(Ways)) {
      const it = await start(rom, settings);
      const result = () => it.core._web_register(30) | 0; // -1: all passed. Otherwise the number of the one that failed
      await it.run(3000, () => result() == -1 || (result() > 0 && result() < 1e6));
      if (result() != -1) {
        failed[name] = 1;
        console.log('    ', `${name}, ${way}: ${result()}`);
      }
      it.end();
    }
  compare("Dillon's n64-tests", Object.keys(roms).length, failed);
}

async function snapper() {
  const Groups = {
    'RAM 9th Bit - CPU->CPU': 4,
    'RAM 9th Bit - RDP->CPU': 32,
    'RDP Color-Combiner 1C': 11,
    'RDP Fill Mode Tri (Random)': 7,
    'RDP Fill Mode Tri (Sweep)': 2048,
    'RDP Rect No-Sync-Env 1C': 20,
    'RDP Rect No-Sync-Env 2C': 40,
    'RDP Rect No-Sync-Fill': 20,
    'RDP Rect-Tri - Slopes': 250,
    'RDP Test-Mode - Span R/W': 32,
    'RDP Test-Mode - Span Tri': 216,
    'RDP Tri Shape+CVG - Rotation': 3888,
    'RDP Undefined Shade 1C': 64, // the last one. Its tests all fail, which shows that the program got to its end
  };
  const it = await start(fetched('snapper64.z64'), Ways['as games run']);
  await it.run(200);
  it.pads[0] = A * 65536; // Run All
  await it.run(4);
  it.pads[0] = 0;
  await it.run(12000, () => it.said.split(sumOf('RDP Undefined Shade 1C')).length > 64);
  const failed = {};
  const tests = new Set([...it.said.matchAll(/Surface-Test ([0-9A-F]{8})_([0-9A-F]{8})_\d+\.test: FAILED/g)].map(m => m[1] + m[2]));
  for (const test of tests) {
    const group = Object.keys(Groups).find(name => test.startsWith(sumOf(name))) || test.slice(0, 8);
    failed[group] = (failed[group] || 0) + 1;
  }
  const last = Object.keys(Groups).at(-1);
  if (failed[last] != Groups[last]) say(false, `Snapper64 does not get to its end: ${failed[last] || 0} in the last group`);
  const all = Object.values(Groups).reduce((a, b) => a + b, 0);
  compare('Snapper64', all, failed);
  it.end();
}
const sumOf = text => zlib.crc32(text).toString(16).toUpperCase().padStart(8, '0');

async function pad() {
  const it = await start(fetched('pad.z64'), Ways['as games run'], [ControllerPak, RumblePak, Bare, Unplugged]);
  const { core, pads } = it;
  const failed = {};
  let tests = 0;
  const check = (what, good) => {
    tests++;
    if (!good) failed[what] = 1;
  };
  // the picture as the program drew it, by a sum
  const picture = () => {
    const at = (core._web_rdram() >>> 0) + (core._web_vi(1) & 0xffffff);
    return zlib.crc32(core.HEAPU8.subarray(at, at + 320 * 240 * 4)).toString(16);
  };
  const hold = async (port, buttons) => {
    pads[port] = buttons * 65536;
    await it.run(8);
  };
  const press = async (port, ...buttons) => {
    for (const b of buttons) {
      await hold(port, b);
      await hold(port, 0);
    }
  };
  const nextPage = async () => {
    await hold(0, Z);
    await hold(0, Z | Right);
    await hold(0, 0);
  };
  await it.run(60);
  pads[0] = (A | Down | CRight) * 65536 + (80 << 8);
  pads[1] = (B | Start | L) * 65536 + ((0xb0 << 8) | 0x50);
  pads[2] = R * 65536 + 0xb0;
  await it.run(12);
  const shown = { input: picture() };
  pads.fill(0);
  await it.run(12);
  check('rumble is off at first', !core._web_rumble());
  await hold(1, Z);
  await hold(1, Z | A);
  check('rumble starts, on the right controller', core._web_rumble() == 2);
  await hold(1, Z);
  await hold(1, Z | B);
  check('rumble stops', !core._web_rumble());
  await hold(1, 0);
  // the second page: random numbers go to 0x200 of the Controller Pak and are read back
  await nextPage();
  await press(0, Down, A, Down, CUp, Start, Up, Up, A, A, A, A, Start);
  shown.pak = picture();
  core._web_save_flush();
  const file = (core._web_save_data(4) >>> 0) + 0x200;
  const kept = Buffer.from(core.HEAPU8.subarray(file, file + 32)).toString('hex');
  check('the Controller Pak keeps what was written', kept.startsWith('53ad8b2abf08dc46') && kept.endsWith('45ed71df64450'));
  await nextPage();
  await it.run(20);
  shown.transfer = picture();
  now.pictures = shown;
  for (const [page, sum] of Object.entries(shown)) check(`the picture of the page "${page}"`, write || sum == before.pictures?.[page]);
  compare('n64_controller_test', tests, failed);
  it.end();
}

(async () => {
  const { create, globals } = await import('webgpu');
  Object.assign(globalThis, globals);
  globalThis.dawn = create([]);
  for (const [name, suite] of Object.entries({ nemu, dillon, snapper, pad })) if (!chosen.length || chosen.includes(name)) await suite();
  if (write) fs.writeFileSync(known, JSON.stringify({ ...before, ...now }, null, 2) + '\n');
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error('FAIL', error.stderr ? String(error.stderr).slice(-2000) : error);
  process.exit(1);
});
