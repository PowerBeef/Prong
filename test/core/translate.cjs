// The console's code runs in two ways: interpreted, or translated to WebAssembly. Which one it is may never show.
// 1. Random pieces of code from random states run interpreted in one core and translated in another. In the second half,
//    functions don't jump to each other but call each other, as on iPhones.
// 2. The same with random programs for the RSP. There, every instruction is also compared with ares' own interpreter.
// 3. Bumper Stars runs interpreted only, translated at the first run of everything, as usual, in the full form at once,
//    with calls in place of jumps, with next to no room for code, and with the code kept from a session before. The
//    console has to be the same at every stop.
// translate.cjs [pieces] [seed] [programs for the RSP]
const fs = require('fs');
const path = require('path');
const { startCore } = require('../../core/gpu.js');

const root = path.join(__dirname, '../..');
const wasmBinary = fs.readFileSync(path.join(root, 'core/out/core.wasm'));
const rom = fs.readFileSync(path.join(root, 'demo/bumper.z64'));
const [pieces = 20000, start = 1, programs = 10000] = process.argv.slice(2).map(Number);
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
  // cache commands, and reads of the control registers
  [2, () => word(0x2f, pointer(), one([0, 0x10, 0x01, 0x11, 0x15, 0x19, 0x0d, 0x14, 0x18, 0x05]), ((below(64) - 16) * 8) & 0xffff)],
  [1, () => word(16, 0, register(), one([0, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 28, 30]) * 2048)],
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
function mixture() {
  const length = 4 + below(40);
  const code = [];
  while (code.length < length) {
    if (code.length && !below(5)) code.push(branch(length, code.length));
    code.push(instruction());
  }
  return [...code, 0x03e00008, 0]; // jr ra
}
// One calculation after the other, mostly with numbers of the same size.
function calculation() {
  const size = 16 + below(2);
  const number = () => below(4) * 2 + (below(12) ? 0 : 1);
  const one32 = one([0, 1, 2, 3, 0, 1, 2, 3, 4, 5, 6, 7, 0x20, 0x21, 0x24, 13, 0x32, 0x34, 0x3c, 0x3e]);
  const format = below(16) ? size : one([16, 17]);
  if (!below(6)) return word(17, 20, number(), number() * 2048 + number() * 64 + 0x20 + below(2));
  if (!below(8)) return word(17, one([0, 4, 4]), register(), number() * 2048);
  if (!below(12)) return word(one([0x31, 0x39, 0x35, 0x3d]), pointer(), number(), (below(16) * 8) & 0xffff);
  if (!below(30)) return word(17, below(3) ? 6 : 2, 13, 31 * 2048); // the status: another way of rounding, or other exceptions
  return word(17, format, number(), number() * 2048 + number() * 64 + one32);
}
function calculations() {
  const length = 6 + below(24);
  const code = [word(9, 0, 13, one([0, 1, 2, 3, 4, 4, 4, 0x7c, 0x84]))];
  while (code.length < length) {
    if (code.length && !below(6)) code.push(word(17, 8, below(4), (below(length) - code.length - 1) & 0xffff));
    code.push(below(8) ? calculation() : instruction());
  }
  return [...code, word(2, 0, 0, 0x80000), 0]; // and again
}
// Routines that call the ones behind them.
function routines() {
  const count = 2 + below(4);
  const starts = [];
  const calls = [];
  const code = [];
  const body = () => {
    for (let i = below(5); i > 0; i--) {
      const next = below(3) ? word(9, register(), 1 + below(12), below(65536)) : calculation();
      code.push(next);
    }
  };
  for (let k = 0; k < count; k++) {
    starts.push(code.length);
    const keeps = 20 + k; // where the address to go back to is kept meanwhile
    if (k) code.push(word(0, 31, 0, keeps * 2048 + 0x25));
    for (let i = k + 1 < count ? 1 + below(3) : 0; i > 0; i--) {
      body();
      if (below(5)) code.push([code.length, k + 1 + below(count - k - 1)]);
      else code.push(word(5, register(), 0, 3), 0, [code.length + 2, k + 1 + below(count - k - 1)]);
      calls.push(code.length - 1);
      code.push(below(2) ? 0 : word(9, register(), 1 + below(12), below(65536)));
    }
    body();
    if (!k) code.push(word(2, 0, 0, 0x80000), 0);
    else if (below(6)) code.push(word(0, keeps, 0, 31 * 2048 + 0x25), 0x03e00008, 0);
    else code.push(word(0, keeps, 0, 8), 0);
  }
  for (const at of calls) code[at] = word(3, 0, 0, 0x80000 + starts[code[at][1]]);
  return code;
}
const piece = () => [mixture, mixture, calculations, routines][below(4)]();

async function random() {
  const players = async direct => {
    const both = [];
    for (const translate of [0, 1]) {
      const core = await open();
      if (!direct) core._web_direct(0);
      for (let i = 0; i < 30; i++) core._web_run(); // until the memory is set up
      const at = core._web_state_data(8192) >>> 0;
      both.push((code, from) => {
        core.HEAPU32.set(code, at >> 2);
        return core._web_trial(at, code.length, from, translate) >>> 0;
      });
    }
    return both;
  };
  let [a, b] = await players(true);
  let differ = 0;
  for (let i = 0; i < pieces; i++) {
    if (i == pieces >> 1) [a, b] = await players(false);
    const code = piece();
    const from = 1 + below(0x7ffffffe);
    if (a(code, from) == b(code, from)) continue;
    [a, b] = await players(i < pieces >> 1);
    if (++differ <= 5) console.log('FAIL state', from, 'code', code.map(w => w.toString(16).padStart(8, '0')).join(' '));
  }
  console.log(pieces, 'random pieces of code,', differ, 'differ');
  bad += differ;
}

// ---- random programs for the RSP ----
const scalar = () => (below(5) ? 1 + below(10) : below(32));
const vector = () => (below(4) ? below(10) : below(32));
const compute = f => word(18, 16 + below(16), vector(), vector() * 2048 + vector() * 64 + f);
const transfer = (op, kind) => word(op, scalar(), vector(), kind * 2048 + (below(2) ? 0 : below(16)) * 128 + below(128));
const move = kind => word(18, kind, scalar(), vector() * 2048 + below(16) * 128);
const Whole = [0, 1, 2, 3, 4, 5, 6, 7, 32, 33, 34, 35, 36, 37, 38, 39, 40, 42, 43];
const RspKinds = [
  [9, () => compute(below(64))],
  [4, () => transfer(one([50, 58]), below(12))],
  [1, () => move(one([0, 2, 4, 6]))],
  [2, () => word(0, scalar(), scalar(), scalar() * 2048 + below(32) * 64 + one(Whole))],
  [2, () => word(8 + below(8), scalar(), scalar(), below(65536))],
  [1, () => word(one([32, 33, 35, 36, 37, 39, 40, 41, 43]), scalar(), scalar(), below(3) ? below(64) * 4 : below(65536))],
];
const RspLots = RspKinds.flatMap(([weight, make]) => Array(weight).fill(make));
// reads and writes of the control registers, which start transfers and stop the RSP
const control = () =>
  below(3) ? word(16, 0, scalar(), one([0, 1, 2, 3, 4, 5, 6, 7, 11, 12]) * 2048) : word(16, 4, scalar(), one([0, 1, 2, 4, 7]) * 2048);
function rspBranch(length, at) {
  const to = (below(at + 6) - at + 1) & 0xffff;
  const kind = below(12);
  if (kind < 6) return word(4 + below(4), scalar(), kind < 4 ? scalar() : 0, to);
  if (kind < 8) return word(1, scalar(), one([0, 1, 16, 17]), to);
  if (kind < 10) return word(2 + below(2), 0, 0, below(length));
  return kind == 10 ? word(0, below(2) ? 31 : scalar(), 0, 8) : word(0, scalar(), 0, scalar() * 2048 + 9);
}
function program() {
  const length = 3 + below(50);
  const code = [];
  while (code.length < length) {
    if (code.length && !below(6)) code.push(rspBranch(length, code.length));
    code.push(below(60) ? one(RspLots)() : control());
  }
  return [...code, 0x0000000d, 0]; // break
}

async function randomRsp() {
  const Interpreted = 0;
  const Translated = 1;
  const Ares = 2;
  const core = await open();
  for (let i = 0; i < 30; i++) core._web_run();
  const at = core._web_state_data(16384) >>> 0;
  // Where ares' interpreter stops, it leaves its notes on the pipeline in another form, so they are left out.
  const run = (code, from, way, against) => {
    core.HEAPU32.set(code, at >> 2);
    core._web_trial_rsp(at, code.length, from, way, at + 8192);
    const all = [...core.HEAPU32.slice((at + 8192) >> 2, (at + 9216) >> 2)];
    return (way == Ares || against == Ares ? all.fill(0, 197, 209) : all).join(' ');
  };
  let failed = 0;
  const compare = (code, first, second) => {
    const from = 1 + below(0x7ffffffe);
    if (run(code, from, first, second) == run(code, from, second, first)) return 0;
    if (++failed <= 5) console.log('FAIL state', from, 'program', code.map(w => w.toString(16).padStart(8, '0')).join(' '));
    return 1;
  };
  let differ = 0;
  for (let i = 0; i < programs; i++) differ += compare(program(), Interpreted, Translated);
  console.log(programs, 'random programs for the RSP,', differ, 'differ');
  const each = [
    ...Array.from({ length: 64 }, (_, f) => () => compute(f)),
    ...Array.from({ length: 24 }, (_, n) => () => transfer(n & 1 ? 50 : 58, n >> 1)),
    ...[0, 2, 4, 6].map(kind => () => move(kind)),
    ...RspKinds.slice(3).map(([, make]) => make),
  ];
  const times = Math.ceil(programs / each.length);
  let wrong = 0;
  for (const make of each) for (let i = 0; i < times; i++) wrong += compare([make(), 0x0000000d, 0], Ares, Translated);
  console.log(each.length, 'kinds of RSP instructions,', times, "times each against ares' interpreter,", wrong, 'differ');
  bad += differ + wrong;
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
    'in the full form at once': core => core._web_hot(0),
    'with calls instead of jumps': core => core._web_direct(0),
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
  await randomRsp();
  await game();
  console.log(bad ? 'FAIL' : 'Both ways are the same');
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error(error);
  process.exit(1);
});
