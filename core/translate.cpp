// Turns the console's code into WebAssembly. Included by ares/n64/cpu/cpu.cpp in place of ares' own recompilers.
//
// One rule holds for everything here: whether a block is interpreted or runs as a function must never show, not in a
// register and not in a clock. So functions leave a block where interpret() does, count the same clocks, and give every
// instruction that needs more than a few lines of code to assist(), which is what interpret() uses too.
using JitWindow = CPU::Recompiler::Window;
using JitOp = CPU::Recompiler::Op;

u32 translated[4];  //blocks, bytes, modules, instructions, since the start

// ---- numbers with a decimal point, the quick way ----
// Common operands and results: zero, or an ordinary number. Everything else, and every rounding mode but the usual one,
// is left to the interpreter, which knows all rules of the console's unit.
namespace {

template<typename T> struct Shape;
template<> struct Shape<f32> { using Bits = u32; static constexpr u32 One = 1u << 23, Top = 0xffu << 23; };
template<> struct Shape<f64> { using Bits = u64; static constexpr u64 One = 1ull << 52, Top = 0x7ffull << 52; };
template<typename T> inline auto bits(T v) { return std::bit_cast<typename Shape<T>::Bits>(v); }
template<typename T> inline auto ordinary(T v) -> bool {
  using S = Shape<T>; auto b = bits(v) << 1;
  return !b || b - (S::One << 1) < (S::Top << 1) - (S::One << 1);
}
//the smallest ordinary number may have been rounded up to, which counts as an underflow
template<typename T> inline auto ordinaryResult(T v) -> bool {
  using S = Shape<T>; auto b = bits(v) << 1;
  return b - ((S::One << 1) + 1) < (S::Top << 1) - (S::One << 1) - 1;
}

//Is a * b anything else than r? For numbers with 53 bits, whose product needs up to 106.
auto productDiffers(f64 a, f64 b, f64 r) -> bool {
  auto split = [](f64 v, u64& m, s32& e) { u64 x = std::bit_cast<u64>(v); e = x >> 52 & 2047; m = x & (1ull << 52) - 1; if(e) m |= 1ull << 52; else e = 1; };
  u64 x, y, z; s32 i, j, k; split(a, x, i); split(b, y, j); split(r, z, k);
  s32 shift = k - i - j + 1075; if(shift < 0 || shift > 74) return true;
  return (u128)x * y != (u128)z << shift;
}

enum FloatOp : u32 { Add, Sub, Mul, Div, Sqrt };
template<u32 O, typename T> inline auto calculate(T a, T b, T& r, bool& inexact) -> bool {
  if(!ordinary(a) || O != Sqrt && !ordinary(b)) return false;
  if constexpr(O == Add) r = a + b;
  if constexpr(O == Sub) r = a - b;
  if constexpr(O == Mul) r = a * b;
  if constexpr(O == Div) r = a / b;
  if constexpr(O == Sqrt) r = std::is_same_v<T, f32> ? __builtin_sqrtf(a) : __builtin_sqrt(a);
  if constexpr(O == Add || O == Sub) {
    //exact when, and only when, both operands can be had back
    f64 x = a, y = O == Add ? b : -b, s = r;
    inexact = s - x != y || s - y != x;
    return r == 0 ? !inexact : ordinaryResult(r);
  } else {
    if(r == 0) { inexact = false; return O == Mul ? a == 0 || b == 0 : a == 0 && (O == Sqrt || b != 0); }
    if(!ordinaryResult(r)) return false;
    if constexpr(std::is_same_v<T, f32>) {
      if constexpr(O == Mul) inexact = (f64)a * b != r;
      if constexpr(O == Div) inexact = (f64)r * b != a;
      if constexpr(O == Sqrt) inexact = (f64)r * r != a;
    } else {
      if constexpr(O == Mul) inexact = productDiffers(a, b, r);
      if constexpr(O == Div) inexact = productDiffers(r, b, a);
      if constexpr(O == Sqrt) inexact = productDiffers(r, r, a);
    }
    return true;
  }
}

}

struct QuickFloat {
  using Status = CPU::FPU::ControlStatus;
  static auto done(bool inexact) -> bool {
    auto& csr = cpu.fpu.csr;
    u32 cause = (u32)inexact << Status::InexactBit;
    if(csr.enable.data & cause) return false;
    csr.cause.data = cause; csr.flag.data |= cause; cpu.fpu.late = 0;
    return true;
  }
  static auto put(u32 fd, f32 v) -> bool { cpu.fpu.r[fd].u64 = std::bit_cast<u32>(v); return true; }
  static auto put(u32 fd, f64 v) -> bool { cpu.fpu.r[fd].f64 = v; return true; }
  static auto put(u32 fd, s32 v) -> bool { cpu.fpu.r[fd].u64 = (u32)v; return true; }
  static auto put(u32 fd, s64 v) -> bool { cpu.fpu.r[fd].s64 = v; return true; }
  template<typename T> static auto get(u32 n) -> T { return std::is_same_v<T, f32> ? (T)cpu.fpu.r[n].f32 : (T)cpu.fpu.r[n].f64; }

  template<u32 O, typename T> static auto arithmetic(u32 fd, u32 fs, u32 ft) -> bool {
    T r; bool inexact;
    if(cpu.fpu.csr.roundMode || !calculate<O, T>(get<T>(fs), O == Sqrt ? T() : get<T>(ft), r, inexact)) return false;
    return done(inexact) && put(fd, r);
  }
  template<typename T> static auto compare(u32 fs, u32 ft, u32 condition) -> bool {
    T a = get<T>(fs), b = get<T>(ft); if(a != a || b != b) return false;
    cpu.fpu.csr.cause.data = 0; cpu.fpu.late = 0;
    cpu.fpu.csr.compare = (condition & 2 && a == b) || (condition & 4 && a < b);
    return true;
  }
  template<typename T> static auto sign(u32 fd, u32 fs, bool negate) -> bool {
    T a = get<T>(fs); if(!ordinary(a)) return false;
    done(false); return put(fd, negate ? -a : std::is_same_v<T, f32> ? (T)__builtin_fabsf(a) : (T)__builtin_fabs(a));
  }
  template<typename To, typename From> static auto toInteger(u32 fd, u32 fs, u32 mode) -> bool {
    From f = get<From>(fs); if(!ordinary(f)) return false;
    f64 x = f, v = mode == 0 ? __builtin_nearbyint(x) : mode == 1 ? __builtin_trunc(x) : mode == 2 ? __builtin_ceil(x) : __builtin_floor(x);
    if constexpr(sizeof(To) == 4) { if(!(x >= -0x1p31 && v < 0x1p31)) return false; }
    else if(!(x > -0x1p53 && x < 0x1p53)) return false;
    return done(v != x) && put(fd, (To)v);
  }
  template<typename T> static auto fromInteger(u32 fd, s64 v) -> bool {
    if(cpu.fpu.csr.roundMode || v >= 1ll << 55 || v < -(1ll << 55)) return false;
    T r = v; return done((s64)r != v) && put(fd, r);
  }
  template<typename To, typename From> static auto resize(u32 fd, u32 fs) -> bool {
    From f = get<From>(fs); if(!ordinary(f)) return false;
    To r = f; if(sizeof(To) < sizeof(From) && (cpu.fpu.csr.roundMode || f != 0 && !ordinaryResult(r))) return false;
    return done((f64)r != (f64)f) && put(fd, r);
  }
};

//Functions in the full form only note what the last operation was, as one of these, and its operands.
enum Late : u8 { LateNone, LateExact, LateS, LateD = LateS + Sqrt + 1, LateInteger = LateD + Sqrt + 1, LateDemote, LateTruncS, LateTruncD, LateNearS, LateNearD };

//Here follows what it leaves in `cause`. All of these operations took the quick way.
auto CPU::Recompiler::settleFloat() -> void {
  auto& fpu = self.fpu; u32 late = fpu.late; if(likely(!late)) return;
  fpu.late = 0;
  bool inexact = false;
  auto a = fpu.lateA, b = fpu.lateB;
  auto operation = [&]<typename T>(u32 o, T a, T b) {
    T r;
    if(o == Add) calculate<Add>(a, b, r, inexact);
    if(o == Sub) calculate<Sub>(a, b, r, inexact);
    if(o == Mul) calculate<Mul>(a, b, r, inexact);
    if(o == Div) calculate<Div>(a, b, r, inexact);
    if(o == Sqrt) calculate<Sqrt>(a, b, r, inexact);
  };
  switch(late) {
  case LateExact: break;
  case LateS ... LateS + Sqrt: operation(late - LateS, (f32)a.f32, (f32)b.f32); break;
  case LateD ... LateD + Sqrt: operation(late - LateD, (f64)a.f64, (f64)b.f64); break;
  case LateInteger: inexact = (s64)(f32)a.s32 != a.s32; break;
  case LateDemote: inexact = (f32)a.f64 != a.f64; break;
  case LateTruncS: inexact = __builtin_truncf(a.f32) != a.f32; break;
  case LateTruncD: inexact = __builtin_trunc(a.f64) != a.f64; break;
  case LateNearS: inexact = __builtin_nearbyintf(a.f32) != a.f32; break;
  case LateNearD: inexact = __builtin_nearbyint(a.f64) != a.f64; break;
  }
  fpu.csr.cause.data = (u32)inexact << FPU::ControlStatus::InexactBit;
}

//The operands of a float instruction: the first follows the mode that pairs registers, the others don't.
auto CPU::Recompiler::quickFloat(u32 i) -> bool {
  if(!self.scc.status.enable.coprocessor1) return false;
  using Q = QuickFloat;
  u32 fd = i >> 6 & 31, fs = i >> 11 & 31, ft = i >> 16 & 31, f = i & 63, mode = f & 3;
  if(!self.scc.status.floatingPointMode) fs &= ~1;
  switch(i >> 21 & 31) {
  case 16:
    switch(f) {
    case 0x00: return Q::arithmetic<Add, f32>(fd, fs, ft);
    case 0x01: return Q::arithmetic<Sub, f32>(fd, fs, ft);
    case 0x02: return Q::arithmetic<Mul, f32>(fd, fs, ft);
    case 0x03: return Q::arithmetic<Div, f32>(fd, fs, ft);
    case 0x04: return Q::arithmetic<Sqrt, f32>(fd, fs, 0);
    case 0x05: return Q::sign<f32>(fd, fs, false);
    case 0x07: return Q::sign<f32>(fd, fs, true);
    case 0x08: case 0x09: case 0x0a: case 0x0b: return Q::toInteger<s64, f32>(fd, fs, mode);
    case 0x0c: case 0x0d: case 0x0e: case 0x0f: return Q::toInteger<s32, f32>(fd, fs, mode);
    case 0x21: return Q::resize<f64, f32>(fd, fs);
    case 0x24: return Q::toInteger<s32, f32>(fd, fs, self.fpu.csr.roundMode);
    case 0x25: return Q::toInteger<s64, f32>(fd, fs, self.fpu.csr.roundMode);
    }
    return f >= 0x30 && Q::compare<f32>(fs, ft, f);
  case 17:
    switch(f) {
    case 0x00: return Q::arithmetic<Add, f64>(fd, fs, ft);
    case 0x01: return Q::arithmetic<Sub, f64>(fd, fs, ft);
    case 0x02: return Q::arithmetic<Mul, f64>(fd, fs, ft);
    case 0x03: return Q::arithmetic<Div, f64>(fd, fs, ft);
    case 0x04: return Q::arithmetic<Sqrt, f64>(fd, fs, 0);
    case 0x05: return Q::sign<f64>(fd, fs, false);
    case 0x07: return Q::sign<f64>(fd, fs, true);
    case 0x08: case 0x09: case 0x0a: case 0x0b: return Q::toInteger<s64, f64>(fd, fs, mode);
    case 0x0c: case 0x0d: case 0x0e: case 0x0f: return Q::toInteger<s32, f64>(fd, fs, mode);
    case 0x20: return Q::resize<f32, f64>(fd, fs);
    case 0x24: return Q::toInteger<s32, f64>(fd, fs, self.fpu.csr.roundMode);
    case 0x25: return Q::toInteger<s64, f64>(fd, fs, self.fpu.csr.roundMode);
    }
    return f >= 0x30 && Q::compare<f64>(fs, ft, f);
  case 20:
    if(f == 0x20) return Q::fromInteger<f32>(fd, self.fpu.r[fs].s32);
    if(f == 0x21) return Q::fromInteger<f64>(fd, self.fpu.r[fs].s32);
    return false;
  case 21:
    if(f == 0x20) return Q::fromInteger<f32>(fd, self.fpu.r[fs].s64);
    if(f == 0x21) return Q::fromInteger<f64>(fd, self.fpu.r[fs].s64);
    return false;
  }
  return false;
}

//Clocks beyond the usual two that an instruction takes: what the interpreter adds with step() when nothing unusual happens.
auto CPU::Recompiler::extraCost(u32 i) -> u32 {
  u32 f = i & 63;
  switch(i >> 26) {
  case 0x00:
    switch(f) {
    case 0x18: case 0x19: return (5 - 1) * 2;
    case 0x1a: case 0x1b: return (37 - 1) * 2;
    case 0x1c: case 0x1d: return (8 - 1) * 2;
    case 0x1e: case 0x1f: return (69 - 1) * 2;
    }
    return 0;
  case 0x11: {
    u32 format = i >> 21 & 31; bool wide = format == 17;
    if(format < 16) return 0;
    if(format >= 20) return (5 - 1) * 2;
    switch(f) {
    case 0x00: case 0x01: return (3 - 1) * 2;
    case 0x02: return wide ? (8 - 1) * 2 : (5 - 1) * 2;
    case 0x03: case 0x04: return wide ? (58 - 1) * 2 : (29 - 1) * 2;
    case 0x05: case 0x06: case 0x07: case 0x21: return 0;
    case 0x20: return (2 - 1) * 2;
    }
    return f < 0x30 ? (5 - 1) * 2 : 0;
  }
  //a hit in the data cache
  case 0x1a: case 0x1b: case 0x31: case 0x35: case 0x39: case 0x3d: case 0x37: case 0x3f: return 1 * 2;
  }
  return i >> 26 >= 0x20 && i >> 26 <= 0x2e ? 1 * 2 : 0;
}

// ---- interpreting ----

//Runs one instruction with the pipeline as it stands. True if the block is over: a branch was taken before this
//instruction, or it raised an exception or changed the code.
inline auto CPU::Recompiler::execute(const Op& op) -> bool {
  auto& pipeline = self.pipeline;
  pipeline.begin();
  if(op.instruction >> 26 == 0x11 && quickFloat(op.instruction)) self.step(extraCost(op.instruction));
  else self.decoderEXECUTE(op.instruction);
  self.ipu.r[0].u64 = 0;
  self.clock += op.flags & Op::Endless ? 64 * 2 : 1 * 2;
  bool over = pipeline.state & Pipeline::EndBlock;
  pipeline.end();
  if(unlikely(self.scc.sysadFrozen || self.scc.nmiPending)) self.forceSynchronize();
  return over;
}

auto CPU::Recompiler::fillLine(u32 n) -> void {
  auto& window = *active;
  auto& line = self.icache.line(window.vaddr + n * 4); u32 address = window.address + n * 4;
  if(unlikely(!(window.key & Mapped))) return line.fill(address, self);
  self.step(48 * 2);
  rdram.ram.touchRead(address);
  std::memcpy(line.words, rdram.ram.data + (address & ~31), 32);
  line.tagKey = address & ~0xfffu | 1;
}

//Interprets from instruction n to the end of the block. Returns where the next one starts, or Never if the window was left.
auto CPU::Recompiler::interpret(Window& window, u32 n) -> u32 {
  while(true) {
    auto& op = window.ops[n];
    #if defined(BLOCK_TRACE)
    if(callInstructionPrologue) self.instructionPrologue(self.ipu.pc, op.instruction);
    #endif
    if(op.flags & Op::Guard) {
      if(self.icache.line(window.vaddr + n * 4).tagKey != (window.address + n * 4 & ~0xfffu | 1)) fillLine(n);
    }
    if(execute(op)) return Never;
    if(op.flags & Op::Check && self.clock >= self.jitClockTarget) return Never;
    if(++n == window.ops.size()) return Never;
    if(window.at(n)) return n;
  }
}

//What functions call for an instruction they can't do themselves, or not this time. Returns whether the block is over.
//A function keeps no clock: `budget` is what was left of it at the start of the window, and `before` says how far it is.
auto CPU::Recompiler::assist(u32 n, u32 taken) -> u32 {
  auto& window = *active; auto& op = window.ops[n];
  settleFloat();
  u64 vaddr = window.vaddr + n * 4;
  self.clock = self.jitClockTarget - self.ipu.budget + op.before;
  auto& pipeline = self.pipeline;
  self.ipu.pc = pipeline.pc = vaddr;
  pipeline.nextpc = vaddr + 4;
  pipeline.state = 0;
  if(op.flags & Op::Delay) {
    pipeline.state = Pipeline::DelaySlot;
    if(taken) pipeline.state |= Pipeline::EndBlock, pipeline.nextpc = op.flags & Op::Dynamic ? self.ipu.target : window.vaddr + op.target;
  }
  if(execute(op)) return 1;
  lookFloat();
  self.clock -= op.before + op.cost;
  self.ipu.budget = self.jitClockTarget - self.clock;
  return 0;
}

//Whether memory is as it nearly always is. Then the ways below may go straight to it.
static auto memoryIsPlain() -> bool { return rdram.mapIdentity && !system.homebrewMode && !(mi.io.ebusTestMode | mi.io.repeatMode); }

//Writes a line of the data cache back. Returns whether it did: it doesn't if the code at work might be in that memory.
inline auto CPU::Recompiler::putBack(DataCache::Line& line) -> bool {
  u32 to = line.tagKey & ~0xfffu | line.index; auto words = line.data();
  if(unlikely(to >= rdram.ram.size || to >> SectionShift == activeSection)) return false;
  invalidateRange(to, 16);
  rdram.ram.touchWrite(to);
  _mm_store_si128((v128*)(rdram.ram.data + to), _mm_load_si128((const v128*)words)); rdram.hidden.updateWords4(to, words);
  self.profile.dcacheWritebacks++; self.ipu.budget -= 40 * 2;
  return true;
}

//Brings the line of an address in ordinary cached memory into the data cache, as DataCache::read() does. Returns whether
//it did: everything out of the ordinary is left to assist(). `low` has the bits that must be zero for the alignment.
auto CPU::Recompiler::bring(u64 vaddr, u32 low) -> u32 {
  u32 address = (u32)vaddr - 0x8000'0000u;
  if(unlikely((s64)(s32)vaddr != (s64)vaddr || address >= rdram.ram.size || address & low || !memoryIsPlain())) return 0;
  auto& line = self.dcache.lines[address >> 4 & 511];
  if(line.valid() && line.dirty && !putBack(line)) return 0;
  rdram.ram.touchRead(address);
  _mm_store_si128((v128*)line.data(), _mm_load_si128((const v128*)(rdram.ram.data + (address & ~15))));
  line.dirty = 0; line.tagKey = address & ~0xfffu; line.setValid(true);
  self.profile.dcacheMisses++;
  self.ipu.budget -= (40 - 1) * 2;  //beyond what a hit takes
  return 1;
}

//Instructions that are too long to write out but don't need all that assist() sets up: cache commands, reads of control
//registers, and loads and stores of parts of a word. Returns whether it was done.
auto CPU::Recompiler::shortly(u32 n, u64 vaddr) -> u32 {
  u32 i = active->ops[n].instruction, op = i >> 26; auto& rt = self.ipu.r[i >> 16 & 31];
  if(op == 0x10) {
    u32 rd = i >> 11 & 31; if(rd == 9 || rd == 1) return 0;  //these depend on the clock
    rt.u64 = s32(self.getControlRegister(rd)); self.ipu.r[0].u64 = 0;
    return 1;
  }
  u32 address = (u32)vaddr - 0x8000'0000u;
  if((s64)(s32)vaddr != (s64)vaddr || address >= rdram.ram.size || !memoryIsPlain()) return 0;
  auto& data = self.dcache.lines[address >> 4 & 511]; bool hit = data.hit(address);
  if(op != 0x2f) {
    if(!hit && !bring(vaddr & ~7ull, 0)) return 0;
    auto& rs = self.ipu.r[i >> 21 & 31]; s16 imm = i;
    switch(op) {
    case 0x1a: self.LDL(rt, rs, imm); break;
    case 0x1b: self.LDR(rt, rs, imm); break;
    case 0x22: self.LWL(rt, rs, imm); break;
    case 0x26: self.LWR(rt, rs, imm); break;
    case 0x2a: self.SWL(rt, rs, imm); break;
    case 0x2c: self.SDL(rt, rs, imm); break;
    case 0x2d: self.SDR(rt, rs, imm); break;
    case 0x2e: self.SWR(rt, rs, imm); break;
    }
    self.ipu.r[0].u64 = 0;
    return 1;
  }
  if(address & 3) return 0;  //an exception
  auto& code = self.icache.line(vaddr);
  switch(i >> 16 & 31) {  //as in CPU::CACHE()
  case 0x00: code.tagKey = address & ~0xfffu; return 1;
  case 0x10: if(code.hit(address)) code.setValid(false); return 1;
  case 0x01: {
    bool valid = data.valid(); if(valid && data.dirty && !putBack(data)) return 0;
    if(valid) data.tagKey = address & ~0xfffu;
    data.setValid(false); return 1;
  }
  case 0x11: if(hit) data.setValid(false); return 1;
  case 0x15: if(hit) { if(data.dirty && !putBack(data)) return 0; data.setValid(false); } return 1;
  case 0x19: if(hit && data.dirty) { if(!putBack(data)) return 0; data.dirty = 0; } return 1;
  }
  return 0;
}

// ---- finding blocks ----

//Memory may hold anything now. Windows stay known: they are compared with memory before they are used again.
auto CPU::Recompiler::reset() -> void {
  for(auto& [_, list] : windows) for(auto& window : list) for(auto& block : window->blocks) block.linked = false;
  sections.clear(); sections.resize(SectionCount);
  sectionDirty.assign(SectionCount, 0);
  for(auto& q : quick) q.vaddr = 1;
  for(auto& jump : jumps) jump.clear();
  forgetPages();
  for(auto window : wanted) window->queued = false;
  wanted.clear(); waited = 0;
  active = nullptr; activeSection = Never;
}

auto CPU::Recompiler::key() -> u32 {
  static_assert(sizeof(self.scc.status) <= sizeof(keyInputs));
  u64 in[3] = {};
  std::memcpy(in, &self.scc.status, sizeof(self.scc.status));
  if(likely(!(in[0] ^ keyInputs[0] | in[1] ^ keyInputs[1] | in[2] ^ keyInputs[2]) && rdram.mapIdentity == keyOther)) return keyValue;
  std::memcpy(keyInputs, in, sizeof(in));
  keyOther = rdram.mapIdentity;
  auto& status = self.scc.status;
  bool kernel = status.exceptionLevel || status.errorLevel || !status.privilegeMode;
  bool reversed = !status.exceptionLevel && !status.errorLevel && status.privilegeMode >= 2 && status.reverseEndian;
  bool extended = status.privilegeMode == 1 ? status.supervisorExtendedAddressing : status.userExtendedAddressing;
  return keyValue = (status.enable.coprocessor1 ? Float : 0) | (status.floatingPointMode ? Float64 : 0)
                  | (kernel ? Kernel : 0) | (!kernel && !extended ? NoLong : 0) | (reversed ? Reversed : 0) | (keyOther ? Mapped : 0);
}

//The code in this section may have changed: every block has to be looked up again before it runs.
auto CPU::Recompiler::unlink(u32 index) -> void {
  sectionDirty[index] = 1;
  if(sections[index]) for(auto list : sections[index]->blocks) for(auto block = list; block; block = block->next) {
    block->linked = false;
    u32 vaddr = block->window->vaddr + block->index * 4;
    if(auto& jump = jumps[vaddr >> 2 & 0xfff]; jump.window == block->window) jump.clear();
  }
}

//Finds the block at an address the running code goes on to, if that can be told without raising an exception.
inline auto CPU::Recompiler::follow(u64 vaddr, const Window& from) -> Block* {
  if(vaddr & 3 || (s64)(s32)vaddr != (s64)vaddr || !(from.key & Kernel)) return nullptr;
  if(vaddr >= 0xffff'ffff'8000'0000 && vaddr < 0xffff'ffff'a000'0000) return block(vaddr, vaddr & 0x1fff'ffff);
  auto& page = pages[vaddr >> SectionShift & 63];
  if(page.vaddr != (vaddr & ~0xfffull) || page.space != self.scc.tlb.addressSpaceID) {
    auto access = self.devirtualize<Read, Word>(vaddr, false, false);
    if(!access || !access.cache) return nullptr;
    page = {vaddr & ~0xfffull, access.paddr & ~0xfffu, (u8)self.scc.tlb.addressSpaceID};
  }
  return block(vaddr, page.address | vaddr & 0xfff);
}

inline auto CPU::Recompiler::block(u64 vaddr, u32 address) -> Block* {
  auto& q = quick[(u32)vaddr >> 2 & 0xfff];
  u32 key = this->key();
  if(likely(q.vaddr == vaddr && q.address == address && q.key == key && q.block->linked)) return q.block;
  if(!isRdramAddress(address)) return nullptr;
  auto block = blockSlow(vaddr, address, key);
  if(block) q = {vaddr, address, key, block};
  return block;
}

auto CPU::Recompiler::section(u32 address) -> Section& {
  auto index = sectionIndex(address);
  auto& section = sections[index];
  if(!section) section = std::make_unique<Section>();
  if(sectionDirty[index]) {
    *section = {};
    sectionDirty[index] = 0;
  }
  return *section;
}

auto CPU::Recompiler::blockSlow(u64 vaddr, u32 address, u32 key) -> Block* {
  auto& section = this->section(address);
  auto& list = section.blocks[(address & SectionMask) >> 2];
  for(auto block = list; block; block = block->next) {
    auto& window = *block->window;
    if(window.key == key && window.vaddr + block->index * 4 == vaddr) return block;
  }

  //what is translated has to be in the instruction cache as it is in memory, or in neither
  u32 page = address & ~SectionMask;
  if(!(page + 0xfe0 <= 0x07ff'ffff) || !self.icache.coherent(vaddr, address)) return nullptr;

  auto& known = windows[name(vaddr, address, key)];
  Window* window = nullptr;
  if(key & Mapped) for(auto& candidate : known) {
    if(candidate->vaddr != vaddr || candidate->address != address || candidate->key != key) continue;
    bool same = true; u32 count = candidate->ops.size();
    for(u32 a = address & ~(RDRAM::Writable::PageSize - 1); a < address + count * 4; a += RDRAM::Writable::PageSize) rdram.ram.touchRead(a);
    auto memory = (const u32*)(rdram.ram.data + address);
    for(u32 n = 0; n < count && same; n++) same = memory[n] == candidate->ops[n].instruction;
    if(same) { window = candidate.get(); break; }
  }
  std::unique_ptr<Window> fresh;
  if(!window) { fresh = plan(vaddr, address, key); window = fresh.get(); }

  for(u32 n = 1; n < window->ops.size(); n++) {
    if(window->ops[n].flags & Op::Guard && !self.icache.coherent(vaddr + n * 4, address + n * 4)) return nullptr;
  }
  if(fresh) known.push_back(std::move(fresh)), opCount += window->ops.size();
  window->used = period; window->age = 0;

  for(auto& block : window->blocks) {
    u32 at = address + block.index * 4;
    auto& place = section.blocks[(at & SectionMask) >> 2];
    if(block.index) {
      bool taken = false;
      for(auto other = place; other; other = other->next) {
        if(other->window->key == key && other->window->vaddr + other->index * 4 == vaddr + block.index * 4) taken = true;
      }
      if(taken) continue;
    }
    block.next = place; place = &block; block.linked = true;
  }
  for(u32 line = (address & SectionMask) >> LineShift; line <= (address + window->ops.size() * 4 - 1 & SectionMask) >> LineShift; line++) section.lines[line] = 1;
  return &window->blocks[0];
}

// Decides which instructions belong together, and where they can be entered.
auto CPU::Recompiler::plan(u64 vaddr, u32 address, u32 key, const u32* words) -> std::unique_ptr<Window> {
  auto result = std::make_unique<Window>(); auto& window = *result;
  window.vaddr = vaddr; window.address = address; window.key = key;
  Thread thread;
  std::vector<OpInfo> info;
  auto& ops = window.ops;
  for(bool last = false;;) {
    u32 at = address + ops.size() * 4;
    u32 instruction = words ? words[ops.size()] : bus.read<Word>(at ^ (key & Reversed ? 4 : 0), thread, RBusDevice::ARES_JIT);
    auto i = self.decoderEXECUTEInfo(instruction);
    ops.push_back({.instruction = instruction}); info.push_back(i);
    if(last) break;
    if(!i.branch() && (i.jitStateKeyMayChange() || i.countCompareWrite())) break;
    if(!(at + 4 & SectionMask)) break;
    last = i.unconditionalJump() && !i.unconditionalJumpAndLink();
  }

  u32 count = ops.size();
  std::vector<u8> entry(count); entry[0] = 1;
  auto enter = [&](s64 n) { if(n >= 0 && n < count && !(n && info[n - 1].branch())) entry[n] = 1; };
  for(u32 n = 0; n < count; n++) {
    auto& op = ops[n]; u32 i = op.instruction;
    if((s64)(s32)vaddr != (s64)vaddr) window.plain = true;
    if(i == 0x1000'ffff || i == (2 << 26 | (u32)(vaddr + n * 4 >> 2 & 0x3ff'ffff))) op.flags |= Op::Endless;
    op.cost = (op.flags & Op::Endless ? 64 * 2 : 1 * 2) + extraCost(i);
    if(!info[n].branch()) continue;
    if(n && info[n - 1].branch()) window.plain = true;
    bool jump = info[n].unconditionalJump(), known = true;
    s64 target = (s64)n + 1 + s16(i);
    if(jump) {
      known = i >> 26;  //otherwise to a register
      if(known) target = (s64)((vaddr + n * 4 + 4 & 0xffff'ffff'f000'0000ull | (i & 0x3ff'ffff) << 2) - vaddr) >> 2;
      if(info[n].unconditionalJumpAndLink()) enter(n + 2);
    } else if(i >> 26 != 0x11 || key & Float) {
      enter(target); enter(n + 2);
    }
    if(n + 1 == count) continue;
    auto& slot = ops[n + 1];
    slot.flags |= Op::Delay | (jump ? 0 : Op::Check) | (known ? 0 : Op::Dynamic);
    slot.target = target * 4;
    if(info[n + 1].jitStateKeyMayChange() || info[n + 1].countCompareWrite()) slot.flags |= Op::Loose;
  }

  u32 before = 0;
  for(u32 n = 0; n < count; n++) {
    auto& op = ops[n];
    op.before = before; before += op.cost;
    if(entry[n]) {
      Block block; block.window = &window; block.index = n;
      block.idle = op.flags & Op::Endless && n + 1 < count && !ops[n + 1].instruction;
      window.blocks.push_back(block);
    }
    op.block = window.blocks.size() - 1;
    if(entry[n] || !(vaddr + n * 4 & 0x1f)) op.flags |= Op::Guard;
  }
  return result;
}

// ---- running ----

// What a function returns: how it was left, and after which instruction. 0 if assist() has done everything already.
enum Exit : u32 {
  Over  = 0,
  Taken = 1,  //the branch before is taken
  Next  = 2,  //on to the next instruction, but time is up or the window ends
  Skip  = 3,  //a likely branch that isn't taken leaves out its delay slot
  Clock = 4,  //assist() did the last instruction of the window
  Go    = 5,  //the next instruction isn't part of the function
  ExitBits = 3,
};

// Runs blocks until time is up or CPU::instruction() has to take a look.
auto CPU::Recompiler::run(Block* block) -> void {
  auto& ipu = self.ipu; auto& pipeline = self.pipeline;
  bool entered = true;
  while(true) {
    auto& window = *block->window;
    active = &window; activeSection = window.address >> SectionShift;
    if(!block->function || unlikely(pipeline.state)) {
      if(entered) block->entered = true;
      if(++block->runs >= threshold && !block->function) want(&window);
      u32 n = interpret(window, block->index);
      if(n == Never) break;
      block = window.at(n); entered = false;
      continue;
    }

    entered = true;
    if(onward) {
      u32 vaddr = window.vaddr + block->index * 4; auto& jump = jumps[vaddr >> 2 & 0xfff];
      if(jump.address != vaddr || jump.window != &window) {
        jump = {vaddr, window.key, block->function, block->entry, &window, activeSection, (s32)window.ops[block->index].before};
        if(isMapped(vaddr)) mapped.push_back(&jump);
      }
    }
    ipu.budget = self.jitClockTarget - self.clock + window.ops[block->index].before;
    webCount[3]++;
    lookFloat();
    u32 exit = ((u32 (*)(u32, u32))(uintptr_t)block->function)(0, block->entry);
    settleFloat();
    if(exit == Over) break;
    //one function may have led to another
    auto& last = *active;
    u32 n = exit >> ExitBits; auto& op = last.ops[n];
    self.clock = self.jitClockTarget - ipu.budget + op.before + op.cost;
    exit &= (1 << ExitBits) - 1;
    if(exit == Clock) break;
    u64 next = last.vaddr + n * 4 + (exit == Skip ? 8 : 4);
    if(exit == Taken) next = op.flags & Op::Dynamic ? ipu.target : last.vaddr + op.target;
    ipu.pc = pipeline.pc = next;
    pipeline.nextpc = next + 4;
    if(exit == Go && !(op.flags & Op::Check && self.clock >= self.jitClockTarget)) {
      block = &last.blocks[last.ops[n + 1].block];
      continue;
    }
    if(self.clock >= self.jitClockTarget || !onward) break;

    block = &last.blocks[op.block];
    if(block->idle && next == last.vaddr + block->index * 4 && skipIdle) {
      //back at the start, and nothing but the next event ends this loop: the passes that fit before it change only the clock
      self.clock += (self.jitClockTarget - self.clock + IdlePassClocks - 1) / IdlePassClocks * IdlePassClocks;
      break;
    }
    //on to the next block
    if(exit == Taken && op.link && op.link->linked && !(op.flags & Op::Loose)) block = op.link;
    else {
      auto found = follow(next, last);
      if(!found) break;
      //the code of a page can only lead to itself, or to addresses that always mean the same
      if(exit == Taken && !(op.flags & Op::Dynamic) && ((next ^ last.vaddr) < SectionSize || !isMapped(next))) op.link = found;
      block = found;
    }
    NOTE(1, ipu.pc, self.clock, self.jitClockTarget - self.clock);
  }
  activeSection = Never;
}

auto CPU::Recompiler::want(Window* window) -> void {
  if(window->plain || !threshold) return;
  if(!window->queued) window->queued = true, wanted.push_back(window);
  waited += window->ops.size();
  if(wanted.size() >= batch || waited >= patience) translateWanted();
}

// ---- writing WebAssembly ----

namespace {

using namespace wasm;

//Functions of the core that generated code may call, in the order of the imports.
enum Import : u32 { Assist, AssistDelay, FillLine, Long, FloatAny, AddS, SubS, MulS, DivS, AddD, SubD, MulD, DivD, CompareS, CompareD, Bring, Shortly, Imports };

//The parameters of every function: how deep in calls it is (0 where functions jump to each other), and the number of the entry.
enum Parameter : u32 { Depth, Entry };

struct Writer {
  using R = CPU::Recompiler; using Op = R::Op;
  R::Window& window;
  const bool full;                              //the form of the function
  bool light = false;                           //it calculates in the short form
  Bytes b;
  std::vector<u8> locals;                       //types, after the two parameters
  enum : u32 { Lo = 32, Hi = 33, Registers = 34 };
  s32 slot[Registers];                          //local that belongs to a register
  bool held[Registers], small[Registers];       //its value is in the local; it is a 32-bit number
  bool fixed[Registers]; s64 value[Registers];  //its value is known
  s32 address = -1, line = -1, wide = -1, taken = -1;
  s32 how = -1, where = -1, spent = -1;         //what onward() needs to know
  bool leads = false;                           //onward() is needed
  bool reaches = false;                         //the block before goes on into this one
  u32 depth = 0;                                //blocks around the code, inside the one that Over leaves
  u32 n = 0;                                    //the instruction at work
  u32 count = 0;                                //instructions so far
  enum : u32 { Not, Always, Maybe } branch = Not;  //what a delay slot knows about the branch before it

  Writer(R::Window& window, bool full) : window(window), full(full) { for(auto& s : slot) s = -1; }

  auto op(u8 v) -> void { b.push_back(v); }
  Hints hints;
  auto rarely(u8 v) -> void { hints.push_back({(u32)b.size(), 0}); op(v); }   //a branch that is hardly ever taken
  auto mostly(u8 v) -> void { hints.push_back({(u32)b.size(), 1}); op(v); }   //and one that nearly always is
  auto local(u8 type) -> u32 { locals.push_back(type); return locals.size() + 1; }
  auto need(s32& l, u8 type) -> u32 { if(l < 0) l = local(type); return l; }
  auto get(u32 l) -> void { op(0x20); leb(b, l); }
  auto set(u32 l) -> void { op(0x21); leb(b, l); }
  auto tee(u32 l) -> void { op(0x22); leb(b, l); }
  auto i32(s32 v) -> void { op(0x41); sleb(b, v); }
  auto i64(s64 v) -> void { op(0x42); sleb(b, v); }
  auto memory(u8 o, u32 offset) -> void { op(o); op(0); leb(b, offset); }
  auto base() -> void { i32(0); }  //all of the core is at a fixed address
  template<typename T> static auto at(T& field) -> u32 { return (u32)(uintptr_t)&field; }
  template<typename T> static auto fixedAt(T& field) -> u32 { return (u32)(uintptr_t)&field; }

  auto has(u32 index) -> bool { for(auto part : parts) if(part->index == index) return true; return false; }
  auto forget() -> void {
    for(u32 r = 0; r < Registers; r++) held[r] = small[r] = fixed[r] = false;
    fixed[0] = small[0] = true; value[0] = 0;
    for(u32 r = 0; r < 32; r++) lostReal(r);
    knowsEasy = false;
  }
  static auto offset(u32 r) -> u32 { return at(cpu.ipu.r[0]) + r * 8; }

  //---- registers ----
  auto read(u32 r) -> void {
    if(fixed[r]) return i64(value[r]);
    if(held[r]) return get(slot[r]);
    if(slot[r] < 0) slot[r] = local(I64);
    base(); memory(i64_load, offset(r)); tee(slot[r]); held[r] = true;
  }
  auto read32(u32 r) -> void { if(fixed[r]) return i32((s32)value[r]); read(r); op(i32_wrap); }
  //a value that has the sign of its lower half in the upper one
  auto readSmall(u32 r) -> void { read(r); if(!small[r]) op(i64_extend32_s); }
  //base(), then the value, then store()
  auto store(u32 r, bool isSmall) -> void {
    if(slot[r] < 0) slot[r] = local(I64);
    tee(slot[r]); memory(i64_store, offset(r)); held[r] = true; small[r] = isSmall; fixed[r] = false;
  }
  auto constant(u32 r, s64 v) -> void {
    if(!r) return;
    base(); i64(v); memory(i64_store, offset(r)); held[r] = false; fixed[r] = true; value[r] = v; small[r] = (s32)v == v;
  }
  auto lost(u32 r) -> void { if(r) held[r] = small[r] = fixed[r] = false; }

  //---- leaving, and calling the core ----
  auto exit(u32 kind) -> void { i32(n << ExitBits | kind); op(return_); }
  auto exitIf(u32 kind) -> void { rarely(if_); op(Void); exit(kind); op(end_); }
  //Leaves for code that isn't part of this function, whose address is on the stack. If time is left, onward() goes there.
  auto away(u32 kind) -> void {
    auto& o = window.ops[n];
    if(!(window.key & R::Kernel) || o.flags & Op::Loose) { op(drop_); return exit(kind); }
    leads = true;
    set(need(where, I32)); i32(n << ExitBits | kind); set(need(how, I32)); i32(o.before + o.cost); set(need(spent, I32)); op(br); leb(b, depth + 1);
  }
  auto onward() -> void;
  auto top() -> void { op(br); leb(b, depth - 1); }  //back to where the entry is looked at
  auto overIf() -> void { rarely(br_if); leb(b, depth); }
  auto call(u32 f) -> void { op(call_); leb(b, f); }
  auto assist() -> void {
    note();
    i32(n);
    if(branch == Not) call(Assist);
    else { if(branch == Always) i32(1); else get(taken); call(AssistDelay); }
    overIf();
  }
  //condition for the slow way on the stack
  template<typename F, typename G> auto unless(F&& after, G&& quick) -> void {
    rarely(if_); op(Void); depth++;
    assist(); after();
    op(else_); quick(); op(end_); depth--;
  }

  auto guard() -> void {
    u64 v = window.vaddr + n * 4; u32 p = window.address + n * 4;
    i32(0); memory(i32_load, fixedAt(cpu.icache.line(v).tagKey)); i32(p & ~0xfffu | 1); op(i32_ne);
    rarely(if_); op(Void); i32(n); call(FillLine); op(end_);
  }

  //---- memory ----
  // An address is looked up in the data cache: `key` holds the address a line stands for if it is in ordinary cached
  // memory. Low bits that must be zero stay in the comparison, so that it fails for a wrong alignment too.
  template<typename F, typename G> auto access(u32 rs, s16 offset, u32 size, bool writes, F&& after, G&& quick) -> void {
    s64 mask = ~0xfffll | size - 1;
    if(!(window.key & R::Kernel) || window.key & R::Reversed) return assist(), after();
    if(fixed[rs]) {
      u64 v = value[rs] + offset;
      if(v < 0xffff'ffff'8000'0000 || v >= 0xffff'ffff'a000'0000 || v & size - 1) return assist(), after();
      auto& l = cpu.dcache.lines[v >> 4 & 0x1ff];
      op(block_); op(Void); depth++;
      i32(0); memory(i64_load, fixedAt(l.key)); i64(v & mask); op(i64_ne);
      missed([&] { i64(v); }, size, after);
      if(writes) i32(0), i32(1), memory(i32_store8, fixedAt(l.dirty));
      quick([&] { i32(0); }, fixedAt(cpu.dcache.words) + ((u32)v & 0x1fff ^ (size == 1 ? 3 : size == 2 ? 2 : 0)));
      op(end_); depth--;
      return;
    }
    if(address < 0) address = local(I64);
    op(block_); op(Void); depth++;
    read(rs); if(offset) i64(offset), op(i64_add); tee(address); i64(mask); op(i64_and);
    get(address); op(i32_wrap); i32(0x1ff0); op(i32_and);
    if(writes) { if(line < 0) line = local(I32); tee(line); }
    memory(i64_load, fixedAt(cpu.dcache.lines[0].key)); op(i64_ne);
    missed([&] { get(address); }, size, after);
    if(writes) get(line), i32(1), memory(i32_store8, fixedAt(cpu.dcache.lines[0].dirty));
    quick([&] {
      get(address); op(i32_wrap); i32(0x2000 - size); op(i32_and);
      if(size == 1) i32(3), op(i32_xor);
      if(size == 2) i32(2), op(i32_xor);
    }, fixedAt(cpu.dcache.words));
    op(end_); depth--;
  }
  //The line isn't there: once it has been brought in, the quick way goes on. Otherwise assist() does it all.
  template<typename F, typename G> auto missed(F&& where, u32 size, G&& after) -> void {
    rarely(if_); op(Void); depth++;
    where(); i32(size - 1); call(Bring); op(i32_eqz);
    rarely(if_); op(Void); depth++;
    assist(); after(); op(br); leb(b, 2);
    op(end_); depth--; op(end_); depth--;
  }
  auto load(u32 rt, u32 rs, s16 offset, u32 size, u8 o) -> void {
    auto after = [&] { if(rt && slot[rt] >= 0) base(), memory(i64_load, this->offset(rt)), set(slot[rt]); };
    if(rt && slot[rt] < 0) slot[rt] = local(I64);
    read(rs); op(0x1a);  //into its local, before the ways part
    bool same = rs == rt;
    access(rs, offset, size, false, after, [&](auto&& where, u32 memoryOffset) {
      if(!rt) return;
      base(); where(); memory(o, memoryOffset); if(size == 8) i64(32), op(i64_rotl);
      tee(slot[rt]); memory(i64_store, this->offset(rt));
    });
    if(rt) held[rt] = true, fixed[rt] = false, small[rt] = o != i64_load && o != i64_load32_u;
  }
  auto save(u32 rt, u32 rs, s16 offset, u32 size, u8 o) -> void {
    read(rt); op(0x1a);
    access(rs, offset, size, true, [] {}, [&](auto&& where, u32 memoryOffset) {
      where(); read(rt); if(size == 8) i64(32), op(i64_rotl); memory(o, memoryOffset);
    });
  }
  //numbers of the float unit, which stay in memory
  auto cell(u32 r, bool wide) -> u32 {
    u32 o = at(cpu.fpu.r[0]);
    if(window.key & R::Float64) return o + r * 8;
    return o + (r & ~1) * 8 + (!wide && r & 1 ? 4 : 0);
  }
  auto loadFloat(u32 ft, u32 rs, s16 offset, bool wide) -> void {
    lostCell(ft);
    bool keeps = full && (window.key & R::Float64 || !(ft & 1)); auto& real = reals[wide][ft]; u32 type = wide ? F64 : F32;
    access(rs, offset, wide ? 8 : 4, false, [&] { if(keeps) loadReal(ft, wide); }, [&](auto&& where, u32 memoryOffset) {
      base(); where(); memory(wide ? i64_load : i32_load, memoryOffset); if(wide) i64(32), op(i64_rotl);
      if(keeps) tee(need(spare[wide].pattern, wide ? I64 : I32));
      memory(wide ? i64_store : i32_store, cell(ft, wide));
      if(keeps) get(spare[wide].pattern), op(wide ? f64_reinterpret : f32_reinterpret), set(need(real.slot, type));
    });
    if(keeps) real.held = true, real.fine = false;
  }
  auto saveFloat(u32 ft, u32 rs, s16 offset, bool wide) -> void {
    access(rs, offset, wide ? 8 : 4, true, [] {}, [&](auto&& where, u32 memoryOffset) {
      where(); base(); memory(wide ? i64_load : i32_load, cell(ft, wide)); if(wide) i64(32), op(i64_rotl);
      memory(wide ? i64_store : i32_store, memoryOffset);
    });
  }

  //---- numbers with a decimal point ----
  // The registers of the float unit are always in memory, too, but the full form keeps their values at hand as 32-bit and
  // as 64-bit numbers. `easy` is 1 as long as the usual rounding applies, inexact results are nothing new, and all numbers
  // looked at so far are zero or ordinary. An operation then takes the quick way if its result is an ordinary number, too.
  // What it leaves in `cause` takes longer to work out than the operation itself, and the next one replaces it. So the
  // last operation is only noted, for Recompiler::settleFloat(), and that not before somebody might want to know.
  struct Real { s32 slot = -1; bool held = false, fine = false; };  //its local, whether the value is there, and whether `easy` knows it
  struct Spare { s32 first = -1, second = -1, result = -1, pattern = -1; };
  struct Note { bool any = false, wide = false; u32 operands = 0; };
  Real reals[2][32]; Spare spare[2]; Note noting;
  s32 easy = -1, kind = -1;
  bool knowsEasy = false;

  auto op(u8 o, bool wide) -> void { op(wide ? wider(o) : o); }
  auto memory(u8 o, bool wide, u32 offset) -> void { memory(wide ? wider(o) : o, offset); }
  auto lostReal(u32 r) -> void { reals[0][r].held = reals[1][r].held = false; }
  auto lostCell(u32 r) -> void { lostReal(r); lostReal(r & ~1); }  //one of a pair, maybe
  auto loadReal(u32 r, bool wide) -> void { i32(0); memory(f32_load, wide, at(cpu.fpu.r[r])); set(need(reals[wide][r].slot, wide ? F64 : F32)); }
  auto real(u32 r, bool wide) -> void { auto& it = reals[wide][r]; if(!it.held) loadReal(r, wide), it.held = true, it.fine = false; get(it.slot); }
  auto knowEasy() -> void { if(!knowsEasy) i32(0), memory(i32_load8_u, at(cpu.fpu.easy)), set(need(easy, I32)), knowsEasy = true; }
  //Takes a number from the stack and leaves whether it is ordinary, as ordinary() and ordinaryResult() do.
  template<typename T> auto ordinary(bool result) -> void {
    using S = Shape<T>; constexpr bool wide = sizeof(T) == 8; auto low = S::One << 1, span = (S::Top << 1) - low;
    auto number = [&](u64 v) { if(wide) i64(v); else i32(v); };
    op(wide ? i64_reinterpret : i32_reinterpret); number(1); op(wide ? i64_shl : i32_shl); if(!result) tee(need(spare[wide].pattern, wide ? I64 : I32));
    number(low + result); op(wide ? i64_sub : i32_sub); number(span - result); op(wide ? i64_lt_u : i32_lt_u);
    if(!result) get(spare[wide].pattern), op(wide ? i64_eqz : i32_eqz), op(i32_or);
  }
  auto ordinary(bool wide, bool result) -> void { if(wide) ordinary<f64>(result); else ordinary<f32>(result); }
  //Has `easy` take a register into account.
  auto check(u32 r, bool wide) -> void {
    auto& it = reals[wide][r]; if(it.held && it.fine) return;
    real(r, wide); ordinary(wide, false); get(easy); op(i32_and); set(easy); it.fine = true;
  }
  auto note() -> void {
    if(!noting.any) return;
    auto& s = spare[noting.wide];
    if(noting.operands > 0) i32(0), get(s.first), memory(f32_store, noting.wide, at(cpu.fpu.lateA));
    if(noting.operands > 1) i32(0), get(s.second), memory(f32_store, noting.wide, at(cpu.fpu.lateB));
    i32(0); get(kind); memory(i32_store8, at(cpu.fpu.late));
  }
  auto noted() -> void { note(); noting = {}; }
  //Whether the quick way can be taken is on the stack. If not, the core does it. `fd` is where the result goes, None for
  //one that isn't a number with a decimal point.
  enum : u32 { None = 32 };
  template<typename F> auto either(u32 helper, u32 argument, u32 fd, bool wide, u32 newKind, Note newNote, F&& quick) -> void {
    need(kind, I32);
    op(i32_eqz); rarely(if_); op(Void); depth++;
    note(); inCore(helper, argument);
    if(fd != None) loadReal(fd, wide), get(reals[wide][fd].slot), ordinary(wide, false), get(easy), op(i32_and), set(easy);
    i32(LateNone); set(kind);
    op(else_); quick(); i32(newKind); set(kind);
    op(end_); depth--;
    noting = newNote;
    if(fd != None) lostReal(fd), reals[wide][fd].held = reals[wide][fd].fine = true;
  }
  //Stores the number in `result`.
  auto keep(u32 fd, bool wide) -> void {
    i32(0); get(spare[wide].result);
    if(wide) memory(f32_store, true, at(cpu.fpu.r[fd])); else op(i32_reinterpret), op(i64_extend_u), memory(i64_store, at(cpu.fpu.r[fd]));
    get(spare[wide].result); set(need(reals[wide][fd].slot, wide ? F64 : F32));
  }
  auto inCore(u32 helper, u32 argument) -> void {
    if(branch != Not) { base(); if(branch == Always) i32(1); else get(taken); memory(i32_store, at(cpu.ipu.taken)); }
    i32(argument); call(helper); overIf();
  }
  auto calculate(u32 i, u32 fs) -> bool;
  static auto calculates(u32 i) -> bool { return i >> 26 == 0x11 && (i >> 21 & 31) >= 16 && (i & 63) != 6; }

  auto function() -> Code;
  auto segment(u32 from, u32 to) -> void;
  auto instruction(u32 i) -> void;
  auto isShort(u32 i) -> bool;
  auto special(u32 i) -> void;
  auto floating(u32 i) -> void;
  auto condition(u32 i) -> s32;
  auto product(bool isSigned, u32 rs, u32 rt) -> void;
  auto within(u32 target, u32 kind) -> void;
  auto jump() -> void;
  std::vector<R::Block*> parts, entries;  //what the function is made of, and where it can be entered
};

// Leaves the condition of a branch on the stack, or returns 0 or 1 if it is known.
auto Writer::condition(u32 i) -> s32 {
  u32 rs = i >> 21 & 31, rt = i >> 16 & 31;
  auto sign = [&](u8 o) { read(rs); i64(0); op(o); return -1; };
  switch(i >> 26) {
  case 0x04: case 0x14: case 0x05: case 0x15: {
    bool equal = !(i >> 26 & 1);
    if(rs == rt) return equal;
    if(!rt || !rs) { read(rs | rt); op(i64_eqz); if(!equal) op(i32_eqz); return -1; }
    read(rs); read(rt); op(equal ? i64_eq : i64_ne); return -1;
  }
  case 0x06: case 0x16: if(!rs) return 1; return sign(i64_le_s);
  case 0x07: case 0x17: if(!rs) return 0; return sign(i64_gt_s);
  case 0x01: if(!rs) return rt & 1; return sign(rt & 1 ? i64_ge_s : i64_lt_s);
  }
  //BC1
  i32(LateExact); set(need(kind, I32)); noting = {true};
  base(); memory(i32_load8_u, at(cpu.fpu.csr.compare)); if(!(i >> 16 & 1)) op(i32_eqz);
  return -1;
}

auto Writer::product(bool isSigned, u32 rs, u32 rt) -> void {
  if(wide < 0) wide = local(I64);
  if(isSigned) { read(rs); read(rt); if(!small[rt]) i64(29), op(i64_shl), i64(29), op(i64_shr_s); }
  else { read32(rs); op(i64_extend_u); read32(rt); op(i64_extend_u); }
  op(i64_mul); set(wide);
  base(); get(wide); op(i64_extend32_s); store(Lo, true);
  base(); get(wide); i64(32); op(i64_shr_s); store(Hi, true);
}

auto Writer::special(u32 i) -> void {
  u32 rs = i >> 21 & 31, rt = i >> 16 & 31, rd = i >> 11 & 31, sa = i >> 6 & 31, f = i & 63;
  bool noLong = window.key & R::NoLong;
  auto two = [&](u8 o, bool isSmall) { base(); read(rs); read(rt); op(o); store(rd, isSmall); };
  auto two32 = [&](u8 o) { base(); read(rs); read(rt); op(o); op(i64_extend32_s); store(rd, true); };
  switch(f) {
  case 0x00: case 0x02: case 0x03:
    if(!rd) return;
    if(fixed[rt]) return constant(rd, f == 0 ? (s32)((u32)value[rt] << sa) : f == 2 ? (s32)((u32)value[rt] >> sa) : (s32)(value[rt] >> sa));
    base();
    if(f == 0) { read(rt); if(sa) i64(sa), op(i64_shl); if(sa || !small[rt]) op(i64_extend32_s); }
    if(f == 2) { if(!sa) readSmall(rt); else read32(rt), i32(sa), op(i32_shr_u), op(i64_extend_u); }
    if(f == 3) { read(rt); if(sa) i64(sa), op(i64_shr_s); if(!small[rt]) op(i64_extend32_s); }
    return store(rd, true);
  case 0x04: case 0x06: if(!rd) return; base(); read32(rt); read32(rs); op(f == 4 ? i32_shl : i32_shr_u); op(i64_extend_s); return store(rd, true);
  case 0x07: if(!rd) return; base(); read(rt); read(rs); i64(31); op(i64_and); op(i64_shr_s); if(!small[rt]) op(i64_extend32_s); return store(rd, true);
  case 0x0f: return;
  case 0x10: case 0x12: if(!rd) return; base(); read(f == 0x10 ? Hi : Lo); return store(rd, small[f == 0x10 ? Hi : Lo]);
  case 0x11: case 0x13: { u32 to = f == 0x11 ? Hi : Lo; base(); read(rs); return store(to, small[rs]); }
  case 0x18: return product(true, rs, rt);
  case 0x19: return product(false, rs, rt);
  case 0x1a: case 0x1b: {
    read(rs); op(0x1a); read(rt); if(f == 0x1a) op(i64_eqz); else op(i32_wrap), op(i32_eqz);
    for(u32 r : {(u32)Lo, (u32)Hi}) if(slot[r] < 0) slot[r] = local(I64);
    unless([&] { for(u32 r : {(u32)Lo, (u32)Hi}) base(), memory(i64_load, offset(r)), set(slot[r]); }, [&] {
      for(u32 r : {(u32)Lo, (u32)Hi}) {
        base();
        if(f == 0x1a) { readSmall(rs); read(rt); op(r == Lo ? i64_div_s : i64_rem_s); }
        else { read32(rs); op(i64_extend_u); read32(rt); op(i64_extend_u); op(r == Lo ? i64_div_u : i64_rem_u); }
        op(i64_extend32_s); store(r, true);
      }
    });
    return;
  }
  case 0x21: case 0x23:
    if(!rd) return;
    if(fixed[rs] && fixed[rt]) return constant(rd, f == 0x21 ? (s32)((u32)value[rs] + (u32)value[rt]) : (s32)((u32)value[rs] - (u32)value[rt]));
    if(!rt || !rs && f == 0x21) { base(); readSmall(rs | rt); return store(rd, true); }
    return two32(f == 0x21 ? i64_add : i64_sub);
  case 0x20: case 0x22: {
    if(wide < 0) wide = local(I64);
    if(rd && slot[rd] < 0) slot[rd] = local(I64);
    readSmall(rs); readSmall(rt); op(f == 0x20 ? i64_add : i64_sub); tee(wide); get(wide); op(i64_extend32_s); op(i64_ne);
    unless([&] {}, [&] { if(rd) base(), get(wide), tee(slot[rd]), memory(i64_store, offset(rd)); });
    if(rd) held[rd] = small[rd] = true, fixed[rd] = false;
    return;
  }
  case 0x24: if(!rd) return; return two(i64_and, small[rs] && small[rt]);
  case 0x25:
    if(!rd) return;
    if(!rs || !rt) { u32 r = rs | rt; if(fixed[r]) return constant(rd, value[r]); base(); read(r); return store(rd, small[r]); }
    return two(i64_or, small[rs] && small[rt]);
  case 0x26: if(!rd) return; return two(i64_xor, small[rs] && small[rt]);
  case 0x27: { if(!rd) return; bool s = small[rs] && small[rt]; base(); read(rs); if(rt) read(rt), op(i64_or); i64(-1); op(i64_xor); return store(rd, s); }
  case 0x2a: case 0x2b: if(!rd) return; base(); read(rs); read(rt); op(f == 0x2a ? i64_lt_s : i64_lt_u); op(i64_extend_u); return store(rd, true);
  }
  if(!noLong) switch(f) {
  case 0x1c: case 0x1d: case 0x1e: case 0x1f: i32(n); call(Long); lost(Lo); lost(Hi); return;
  case 0x14: case 0x16: case 0x17: if(!rd) return; base(); read(rt); read(rs); op(f == 0x14 ? i64_shl : f == 0x16 ? i64_shr_u : i64_shr_s); return store(rd, false);
  case 0x2d: case 0x2f: if(!rd) return; return two(f == 0x2d ? i64_add : i64_sub, false);
  case 0x38: case 0x3a: case 0x3b: case 0x3c: case 0x3e: case 0x3f:
    if(!rd) return;
    if(f & 4) sa += 32;
    base(); read(rt); if(sa) i64(sa), op((f & 3) == 0 ? i64_shl : (f & 3) == 2 ? i64_shr_u : i64_shr_s);
    return store(rd, sa >= 32 && (f & 3) == 3 || sa > 32 && (f & 3) == 2);
  }
  if(f >= 0x30 && f < 0x37 && f != 0x35) {
    //a trap
    static const u8 when[] = {i64_ge_s, i64_ge_u, i64_lt_s, i64_lt_u, i64_eq, 0, i64_ne};
    read(rs); read(rt); op(when[f & 7]);
    rarely(if_); op(Void); depth++; assist(); op(end_); depth--;
    return;
  }
  assist(); lost(rd);
  if(f >= 0x18 && f < 0x20) lost(Lo), lost(Hi);
}

// Writes a calculation out. Returns false for the rarer ones, which the core does in the full form as well.
auto Writer::calculate(u32 i, u32 fs) -> bool {
  u32 format = i >> 21 & 31, ft = i >> 16 & 31, fd = i >> 6 & 31, f = i & 63, argument = n | fd << 10 | fs << 15 | ft << 20;
  bool wide = format == 17;
  auto type = [](bool wide) { return wide ? F64 : F32; };
  auto resultIsOrdinary = [&](bool wide) { tee(need(spare[wide].result, type(wide))); ordinary(wide, true); get(easy); op(i32_and); };
  auto remember = [&](u32 r, bool wide, s32& to) { get(reals[wide][r].slot); set(need(to, type(wide))); };

  if(format == 20 && (f == 0x20 || f == 0x21)) {  //CVT.S.W, CVT.D.W
    wide = f == 0x21; knowEasy(); get(easy);
    either(FloatAny, n, fd, wide, wide ? LateExact : LateInteger, {true, false, !wide}, [&] {
      i32(0); memory(i32_load, at(cpu.fpu.r[fs])); if(!wide) tee(need(spare[0].pattern, I32)), op(f32_reinterpret), set(need(spare[0].first, F32)), get(spare[0].pattern);
      op(wide ? f64_convert_i32 : f32_convert_i32); set(need(spare[wide].result, type(wide))); keep(fd, wide);
    });
    return true;
  }
  if(format != 16 && format != 17) return false;

  if(f <= 4) {  //ADD, SUB, MUL, DIV, SQRT
    static const u8 what[] = {f32_add, f32_sub, f32_mul, f32_div, f32_sqrt};
    bool two = f < 4;
    knowEasy(); check(fs, wide); if(two) check(ft, wide);
    real(fs, wide); if(two) real(ft, wide); op(what[f], wide); resultIsOrdinary(wide);
    either(two ? (wide ? AddD : AddS) + f : FloatAny, two ? argument : n, fd, wide, (wide ? LateD : LateS) + f, {true, wide, 1u + two}, [&] {
      remember(fs, wide, spare[wide].first); if(two) remember(ft, wide, spare[wide].second);
      keep(fd, wide);
    });
    return true;
  }
  if(f == 5 || f == 7) {  //ABS, NEG
    knowEasy(); check(fs, wide); get(easy);
    either(FloatAny, n, fd, wide, LateExact, {true}, [&] { real(fs, wide); op(f == 5 ? f32_abs : f32_neg, wide); set(need(spare[wide].result, type(wide))); keep(fd, wide); });
    return true;
  }
  if(f == 0x0d || f == 0x24) {  //TRUNC.W, CVT.W
    knowEasy(); check(fs, wide);
    //what fits for certain: up to 2^31 - 128 and 2^31 - 1
    real(fs, wide); op(f32_abs, wide); if(wide) i64(std::bit_cast<u64>(0x1p31 - 1)), op(f64_reinterpret); else i32(0x4eff'ffff), op(f32_reinterpret);
    op(f32_le, wide); get(easy); op(i32_and);
    either(FloatAny, n, None, false, (f == 0x0d ? LateTruncS : LateNearS) + wide, {true, wide, 1}, [&] {
      remember(fs, wide, spare[wide].first);
      i32(0); real(fs, wide); if(f == 0x24) op(f32_nearest, wide); op(wide ? i32_trunc_f64 : i32_trunc_f32); op(i64_extend_u); memory(i64_store, at(cpu.fpu.r[fd]));
    });
    lostReal(fd);
    return true;
  }
  if(f == (wide ? 0x20 : 0x21)) {  //CVT.S.D, CVT.D.S
    knowEasy(); check(fs, wide);
    if(wide) real(fs, true), op(f32_demote), resultIsOrdinary(false); else get(easy);
    either(FloatAny, n, fd, !wide, wide ? LateDemote : LateExact, {true, true, wide}, [&] {
      if(wide) remember(fs, true, spare[1].first); else real(fs, false), op(f64_promote), set(need(spare[1].result, F64));
      keep(fd, !wide);
    });
    return true;
  }
  if(f >= 0x30) {  //comparisons, which any number will do for
    if(knowsEasy && reals[wide][fs].held && reals[wide][fs].fine && reals[wide][ft].held && reals[wide][ft].fine) get(easy);
    else real(fs, wide), real(fs, wide), op(f32_eq, wide), real(ft, wide), real(ft, wide), op(f32_eq, wide), op(i32_and);
    either(wide ? CompareD : CompareS, argument, None, false, LateExact, {true}, [&] {
      i32(0);
      if(f & 6) real(fs, wide), real(ft, wide), op((f & 6) == 6 ? f32_le : f & 2 ? f32_eq : f32_lt, wide); else i32(0);
      memory(i32_store8, at(cpu.fpu.csr.compare));
    });
    return true;
  }
  return false;
}

auto Writer::floating(u32 i) -> void {
  u32 format = i >> 21 & 31, rt = i >> 16 & 31, fs = i >> 11 & 31, fd = i >> 6 & 31, f = i & 63;
  if(!(window.key & R::Float)) return assist();
  switch(format) {
  case 0: if(!rt) return; base(); base(); memory(i64_load32_s, cell(fs, false)); return store(rt, true);
  case 1: if(!rt) return; base(); base(); memory(i64_load, cell(fs, true)); return store(rt, false);
  case 4: lostCell(fs); base(); read(rt); return memory(i64_store32, cell(fs, false));
  case 5: lostCell(fs); base(); read(rt); return memory(i64_store, cell(fs, true));
  }
  if(format < 16) { assist(); noting = {}; return lost(rt); }  //what changes `easy` ends the window
  if(f == 6 && format < 18) { lostReal(fd); base(); base(); memory(i64_load, cell(fs, true)); return memory(i64_store, at(cpu.fpu.r[fd])); }
  if(!(window.key & R::Float64)) fs &= ~1;
  if(full && calculate(i, fs)) return;
  u32 which = FloatAny;
  if(format < 18 && f < 4) which = (format == 16 ? AddS : AddD) + f;
  if(format < 18 && f >= 0x30) which = format == 16 ? CompareS : CompareD;
  inCore(which, which == FloatAny ? n : n | fd << 10 | fs << 15 | rt << 20);
  noting = {}; lostReal(fd);
}

//What Recompiler::shortly() can do.
auto Writer::isShort(u32 i) -> bool {
  if(!(window.key & R::Kernel) || window.key & R::Reversed) return false;
  switch(i >> 26) {
  case 0x10: return !(i >> 21 & 31);
  case 0x1a: case 0x1b: case 0x2c: case 0x2d: case 0x22: case 0x26: case 0x2a: case 0x2e: case 0x2f: return true;
  }
  return false;
}

auto Writer::instruction(u32 i) -> void {
  u32 rs = i >> 21 & 31, rt = i >> 16 & 31; s16 imm = i;
  bool noLong = window.key & R::NoLong, isFloat = window.key & R::Float;
  switch(i >> 26) {
  case 0x00: return special(i);
  case 0x08: {
    if(wide < 0) wide = local(I64);
    if(rt && slot[rt] < 0) slot[rt] = local(I64);
    readSmall(rs); i64(imm); op(i64_add); tee(wide); get(wide); op(i64_extend32_s); op(i64_ne);
    unless([&] {}, [&] { if(rt) base(), get(wide), tee(slot[rt]), memory(i64_store, offset(rt)); });
    if(rt) held[rt] = small[rt] = true, fixed[rt] = false;
    return;
  }
  case 0x09:
    if(!rt) return;
    if(fixed[rs]) return constant(rt, (s32)((s32)value[rs] + imm));
    if(!imm) { base(); readSmall(rs); return store(rt, true); }
    base(); read(rs); i64(imm); op(i64_add); op(i64_extend32_s); return store(rt, true);
  case 0x0a: case 0x0b: if(!rt) return; base(); read(rs); i64(imm); op(i >> 26 == 0x0a ? i64_lt_s : i64_lt_u); op(i64_extend_u); return store(rt, true);
  case 0x0c: if(!rt) return; if(fixed[rs]) return constant(rt, value[rs] & (u16)imm); base(); read(rs); i64((u16)imm); op(i64_and); return store(rt, true);
  case 0x0d: { if(!rt) return; if(fixed[rs]) return constant(rt, value[rs] | (u16)imm); bool s = small[rs]; base(); read(rs); if(imm) i64((u16)imm), op(i64_or); return store(rt, s); }
  case 0x0e: { if(!rt) return; if(fixed[rs]) return constant(rt, value[rs] ^ (u16)imm); bool s = small[rs]; base(); read(rs); i64((u16)imm); op(i64_xor); return store(rt, s); }
  case 0x0f: return constant(rt, (s32)(i << 16));
  case 0x11: return floating(i);
  case 0x19: if(noLong) break; if(!rt) return; base(); read(rs); if(imm) i64(imm), op(i64_add); return store(rt, false);
  case 0x20: return load(rt, rs, imm, 1, i64_load8_s);
  case 0x21: return load(rt, rs, imm, 2, i64_load16_s);
  case 0x23: return load(rt, rs, imm, 4, i64_load32_s);
  case 0x24: return load(rt, rs, imm, 1, i64_load8_u);
  case 0x25: return load(rt, rs, imm, 2, i64_load16_u);
  case 0x27: return load(rt, rs, imm, 4, i64_load32_u);
  case 0x28: return save(rt, rs, imm, 1, i64_store8);
  case 0x29: return save(rt, rs, imm, 2, i64_store16);
  case 0x2b: return save(rt, rs, imm, 4, i64_store32);
  case 0x31: if(!isFloat) break; return loadFloat(rt, rs, imm, false);
  case 0x35: if(!isFloat) break; return loadFloat(rt, rs, imm, true);
  case 0x37: if(noLong) break; return load(rt, rs, imm, 8, i64_load);
  case 0x39: if(!isFloat) break; return saveFloat(rt, rs, imm, false);
  case 0x3d: if(!isFloat) break; return saveFloat(rt, rs, imm, true);
  case 0x3f: if(noLong) break; return save(rt, rs, imm, 8, i64_store);
  }
  if(isShort(i)) {
    if(i >> 26 == 0x10) i64(0); else read(rs), i64(imm), op(i64_add);
    i32(n); call(Shortly); op(i32_eqz);
    rarely(if_); op(Void); depth++; assist(); op(end_); depth--;
  } else assist();
  switch(i >> 26) {
  case 0x10: case 0x12: case 0x13: lost(rt); lost(i >> 11 & 31); lost(i >> 20 & 31); return;  //ares' own instructions use other fields
  case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x22: case 0x26: case 0x30: case 0x34: case 0x37: case 0x38: case 0x3c: lost(rt);
  }
}

// On to a place of this window. If that is a part of this function, it goes on right away as long as there is time.
auto Writer::within(u32 target, u32 kind) -> void {
  u32 number = 0; for(auto entry : entries) { if(entry->index == target) break; number++; }
  if(number == entries.size()) { i32((u32)window.vaddr + target * 4); return away(kind); }
  if(entries[number]->idle) return exit(kind);  //a loop that only waits
  auto& o = window.ops[n]; s32 after = o.before + o.cost;
  base(); memory(i32_load, at(cpu.ipu.budget)); tee(need(line, I32)); i32(after); op(i32_gt_s);
  mostly(if_); op(Void); depth++;
  base(); get(line); i32(after - (s32)window.ops[target].before); op(i32_sub); memory(i32_store, at(cpu.ipu.budget));
  i32(number); set(Entry); top();
  op(end_); depth--;
  exit(kind);
}

// The branch before is taken.
auto Writer::jump() -> void {
  auto& o = window.ops[n];
  if(!(o.flags & Op::Dynamic)) return within(o.target >> 2, Taken);
  base(); memory(i64_load, at(cpu.ipu.target)); tee(need(wide, I64)); op(i64_extend32_s); get(wide); op(i64_ne); exitIf(Taken);
  get(wide); op(i32_wrap); away(Taken);
}

// Straight on to another function, if there is time and it is known where that is. Where functions can't jump to each
// other, they call each other instead. They all come back at once when that has gone deep enough.
auto Writer::onward() -> void {
  using Jump = R::Jump; bool jumps = cpu.recompiler.direct; u32 place = local(I32);
  auto field = [&](u32 offset) { get(place); memory(i32_load, fixedAt(cpu.recompiler.jumps[0]) + offset); };
  base(); memory(i32_load, at(cpu.ipu.budget)); get(spent); op(i32_sub); tee(spent); i32(0); op(i32_gt_s);
  if(!jumps) get(Depth), i32(cpu.recompiler.deep), op(i32_lt_u), op(i32_and);
  mostly(if_); op(Void);
  get(where); i32(0x3ffc); op(i32_and); i32(3); op(i32_shl); set(place);
  field(offsetof(Jump, address)); get(where); op(i32_eq); field(offsetof(Jump, key)); i32(window.key); op(i32_eq); op(i32_and);
  mostly(if_); op(Void);
  i32(0); field(offsetof(Jump, window)); memory(i32_store, fixedAt(cpu.recompiler.active));
  i32(0); field(offsetof(Jump, section)); memory(i32_store, fixedAt(cpu.recompiler.activeSection));
  base(); get(spent); field(offsetof(Jump, before)); op(i32_add); memory(i32_store, at(cpu.ipu.budget));
  if(jumps) i32(0); else get(Depth), i32(1), op(i32_add);
  field(offsetof(Jump, entry)); field(offsetof(Jump, function));
  op(jumps ? return_call_indirect : call_indirect); leb(b, 0); leb(b, 0); if(!jumps) op(return_);
  op(end_); op(end_);
  get(how);
}

// The instructions from one block to the next, or to the end of the window. What the locals hold on entry still counts.
auto Writer::segment(u32 from, u32 to) -> void {
  auto& ops = window.ops; u32 end = ops.size();
  branch = Not;
  for(n = from; n < to;) {
    auto& o = ops[n]; u32 i = o.instruction;
    if(o.flags & Op::Guard) guard();
    count++;
    auto info = cpu.decoderEXECUTEInfo(i);
    if(!info.branch() || i >> 26 == 0x11 && !(window.key & R::Float)) {
      instruction(i);
      if(++n < to) continue;
      n--; noted(); reaches = has(to);
      if(!reaches) exit(to == end ? Next : Go);
      return;
    }
    if(n + 1 == end) { assist(); noting = {}; return exit(Clock); }  //its delay slot is on the next page
    u32 rs = i >> 21 & 31; bool always = info.unconditionalJump(), skips = info.likelyBranch();
    u64 back = window.vaddr + n * 4 + 8;
    if(always) {
      if(i >> 26 == 0) { base(); read(rs); memory(i64_store, at(cpu.ipu.target)); }
      if(i >> 26 == 3) constant(31, back);
      if(i >> 26 == 0 && i & 1) constant(i >> 11 & 31, back);
    } else {
      bool links = i >> 26 == 1 && i >> 20 & 1;
      if(taken < 0) taken = local(I32);
      bool first = skips || !(i >> 16 & 1);
      if(links && first) constant(31, back);  //before it looks at the register
      s32 known = condition(i);
      if(links && !first) { if(known < 0) set(taken); constant(31, back); if(known < 0) get(taken); }
      if(known >= 0) i32(known);
      if(skips) {
        if(noting.any) set(taken), noted(), get(taken);
        op(i32_eqz); op(if_); op(Void); depth++; within(n + 2, Skip); op(end_); depth--; always = true;
      }
      else if(known == 1) { op(0x1a); always = true; }
      else set(taken);
    }
    n++; count++;
    branch = always ? Always : Maybe;
    if(ops[n].flags & Op::Guard) guard();
    instruction(ops[n].instruction); noted();
    branch = Not;
    if(always) return jump();
    get(taken); op(if_); op(Void); depth++; jump(); op(end_); depth--;
    if(n + 1 == end) return exit(Next);
    if(!has(n + 1)) return exit(Go);
    base(); memory(i32_load, at(cpu.ipu.budget)); i32(ops[n].before + ops[n].cost); op(i32_le_s); exitIf(Next);
    reaches = true;
    return;
  }
}

auto Writer::function() -> Code {
  for(auto part : parts) if(part->entered) entries.push_back(part);
  if(entries.empty()) entries.push_back(parts[0]);
  u32 count = entries.size(), number = 0;
  op(block_); op(Void); op(block_); op(Void); op(loop_); op(Void); depth = 1;
  if(count > 1) {
    for(u32 k = 0; k < count; k++) op(block_), op(Void);
    get(Entry); op(br_table); leb(b, count - 1); for(u32 k = 0; k < count; k++) leb(b, k);
    depth += count;
  }
  for(auto part : parts) {
    if(number < count && entries[number] == part) {
      if(count > 1) op(end_), depth--;
      number++; forget();
    } else if(!reaches) continue;  //nothing leads here any more
    reaches = false;
    u32 next = part - &window.blocks[0] + 1, end = next < window.blocks.size() ? window.blocks[next].index : window.ops.size();
    if(!full && window.key & R::Float) {
      u32 calculations = 0; for(u32 k = part->index; k < end; k++) calculations += calculates(window.ops[k].instruction);
      if(calculations) { u32 warmth = fixedAt(R::warmth(window)); i32(0); i32(0); memory(i32_load, warmth); i32(calculations); op(i32_add); memory(i32_store, warmth); light = true; }
    }
    segment(part->index, end);
  }
  op(end_); op(end_); i32(0); op(return_); op(end_);
  if(leads) onward(); else i32(0);
  op(end_);
  return assemble(locals, b, hints);
}

}

EM_JS(void, translate_install, (const u8* p, u32 n, u32* slots, u32 count, const u32* helpers, u32 helperCount), {
  const own = (translate_install.own ??= {})[helpers] ??= Object.fromEntries([['m', wasmMemory], ['t', wasmTable], ...Array.from({length: helperCount}, (_, i) => [i, wasmTable.get(HEAPU32[(helpers >> 2) + i])])]);
  const made = new WebAssembly.Instance(new WebAssembly.Module(HEAPU8.subarray(p, p + n)), {e: own}).exports;
  for(let i = 0; i < count; i++) wasmTable.set(HEAPU32[(slots >> 2) + i] ||= wasmTable.grow(1), made[i]);
});
EM_JS(void, translate_drop, (const u32* slots, u32 count), { for(let i = 0; i < count; i++) wasmTable.set(HEAPU32[(slots >> 2) + i], null); });

namespace {
//what generated code calls: how an instruction went that needed help, 0 to carry on
auto jitAssist(u32 n) -> u32 { return cpu.recompiler.assist(n, 0); }
auto jitAssistDelay(u32 n, u32 taken) -> u32 { return cpu.recompiler.assist(n, taken); }
auto jitBring(u64 vaddr, u32 low) -> u32 { return cpu.recompiler.bring(vaddr, low); }
auto jitShortly(u64 vaddr, u32 n) -> u32 { return cpu.recompiler.shortly(n, vaddr); }
auto jitFillLine(u32 n) -> void {
  cpu.clock = cpu.jitClockTarget - cpu.ipu.budget;
  cpu.recompiler.fillLine(n); cpu.ipu.budget = cpu.jitClockTarget - cpu.clock;
}
//multiplications and divisions of 64-bit numbers
auto jitLong(u32 n) -> void {
  u32 i = cpu.recompiler.active->ops[n].instruction; auto& r = cpu.ipu.r; auto& lo = cpu.ipu.lo; auto& hi = cpu.ipu.hi;
  u64 a = r[i >> 21 & 31].u64, b = r[i >> 16 & 31].u64;
  switch(i & 3) {
  case 0: { u128 p = (s128)(s64)a * (s64)b; lo.u64 = p; hi.u64 = p >> 64; return; }
  case 1: { u128 p = (u128)a * b; lo.u64 = p; hi.u64 = p >> 64; return; }
  case 2:
    if(!b) { lo.u64 = (s64)a < 0 ? +1 : -1; hi.u64 = a; return; }
    if((s64)b == -1) { lo.u64 = -a; hi.u64 = 0; return; }
    lo.u64 = (s64)a / (s64)b; hi.u64 = (s64)a % (s64)b; return;
  case 3:
    if(!b) { lo.u64 = -1; hi.u64 = a; return; }
    lo.u64 = a / b; hi.u64 = a % b; return;
  }
}
auto jitSlowFloat(u32 n) -> u32 { return cpu.recompiler.assist(n, cpu.ipu.taken); }
auto jitFloatAny(u32 n) -> u32 { if(cpu.recompiler.quickFloat(cpu.recompiler.active->ops[n].instruction)) return 0; return jitSlowFloat(n); }
template<u32 O, typename T> auto jitArithmetic(u32 v) -> u32 {
  bool done = QuickFloat::arithmetic<O, T>(v >> 10 & 31, v >> 15 & 31, v >> 20 & 31);
  if(likely(done)) return 0;
  return jitSlowFloat(v & 1023);
}
template<typename T> auto jitCompare(u32 v) -> u32 {
  if(likely(QuickFloat::compare<T>(v >> 15 & 31, v >> 20 & 31, cpu.recompiler.active->ops[v & 1023].instruction))) return 0;
  return jitSlowFloat(v & 1023);
}
auto makeModule(const std::vector<Code>& functions) -> Bytes {
  static const Bytes types = {4, 0x60, 2, I32, I32, 1, I32, 0x60, 1, I32, 1, I32, 0x60, 1, I32, 0, 0x60, 2, I64, I32, 1, I32};
  Bytes imports; for(u32 k = 0; k < Imports; k++) imports.push_back(k == AssistDelay ? 0 : k == Bring || k == Shortly ? 3 : k == FillLine || k == Long ? 2 : 1);
  return module(types, imports, functions);
}
}

static auto translateHelpers() -> const u32* {
  static const u32 helpers[Imports] = {
    number(jitAssist), number(jitAssistDelay), number(jitFillLine), number(jitLong), number(jitFloatAny),
    number(jitArithmetic<Add, f32>), number(jitArithmetic<Sub, f32>), number(jitArithmetic<Mul, f32>), number(jitArithmetic<Div, f32>),
    number(jitArithmetic<Add, f64>), number(jitArithmetic<Sub, f64>), number(jitArithmetic<Mul, f64>), number(jitArithmetic<Div, f64>),
    number(jitCompare<f32>), number(jitCompare<f64>), number(jitBring), number(jitShortly),
  };
  return helpers;
}
auto translateHelper(u32 n) -> u32 { return n < Imports ? translateHelpers()[n] : 0; }

//How much a window has calculated in the short form. The functions count that themselves. Where they do has to be the same
//in the next session, so windows may share a number.
static u32 warmths[4096];
auto CPU::Recompiler::warmth(const Window& window) -> u32& {
  u32 place = window.vaddr >> 2; return warmths[(place ^ place >> 12 ^ window.key * 77) & 4095];
}

auto CPU::Recompiler::translateWanted() -> void {
  waited = 0;
  if(!wanted.empty()) translate(std::exchange(wanted, {}), !hot);
}

//Writes windows that turned out to be busy in the full form, the busiest first and a few at a time.
auto CPU::Recompiler::translateBusy() -> void {
  std::vector<Window*> busy;
  for(auto window : lights) if(warmth(*window) >= hot && window->rounds < 4) busy.push_back(window);
  if(busy.empty()) return;
  std::ranges::sort(busy, [](auto a, auto b) { return warmth(*a) > warmth(*b); });
  u32 count = 0, size = 0;
  for(auto window : busy) { size += window->ops.size(); if(count && size > 1024) break; count++; }
  busy.resize(count); translate(busy, true);
}

//Has the browser compile a function for each window. In the short form, that is what is wanted and not there yet. The full
//form takes in all that is there, since parts that lead to each other are better off in one function.
auto CPU::Recompiler::translate(const std::vector<Window*>& list, bool full) -> void {
  std::vector<Code> made; std::vector<Window*> owners; std::vector<u32> old;
  for(auto window : list) {
    window->queued = false;
    //not while the browser still compiles one of them
    bool whole = full && std::ranges::all_of(window->functions, [](auto& f) { return f.slot; });
    if(whole) {
      window->rounds++;
      for(auto& function : window->functions) {
        for(u32 part : function.parts) window->blocks[part].runs = 1;
        for(u32 entry : function.entries) window->blocks[entry].entered = true, window->blocks[entry].function = 0;
        codeBytes -= function.body.size(); old.push_back(function.slot);
      }
      for(auto& block : window->blocks) if(auto& jump = jumps[(window->vaddr >> 2) + block.index & 0xfff]; jump.window == window) jump.clear();
      window->functions.clear();
    }
    Writer writer(*window, full);
    for(auto& block : window->blocks) if(!block.function && block.runs) writer.parts.push_back(&block);
    if(writer.parts.empty()) continue;
    made.push_back(writer.function()); owners.push_back(window);
    auto& function = window->functions.emplace_back();
    for(auto entry : writer.entries) function.entries.push_back(entry - &window->blocks[0]);
    for(auto part : writer.parts) part->runs = 0, part->entered = false, function.parts.push_back(part - &window->blocks[0]);
    if(whole && window->light) window->light = false, std::erase(lights, window);
    if(writer.light) { warmth(*window) = 0; if(!window->light) window->light = true, lights.push_back(window); }
    translated[0] += writer.parts.size(); translated[1] += made.back().body.size(); translated[3] += writer.count;
    codeBytes += made.back().body.size();
  }
  if(!made.empty()) {
    auto module = makeModule(made);
    std::vector<u32> slots(made.size());
    for(auto& slot : slots) if(!spare.empty()) slot = spare.back(), spare.pop_back();
    translate_install(module.data(), module.size(), slots.data(), slots.size(), translateHelpers(), Imports);
    translated[2]++; unsaved = true;
    for(u32 k = 0; k < owners.size(); k++) {
      auto& window = *owners[k]; auto& function = window.functions.back();
      function.body = std::move(made[k].body); function.hints = std::move(made[k].hints); function.slot = slots[k];
      for(u32 e = 0; e < function.entries.size(); e++) { auto& block = window.blocks[function.entries[e]]; block.function = slots[k]; block.entry = e; }
    }
  }
  if(!old.empty()) translate_drop(old.data(), old.size()), spare.insert(spare.end(), old.begin(), old.end());
}

// ---- keeping within limits ----

auto CPU::Recompiler::release(Window& window) -> void {
  std::vector<u32> slots;
  for(auto& function : window.functions) { codeBytes -= function.body.size(); if(function.slot) slots.push_back(function.slot); }
  if(!slots.empty()) translate_drop(slots.data(), slots.size());
  spare.insert(spare.end(), slots.begin(), slots.end());
  if(window.light) std::erase(lights, &window);
  opCount -= window.ops.size();
}

//Another game: nothing of what is known helps.
auto CPU::Recompiler::forget() -> void {
  reset(); arriving.clear();
  for(auto& [_, list] : windows) for(auto& window : list) release(*window);
  windows.clear(); unsaved = false;
}

//Has every block looked up again before it runs, which shows what is still in use.
auto CPU::Recompiler::detach() -> void {
  for(u32 index = 0; index < SectionCount; index++) if(sections[index] && !sectionDirty[index]) unlink(index);
}

auto CPU::Recompiler::endField() -> void {
  translateWanted();
  if(fields % 4 == 0) translateBusy();
  if(++fields < 600) return;
  fields = 0;
  if(codeBytes < codeLimit / 2 && opCount < opLimit / 2) return;
  if(codeBytes > codeLimit || opCount > opLimit) trim();
  period++; detach();
}

auto CPU::Recompiler::trim() -> void {
  std::vector<Window*> all;
  for(auto& [_, list] : windows) for(auto& window : list) if(window->used != period) all.push_back(window.get());
  std::ranges::sort(all, [](auto a, auto b) { return a->used < b->used; });
  std::unordered_set<Window*> gone;
  for(auto window : all) {
    if(codeBytes < codeLimit / 4 * 3 && opCount < opLimit / 4 * 3) break;
    release(*window); gone.insert(window);
  }
  if(gone.empty()) return;
  reset();  //lists of blocks may lead through them
  std::erase_if(arriving, [&](auto& a) { return gone.contains(a.first); });
  for(auto& [_, list] : windows) {
    std::erase_if(list, [&](auto& window) { return gone.contains(window.get()); });
    for(auto& window : list) for(auto& op : window->ops) if(op.link && gone.contains(op.link->window)) op.link = nullptr;
  }
  std::erase_if(windows, [](auto& entry) { return entry.second.empty(); });
}

// ---- from one session to the next ----
// What was translated is kept with the instructions it was made from. It fits this very build of the core only, since
// addresses are written into it.

//Functions hold addresses of the core as they are.
static auto fixedPlace() -> u32 { return (u32)(uintptr_t)&cpu ^ (u32)(uintptr_t)&cpu.recompiler.jumps; }
static constexpr u32 KeptCode = 0x34304350;  //"PC04", or "PC05" if functions may jump to each other; the number of windows and a checksum follow
static auto sumOf(const u8* data, u32 size) -> u32 {
  u32 h = 2166136261; for(u32 n = 0; n + 4 <= size; n += 4) { u32 v; std::memcpy(&v, data + n, 4); h = (h ^ v) * 16777619; h ^= h >> 15; } return h;
}

auto CPU::Recompiler::save(u32 limit) -> std::vector<u8> {
  std::vector<Window*> all;
  for(auto& [_, list] : windows) for(auto& window : list) {
    if(!window->functions.empty() && window->key & Mapped && window->age < 8) all.push_back(window.get());
  }
  std::ranges::sort(all, [](auto a, auto b) { return a->age != b->age ? a->age < b->age : a->used > b->used; });
  std::vector<u8> out(12); u32 count = 0;
  auto put = [&](u32 v) { u8 b[4]; std::memcpy(b, &v, 4); out.insert(out.end(), b, b + 4); };
  for(auto window : all) {
    u32 size = 32 + window->ops.size() * 4; for(auto& f : window->functions) size += 22 + (f.entries.size() + f.parts.size()) * 4 + f.body.size() + f.hints.size();
    if(out.size() + size > limit) break;
    put(window->vaddr); put(window->vaddr >> 32); put(window->address); put(window->key); put(window->age); put(window->ops.size()); put(window->functions.size()); put(window->light);
    for(auto& op : window->ops) put(op.instruction);
    for(auto& f : window->functions) {
      put(f.entries.size()); put(f.parts.size()); put(f.body.size()); put(f.hints.size());
      for(auto blocks : {&f.entries, &f.parts}) for(u32 block : *blocks) put(block);
      for(auto part : {&f.body, &f.hints}) out.insert(out.end(), part->begin(), part->end()), out.resize(out.size() + 3 & ~3);
    }
    count++;
  }
  u32 sum = sumOf(&out[0] + 12, out.size() - 12) ^ fixedPlace();
  u32 kind = KeptCode + direct; std::memcpy(&out[0], &kind, 4); std::memcpy(&out[4], &count, 4); std::memcpy(&out[8], &sum, 4);
  unsaved = false;
  return out;
}

//Takes in what save() made and returns it as one module. ready() then says where the browser put each function.
auto CPU::Recompiler::load(const u8* data, u32 size) -> std::vector<u8> {
  const u8* end = data + size; bool whole = true;
  auto get = [&]() -> u32 { u32 v = 0; if(end - data < 4) whole = false; else std::memcpy(&v, data, 4), data += 4; return v; };
  std::vector<Code> kept; arriving.clear();
  if(get() != KeptCode + direct) return {};
  u32 count = get(), sum = get();
  if(!whole || sum != (sumOf(data, end - data) ^ fixedPlace())) return {};
  for(; count && whole; count--) {
    u64 vaddr = get(); vaddr |= (u64)get() << 32; u32 address = get(), key = get(), age = get(), length = get(), functions = get(), light = get();
    if(!whole || !length || length > SectionWords || address >= rdram.ram.size || functions > SectionWords || end - data < length * 4) break;
    std::vector<u32> words(length + 1); std::memcpy(words.data(), data, length * 4); data += length * 4;
    auto window = plan(vaddr, address, key, words.data());
    bool fits = window->ops.size() == length;
    for(u32 f = 0; f < functions && whole; f++) {
      u32 entries = get(), parts = get(), bytes = get(), hints = get();
      if(!whole || entries > SectionWords || parts > SectionWords || (u64)(entries + parts) * 4 + bytes + hints > end - data) { whole = false; break; }
      Function function;
      for(u32 k = 0; k < entries + parts; k++) { u32 block = get(); (k < entries ? function.entries : function.parts).push_back(block); if(block >= window->blocks.size()) fits = false; }
      function.body.assign(data, data + bytes); data += min<u32>(bytes + 3 & ~3, end - data);
      if(end - data < hints) { whole = false; break; }
      function.hints.assign(data, data + hints); data += min<u32>(hints + 3 & ~3, end - data);
      window->functions.push_back(std::move(function));
    }
    if(!whole || !fits) continue;
    window->age = age + 1;
    if(light) window->light = true, lights.push_back(window.get());
    for(auto& f : window->functions) { arriving.push_back({window.get(), (u32)(&f - &window->functions[0])}); kept.push_back({f.body, f.hints}); codeBytes += f.body.size(); }
    opCount += length;
    windows[name(vaddr, address, key)].push_back(std::move(window));
  }
  return kept.empty() ? Bytes{} : makeModule(kept);
}

//Functions that the browser would not take are not kept any longer.
auto CPU::Recompiler::arrived() -> void {
  for(auto& [window, _] : arriving) {
    std::erase_if(window->functions, [&](auto& f) { if(f.slot) return false; codeBytes -= f.body.size(); return true; });
  }
  arriving.clear();
}

auto CPU::Recompiler::ready(u32 number, u32 slot) -> bool {
  if(number >= arriving.size()) return false;
  auto [window, index] = arriving[number]; auto& function = window->functions[index];
  function.slot = slot;
  for(u32 e = 0; e < function.entries.size(); e++) {
    auto& block = window->blocks[function.entries[e]];
    if(!block.function) block.function = slot, block.entry = e;
  }
  return true;
}

// For tests: runs a piece of code from a random state, interpreted or translated, and returns a number made from all
// that is there afterwards. Both must agree. The code starts at 0x80200000; pointers lead to data near 0x80300000. Half
// of the pieces run block by block, all of it translated. The others run on by themselves, and what comes up a second time
// is translated then.
extern "C" __attribute__((used, visibility("default"))) u32 web_trial(const u32* code, u32 count, u32 seed, bool translate) {
  auto& recompiler = cpu.recompiler;
  auto random = [&]() -> u32 { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
  auto number = [&]() -> u64 {
    switch(random() % 8) {
    case 0: return (s32)(random() % 16) - 8;
    case 1: case 2: return (s32)random();
    case 3: return (u64)random() << 32 | random();
    //mostly the same 8 KB, but also other addresses that share their lines of the data cache
    default: return (s32)(0x8030'0000 + (random() & 0x1ff8) + (random() % 4 ? 0 : (random() & 3) << 13) + (random() % 8 ? 0 : random() & 7));
    }
  };
  u32 style = 0;  //of the numbers with a decimal point: 1 for ordinary 32-bit ones, 2 for ordinary 64-bit ones, else all kinds
  auto real = [&]() -> u64 {
    f64 plain = (f64)(s32)(random() >> random() % 32) / (1 << random() % 8);
    if(style == 1 && random() % 16) return std::bit_cast<u32>((f32)plain);
    if(style == 2 && random() % 16) return std::bit_cast<u64>(random() % 4 ? plain / 3 : plain);
    static const u32 special[] = {0, 0x8000'0000, 0x3f80'0000, 0x7f80'0000, 0xff80'0000, 0x7fc0'0000, 0x7fa0'0000, 0x0000'0001, 0x0080'0000, 0x7f7f'ffff, 0x4f00'0000, 0xcf00'0000, 0x5a00'0000};
    switch(random() % 6) {
    case 0: return special[random() % 13];
    case 1: return (u64)special[random() % 13] << 32 | (random() & 1 ? random() : 0);
    case 2: return std::bit_cast<u64>(plain);
    case 3: return (u64)random() << 32 | random();
    default: return std::bit_cast<u32>((f32)plain);
    }
  };
  cpu.power(false); recompiler.forget(); queue.reset();
  cpu.scc.status.enable.coprocessor1 = random() % 16 != 0; cpu.scc.status.floatingPointMode = random() & 1;
  cpu.scc.status.exceptionLevel = 0; cpu.scc.status.errorLevel = 0; cpu.scc.status.vectorLocation = 0; cpu.scc.status.interruptMask = 0;
  cpu.scc.status.kernelExtendedAddressing = random() & 1; cpu.context.setMode();
  for(u32 n = 1; n < 32; n++) cpu.ipu.r[n].u64 = number();
  cpu.ipu.lo.u64 = number(); cpu.ipu.hi.u64 = number();
  style = random() % 4; for(auto& r : cpu.fpu.r) r.u64 = real();
  cpu.fpu.csr.roundMode = random() % 8 ? 0 : random() & 3; cpu.fpu.csr.flushSubnormals = random() & 1;
  cpu.fpu.csr.enable.data = random() % 4 ? 0 : random() & 0x3d; cpu.fpu.csr.compare = random() & 1;
  cpu.fpu.csr.flag.data = random() & 0x3d; if(random() % 4) cpu.fpu.csr.flag.setInexact(true);
  cpu.fpu.csr.cause.setInexact(random() & 1);
  auto memory = (u32*)rdram.ram.data;
  for(u32 n = 0; n < 0x8400; n += 4) memory[0x30'0000 + n - 0x200 >> 2] = random();
  for(u32 n = 0; n < 1024; n++) memory[0x20'0000 + n * 4 >> 2] = n < count ? code[n] : 0;
  for(u32 n : range(64)) memory[n * 4 >> 2] = memory[0x180 + n * 4 >> 2] = 0;
  for(u32 n = 0; n < 48; n++) { u32 a = 0x8030'0000 + (random() & 0x1ff0); cpu.dcache.read<Word>((s32)a, a & 0x1fff'ffff); if(random() & 1) cpu.dcache.write<Word>((s32)a, a & 0x1fff'ffff, random()); }
  //sometimes a part of the code itself is there, and changes once that line goes back to memory
  if(random() % 4 == 0) { u32 a = 0x8020'0000 + (random() % count * 4 & ~15); cpu.dcache.read<Word>((s32)a, a & 0x1fff'ffff); cpu.dcache.write<Word>((s32)a, a & 0x1fff'ffff, 0x2408'0000 | random() & 0xffff); }
  cpu.pipeline.setPc((s32)0x8020'0000);
  cpu.clock = 0; cpu.countClock = 0; cpu.jitClockTarget = 200 + random() % 3000;
  bool alone = random() & 1; u32 hot = random() & 1; std::swap(recompiler.hot, hot);
  recompiler.threshold = alone && translate; recompiler.batch = 1; recompiler.onward = alone;
  for(u32 n = 0; n < 5000 && cpu.clock < cpu.jitClockTarget; n++) {
    u32 pc = cpu.ipu.pc; if(pc < 0x8020'0000 || pc >= 0x8020'0000 + count * 4) break;
    auto block = recompiler.block(cpu.ipu.pc, pc & 0x1fff'ffff);
    if(!block) break;
    if(alone);
    else if(translate && !block->function) {
      for(auto& part : block->window->blocks) part.runs = 1, part.entered = random() & 1;
      block->entered = true; if(!block->window->plain) { recompiler.wanted.push_back(block->window); recompiler.translateWanted(); }
    } else for(u32 n = 0; n < block->window->blocks.size() && !block->function; n++) random();
    recompiler.run(block);
  }
  recompiler.onward = true; recompiler.hot = hot;
  u64 h = 14695981039346656037ull;
  auto mix = [&](u64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
  for(auto& r : cpu.ipu.r) mix(r.u64); mix(cpu.ipu.lo.u64); mix(cpu.ipu.hi.u64); mix(cpu.ipu.pc); mix(cpu.pipeline.nextpc); mix(cpu.pipeline.state);
  for(auto& r : cpu.fpu.r) mix(r.u64);
  mix(cpu.fpu.csr.cause.data); mix(cpu.fpu.csr.flag.data); mix(cpu.fpu.csr.compare); mix(cpu.clock);
  mix(cpu.jitClockTarget); mix(cpu.scc.epc); mix(cpu.scc.cause.exceptionCode); mix(cpu.scc.cause.branchDelay); mix(cpu.scc.status.exceptionLevel); mix(cpu.scc.badVirtualAddress);
  for(auto& line : cpu.dcache.lines) mix(line.key), mix(line.tagKey), mix(!!line.dirty);
  for(auto& line : cpu.icache.lines) mix(line.tagKey);
  for(auto& words : cpu.dcache.words) for(u32 w : words) mix(w);
  for(u32 n = 0; n < 0x8400; n += 4) mix(memory[0x30'0000 + n - 0x200 >> 2]);
  for(u32 n = 0; n < count; n++) mix(memory[0x20'0000 + n * 4 >> 2]);
  return h ^ h >> 32;
}
