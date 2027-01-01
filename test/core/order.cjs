// The graphics chip may not finish before the RSP task that sent it its work. On the console it never does, because drawing takes
// time. Here drawing takes none, and games that hear of both in the wrong order can wait forever, like Resident Evil 2.
// A small program sends the RSP thousands of tasks that end a moment after their last command, and watches the two interrupts.
const fs = require('fs');
const path = require('path');
const { N64GPU, startCore } = require('../../core/gpu.js');

const root = path.join(__dirname, '../..');
const out = process.env.CORE || path.join(root, 'core/out');

// ---- a tiny assembler: registers by number ----
const i = (op, rs, rt, n) => ((op << 26) | (rs << 21) | (rt << 16) | (n & 0xffff)) >>> 0;
const lui = (rt, n) => i(15, 0, rt, n);
const ori = (rt, rs, n) => i(13, rs, rt, n);
const andi = (rt, rs, n) => i(12, rs, rt, n);
const addiu = (rt, rs, n) => i(9, rs, rt, n);
const lw = (rt, n, rs) => i(35, rs, rt, n);
const sw = (rt, n, rs) => i(43, rs, rt, n);
const beq = (rs, rt, n) => i(4, rs, rt, n);
const bne = (rs, rt, n) => i(5, rs, rt, n);
const mtc0 = (rt, rd) => ((16 << 26) | (4 << 21) | (rt << 16) | (rd << 11)) >>> 0;
const nop = 0;
const stop = 13; // break

// the RSP: the command in its own memory goes to the graphics chip, and the task is over a little later
// (a loop, because the RSP's turn never ends within a straight piece of code)
const task = [
  addiu(1, 0, 2),
  mtc0(1, 11),
  mtc0(0, 8),
  addiu(2, 0, 8),
  mtc0(2, 9),
  addiu(3, 0, 12),
  addiu(3, 3, -1),
  bne(3, 0, -2),
  nop,
  stop,
  nop,
];

const [SP, MI, IMEM, DMEM, PC, result] = [16, 17, 18, 19, 20, 21];
const [tasks, wrong, a, b, c] = [22, 23, 8, 9, 10];
const program = [];
const put = (...words) => program.push(...words);
const back = (branch, to) => put(branch(to - program.length - 1), nop);
const ahead = (branch, body) => put(branch(body.length + 1), nop, ...body);
put(lui(SP, 0xa404), lui(MI, 0xa430), lui(IMEM, 0xa400), ori(IMEM, IMEM, 0x1000), lui(DMEM, 0xa400), lui(PC, 0xa408), lui(result, 0xa030));
task.forEach((word, n) => put(lui(a, word >>> 16), ori(a, a, word & 0xffff), sw(a, n * 4, IMEM)));
put(lui(a, 0x2900), sw(a, 0, DMEM), sw(0, 4, DMEM)); // one full sync
put(addiu(tasks, 0, 0), addiu(wrong, 0, 0));
const start = program.length;
put(ori(a, 0, 0x800), sw(a, 0, MI), ori(a, 0, 8), sw(a, 0x10, SP)); // no interrupts from before
put(sw(0, 0, PC), ori(a, 0, 0x10d), sw(a, 0x10, SP)); // go, and interrupt at the end
const first = program.length;
put(lw(a, 8, MI), andi(b, a, 0x21));
back(n => beq(b, 0, n), first);
put(addiu(c, 0, 0x20));
ahead(n => bne(b, c, n), [addiu(wrong, wrong, 1)]); // the graphics chip alone
const both = program.length;
put(lw(a, 8, MI), andi(b, a, 0x21), addiu(c, 0, 0x21));
back(n => bne(b, c, n), both);
put(addiu(tasks, tasks, 1), sw(tasks, 0, result), sw(wrong, 4, result), andi(a, tasks, 63));
const pause = program.length; // a different moment each time
put(addiu(a, a, -1));
back(n => i(1, a, 1, n), pause); // bgez
back(n => beq(0, 0, n), start);

const rom = Buffer.alloc(0x101000);
fs.readFileSync(path.join(root, 'demo/bumper.z64')).copy(rom, 0, 0, 0x1000); // its header and loader
program.forEach((word, n) => rom.writeUInt32BE(word, 0x1000 + n * 4));

async function count(threshold) {
  const gpu = await N64GPU.create(dawn, JSON.parse(fs.readFileSync(path.join(root, 'core/rdp/out/shaders.json'))));
  const wasmBinary = fs.readFileSync(path.join(out, 'core.wasm'));
  const core = await startCore(require(path.join(out, 'core.js')), { wasmBinary, print() {}, printErr: s => console.error(s) }, gpu);
  core.HEAPU8.set(rom, core._web_rom(rom.length) >>> 0);
  if (core._web_load(0, 1)) throw new Error('The program does not load.');
  core._web_recompiler(1);
  core._web_threshold(threshold);
  core._web_power();
  for (let field = 0; field < 120; field++) await core.run();
  const at = ((core._web_rdram() >>> 0) + 0x300000) >>> 2;
  return [core.HEAPU32[at], core.HEAPU32[at + 1]];
}

(async () => {
  globalThis.dawn = require('./dawn.cjs');
  let bad = false;
  for (const [way, threshold] of [
    ['translated', 1],
    ['interpreted', 0],
  ]) {
    const [done, early] = await count(threshold);
    const fine = done > 2000 && !early;
    bad ||= !fine;
    console.log(fine ? 'ok  ' : 'FAIL', `${way}: of ${done} tasks, the graphics chip was done before ${early}`);
  }
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.error(error);
  process.exit(1);
});
