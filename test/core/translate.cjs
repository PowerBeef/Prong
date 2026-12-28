// The console's code runs in two ways: interpreted, or translated to WebAssembly. Which one it is may never show.
// 1. Random pieces of code from random states run interpreted in one core and translated in another.
// 2. Bumper Stars runs interpreted only, translated at the first run of everything, as usual, with next to no room for
//    code, and with the code kept from a session before. The console has to be the same at every stop.
// translate.cjs [pieces] [seed]
const fs = require('fs');
const path = require('path');
const { startCore } = require('../../core/gpu.js');

const root = path.join(__dirname, '../..');
const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
const rom = fs.readFileSync(path.join(root, 'demo/bumper.z64'));
const [pieces = 20000, start = 1] = process.argv.slice(2).map(Number);
let bad = 0;

async function open() {
  const core = await startCore(require('../../core/out/core.js'), { wasmBinary, print() {}, printErr() {} });
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The built-in game does not load.');
  core._web_recompiler(1);
  core._web_power();
  return core;
}

// ---- random code ----
let seed = (start * 7919) >>> 0;
const below = n => {
  seed ^= seed << 13;
  seed ^= seed >>> 17;
  seed ^= seed << 5;
  seed >>>= 0;
  return seed % n;
};
const one = list => list[below(list.length)];
const word = (op, a, b, rest) => (op * 0x4000000 + a * 0x200000 + b * 0x10000 + rest) >>> 0;
// few registers, so that instructions depend on each other
const register = () => (below(6) ? 1 + below(12) : below(32));
const pointer = () => (below(3) ? 1 + below(12) : register());
const Special = [
  ...[0, 2, 3, 4, 6, 7, 15, 16, 17, 18, 19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39],
  ...[42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 54, 56, 58, 59, 60, 62, 63],
];
const Memory = [
  // loads and stores with the size of what they move
  ...[[0x20, 1], [0x21, 2], [0x23, 4], [0x24, 1], [0x25, 2], [0x27, 4], [0x37, 8], [0x28, 1], [0x29, 2], [0x2b, 4], [0x3f, 8]],
  ...[[0x22, 1], [0x26, 1], [0x2a, 1], [0x2e, 1], [0x1a, 1], [0x1b, 1], [0x2c, 1], [0x2d, 1]],
  ...[[0x31, 4], [0x35, 8], [0x39, 4], [0x3d, 8], [0x30, 4], [0x38, 4]],
];
const Kinds = [
  [6, () => word(0, register(), register(), register() * 2048 + below(32) * 64 + one(Special))],
  [4, () => word(8 + below(8), register(), register(), below(65536))],
  [1, () => word(24 + below(2), register(), register(), below(65536))],
  [
    4,
    () => {
      const [op, size] = one(Memory);
      return word(op, pointer(), register(), (below(8) ? (below(64) - 16) * size : below(65536) - 32768) & 0xffff);
    },
  ],
  [1, () => word(17, one([0, 1, 2, 4, 5]), register(), (below(8) ? below(32) : 31) * 2048)],
  [
    4,
    () => {
      const format = one([16, 17, 16, 17, 20, 21]);
      const plain = below(3) ? below(8) : below(2) ? 0x30 + below(16) : one([8, 9, 10, 11, 12, 13, 14, 15, 0x20, 0x21, 0x24, 0x25]);
      return word(17, format, below(8), below(8) * 2048 + below(8) * 64 + (format < 20 ? plain : 0x20 + below(2)));
    },
  ],
];
const Lots = Kinds.flatMap(([weight, make]) => Array(weight).fill(make));
const instruction = () => one(Lots)();
function branch(length, at) {
  const to = (below(at + 6) - at + 1) & 0xffff;
  const kind = below(12);
  if (kind < 8) return word((kind < 4 ? 4 : 16) + kind, register(), kind % 4 < 2 ? register() : 0, to);
  if (kind == 8) return word(1, register(), one([0, 1, 2, 3, 16, 17, 18, 19]), to);
  if (kind == 9) return word(17, 8, below(4), to);
  if (kind == 10) return word(2 + below(2), 0, 0, 0x80000 + below(length));
  return below(2) ? word(0, register(), 0, 8) : word(0, register(), 0, register() * 2048 + 9);
}
function piece() {
  const length = 4 + below(40);
  const code = [];
  while (code.length < length) {
    if (code.length && !below(5)) code.push(branch(length, code.length));
    code.push(instruction());
  }
  return [...code, 0x03e00008, 0]; // jr ra
}

async function random() {
  const players = async () => {
    const both = [];
    for (const translate of [0, 1]) {
      const core = await open();
      for (let i = 0; i < 30; i++) core._web_run(); // until the memory is set up
      const at = core._web_state_data(8192) >>> 0;
      both.push((code, from) => {
        core.HEAPU32.set(code, at >> 2);
        return core._web_trial(at, code.length, from, translate) >>> 0;
      });
    }
    return both;
  };
  let [a, b] = await players();
  let differ = 0;
  for (let i = 0; i < pieces; i++) {
    const code = piece();
    const from = 1 + below(0x7ffffffe);
    if (a(code, from) == b(code, from)) continue;
    [a, b] = await players();
    if (++differ <= 5) console.log('FAIL state', from, 'code', code.map(w => w.toString(16).padStart(8, '0')).join(' '));
  }
  console.log(pieces, 'random pieces of code,', differ, 'differ');
  bad += differ;
}

// ---- a whole game ----
const hand = i => (i % 97 < 5 ? 0x10000000 : i % 40 < 6 ? 0x80000000 : 0) + (((Math.floor(i / 25) * 37) % 128) << 8);
async function play(core, fields = 900) {
  const sums = [];
  for (let i = 0; i < fields; i++) {
    core.HEAPU32[core._web_pads() >>> 2] = hand(i);
    core._web_run();
    core._web_audio_count();
    if (i % 100 == 99) sums.push(core._web_checksum(1) >>> 0);
  }
  return sums.join(' ');
}
async function game() {
  const want = {};
  let code;
  const ways = {
    'interpreted only': core => core._web_threshold(0),
    'translated at once': core => core._web_threshold(1),
    'as usual': () => {},
    'with next to no room': core => core._web_code_limit(20000, 2000),
    'with kept code': core => core.useCode(code),
  };
  for (const [name, prepare] of Object.entries(ways)) {
    const core = await open();
    await prepare(core);
    const before = core._web_stat(7) >>> 0;
    const sums = await play(core);
    const [blocks, bytes, , instructions] = [7, 8, 9, 10].map(n => core._web_stat(n) >>> 0);
    want.sums ??= sums;
    const same = sums == want.sums;
    if (!same) bad++;
    console.log(same ? 'ok  ' : 'FAIL', name + ':', blocks - before, 'blocks,', bytes, 'bytes');
    if (name == 'interpreted only' && blocks) bad++, console.log('FAIL something was translated');
    if (name == 'as usual') {
      code = core.keepCode();
      const each = bytes / instructions;
      if (each > 60) bad++;
      console.log(each > 60 ? 'FAIL' : 'ok  ', each.toFixed(1), 'bytes for an instruction');
      if (core._web_code_unsaved()) bad++, console.log('FAIL kept code still counts as unsaved');
    }
    if (name == 'with kept code' && blocks - before > 20) bad++, console.log('FAIL kept code was translated again');
  }
}

(async () => {
  await random();
  await game();
  console.log(bad ? 'FAIL' : 'Both ways are the same');
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error(error);
  process.exit(1);
});
