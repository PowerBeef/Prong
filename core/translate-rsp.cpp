// Turns the programs of the RSP into WebAssembly. Included by ares/n64/rsp/rsp.cpp in place of ares' own recompiler.
//
// The rule of translate.cpp holds here too: whether a block is interpreted or runs as a function never shows. The time
// that instructions take only depends on the code itself, so it is worked out once, in plan(), and both ways use it.
using RspCode = RSP::Recompiler;
u32 translatedRsp[4];  //blocks, bytes, functions, instructions, since the start

// ---- programs and blocks ----

auto RSP::Recompiler::forget() -> void {
  for(auto& program : programs) release(program), program.lastUsed = 0;
  program = recent = nullptr;
}

auto RSP::Recompiler::release(Program& program) -> void {
  std::vector<u32> slots;
  for(auto& function : program.functions) slots.push_back(function->slot), codeBytes -= function->bytes;
  if(!slots.empty()) translate_drop(slots.data(), slots.size());
  spare.insert(spare.end(), slots.begin(), slots.end());
  program.functions.clear(); program.blocks.clear(); program.entries.clear();
  program.leaps = program.patience = 0;
  std::memset(program.first, 0, sizeof(program.first));
}

//IMEM has changed. More often than not, what is in it now followed the last program before.
PROFILE_NOINLINE auto RSP::Recompiler::findProgram() -> void {
  webCount[1]++;
  auto same = [&](const u8* code) {
    auto a = (const v128*)code, b = (const v128*)self.imem.data;
    for(u32 n = 0; n < 256; n += 8) {
      v128 d = _mm_setzero_si128(); for(u32 k : range(8)) d = _mm_or_si128(d, _mm_xor_si128(a[n + k], b[n + k]));
      if(!_mm_testz_si128(d, d)) return false;
    }
    return true;
  };
  if(recent) for(u32 n : range(4)) if(auto next = recent->after[n]; next && next->lastUsed && same(next->code)) {
    for(; n; n--) recent->after[n] = recent->after[n - 1];
    recent->after[0] = next; next->lastUsed = ++programUses;
    program = recent = next; return;
  }
  u64 hashcode = XXH3_64bits(self.imem.data, self.imem.size);
  auto found = &programs[0];
  for(auto& program : programs) {
    if(program.lastUsed && program.hashcode == hashcode) { found = &program; break; }
    if(program.lastUsed < found->lastUsed) found = &program;
  }
  if(!found->lastUsed || found->hashcode != hashcode) {
    release(*found);
    found->hashcode = hashcode; std::memcpy(found->code, self.imem.data, 4096);
    for(auto& after : found->after) after = nullptr;
  }
  found->lastUsed = ++programUses;
  if(recent && recent != found) { for(u32 n = 3; n; n--) recent->after[n] = recent->after[n - 1]; recent->after[0] = found; }
  program = recent = found;
}

//What the pipeline looks like after the wait for a branch that is taken.
auto RSP::Recompiler::stalled(Pipeline::Key key, u32 target) -> Pipeline::Key {
  auto& w = key.word;
  bool single = w[0] & 1 || target & 4;
  w[0] = single | (w[0] >> 1 & 3) << 2;
  w[6] = w[4]; w[7] = w[5]; w[4] = w[2]; w[5] = w[3]; w[2] = w[3] = 0;
  return key;
}
static constexpr u32 BranchClocks = 3;

static auto toPipeline(RSP::Pipeline& pipeline, const RSP::Pipeline::Key& key) -> void {
  pipeline.singleIssue = key.word[0] & 1;
  for(u32 n : range(3)) {
    pipeline.previous[n].load = key.word[0] >> 1 + n & 1;
    pipeline.previous[n].rWrite = key.word[2 + n * 2];
    pipeline.previous[n].vWrite = key.word[3 + n * 2];
  }
}

//Works out what a block consists of, and when each of its instructions starts.
auto RSP::Recompiler::plan(u32 address, const Pipeline::Key& key) -> std::unique_ptr<Block> {
  auto result = std::make_unique<Block>(); auto& block = *result;
  block.address = address;
  Pipeline pipeline = {}; toPipeline(pipeline, key);
  u32 start = address, clocks = 0; bool delaySlot = false, behind = false;
  while(true) {
    pipeline.begin();
    u32 group = block.ops.size();
    auto add = [&]() -> OpInfo {
      u32 i = self.imem.read<Word>(address); auto op = self.decoderEXECUTE(i);
      block.ops.push_back({.instruction = i, .address = (u16)address, .before = (u16)clocks, .flags = (u8)((delaySlot ? Op::Delay : 0) | (behind ? Op::Never : 0))});
      pipeline.issue(op);
      u32 rs = i >> 21 & 31, rd = i >> 11 & 31;
      if(i >> 26 == 0x10 && rs == 4 && (rd == 2 || rd == 3)) block.transfers = true;
      if(delaySlot && op.mayHalt()) block.stops = true;
      if(op.branch()) {
        if(delaySlot) { block.odd = true; return op; }
        u32 next = address + 4;
        switch(i >> 26) {
        case 0x00: block.kind = (i & 63) == 0x0d ? End::Halt : End::Register; break;
        case 0x02: case 0x03: block.kind = End::Jump; block.target = i << 2 & 0xffc; break;
        default: block.kind = End::Branch; block.target = next + (s16(i) << 2) & 0xffc;
        }
      }
      return op;
    };
    auto op = add();
    if(!pipeline.singleIssue && !op.branch() && !op.endBlock() && (address + 4 & 0xffc) != start) {
      auto second = self.decoderEXECUTE(self.imem.read<Word>(address + 4));
      if(canDualIssue(op, second)) address = address + 4 & 0xffc, op = add();
    }
    pipeline.end();
    clocks += pipeline.clocks;
    for(u32 n = group; n < block.ops.size(); n++) block.ops[n].after = clocks;
    block.ops.back().flags |= Op::Last;
    address = address + 4 & 0xffc;
    if(delaySlot || op.endBlock() || address == start) break;
    delaySlot = op.branch(); behind = delaySlot && block.kind == End::Halt;
  }
  if(block.kind == End::Next) block.target = address;
  if(block.kind != End::Next && !delaySlot) block.odd = true;  //a branch without its delay slot
  block.clocks = clocks; block.end = pipeline.key();
  return result;
}

//The block that starts at an address when the pipeline is in some state.
PROFILE_NOINLINE auto RSP::Recompiler::lookup(u32 address, const Pipeline::Key& key) -> Link {
  auto& program = *this->program;
  u32& first = program.first[address >> 2 & 1023];
  for(u32 n = first; n;) {
    auto& entry = program.entries[n - 1];
    if(entry.key == key) return entry.link;
    n = entry.next;
  }
  webCount[2]++;
  auto block = plan(address & 0xffc, key);
  Link link;
  for(u32 n = first; n && !link.block; n = program.entries[n - 1].next) {
    auto& known = *program.entries[n - 1].link.block;
    if(!(known.end == block->end) || known.ops.size() != block->ops.size()) continue;
    s32 extra = block->clocks - known.clocks; bool same = !block->transfers || !extra;
    for(u32 k = 0; k < known.ops.size() && same; k++) {
      //the RSP's registers and what stops it can tell the time
      auto& a = known.ops[k]; auto& b = block->ops[k]; u32 i = a.instruction;
      if(i >> 26 == 0x10 || i >> 26 == 0 && (i & 63) == 0x0d) same = b.before - a.before == extra && b.after - a.after == extra;
    }
    if(same) link = {&known, extra};
  }
  if(!link.block) { link = {block.get(), 0}; program.blocks.push_back(std::move(block)); }
  program.entries.push_back({link, key, first});
  first = program.entries.size();
  return link;
}

// ---- running ----

//The upper 32 bits of the accumulator: two halves of eight numbers in the core, whole numbers in generated code.
auto RSP::Recompiler::highIn() -> void {
  auto& v = self.vpu;
  _mm_store_si128((v128*)high[0], _mm_unpacklo_epi16(v.accm, v.acch));
  _mm_store_si128((v128*)high[1], _mm_unpackhi_epi16(v.accm, v.acch));
}
auto RSP::Recompiler::highOut() -> void {
  auto a = _mm_load_si128((const v128*)high[0]), b = _mm_load_si128((const v128*)high[1]);
  self.vpu.acch = _mm_packs_epi32(_mm_srai_epi32(a, 16), _mm_srai_epi32(b, 16));
  self.vpu.accm = _mm_packs_epi32(_mm_srai_epi32(_mm_slli_epi32(a, 16), 16), _mm_srai_epi32(_mm_slli_epi32(b, 16), 16));
}

//The clocks since the last time, up to a moment when `left` of them were left, have passed.
auto RSP::Recompiler::settle(s32 left) -> void {
  s32 clocks = budget - left; budget = left;  //below zero for a moment if a block starts with less of a wait than usual
  self.clock += clocks; self.profile.cycles += clocks;
  if(self.dma.busy.any()) self.dma.clock += clocks;
}

auto RSP::Recompiler::readControl(u32 index, u32 before, s32 left) -> u32 {
  if(index < 8) return self.ioRead(index << 2, self);
  if(index != 12) return rdp.readWord((index & 7) << 2, self);
  settle(left); self.clock += before;  //a clock
  u32 data = rdp.readWord((index & 7) << 2, self);
  self.clock -= before;
  return data;
}

//Clocks until something happens that the running code can't foresee.
auto RSP::Recompiler::time() -> s32 {
  s64 time = -self.clock;
  if(self.dma.busy.any()) time = min(time, -self.dma.clock);
  return min<s64>(time, 1 << 30);
}

//Returns what is left now, since a transfer may have started.
auto RSP::Recompiler::writeControl(u32 index, u32 before, u32 value, s32 left) -> s32 {
  settle(left); self.clock += before;
  if(index & 8) rdp.writeWord((index & 7) << 2, value, self); else self.ioWrite((index & 7) << 2, value, self);
  self.clock -= before;
  return budget = time();
}

//Time is up at the end of a block. If all that there is to do is a transfer to the data memory, the code goes on.
auto RSP::Recompiler::more(s32 left) -> s32 {
  settle(left);
  if(self.dma.busy.any() && self.dma.clock >= 0) self.dmaTransferStep();
  return budget = self.clock < 0 && program && !self.status.halted ? time() : 0;
}

//Runs any instruction but a branch or one for the control registers the way ares does.
static auto rspOne(u32 i) -> void {
  u32 instruction = rsp.pipeline.instruction;
  rsp.pipeline.instruction = i; rsp.interpreterEXECUTE(); rsp.pipeline.instruction = instruction;
  rsp.ipu.r[0].u32 = 0;
}

auto RSP::Recompiler::interpret(Block& block) -> u32 {
  auto& r = self.ipu.r; bool taken = false;
  for(auto& op : block.ops) {
    if(op.flags & Op::Never) break;
    u32 i = op.instruction, rs = r[i >> 21 & 31].u32, rt = r[i >> 16 & 31].u32, link = op.address + 8 & 0xfff;
    switch(i >> 26) {
    case 0x00:
      if((i & 63) == 0x08) { taken = true; target = rs & 0xffc; continue; }
      if((i & 63) == 0x09) { taken = true; target = rs & 0xffc; if(i >> 11 & 31) r[i >> 11 & 31].u32 = link; continue; }
      if((i & 63) != 0x0d) break;
      rspOne(i);
      if(op.flags & Op::Delay) continue;
      self.ipu.pc = op.address + 4 & 0xffc; left -= op.after;
      return Halt;
    case 0x01:
      switch(i >> 16 & 31) {
      case 0x10: r[31].u32 = link; [[fallthrough]];
      case 0x00: taken = (s32)rs < 0; continue;
      case 0x11: r[31].u32 = link; [[fallthrough]];
      case 0x01: taken = (s32)rs >= 0; continue;
      }
      continue;
    case 0x02: taken = true; continue;
    case 0x03: taken = true; r[31].u32 = link; continue;
    case 0x04: taken = rs == rt; continue;
    case 0x05: taken = rs != rt; continue;
    case 0x06: taken = (s32)rs <= 0; continue;
    case 0x07: taken = (s32)rs > 0; continue;
    case 0x10:
      if((i >> 21 & 31) == 0) { u32 v = readControl(i >> 11 & 15, op.before, left); if(i >> 16 & 31) r[i >> 16 & 31].u32 = v; }
      else if((i >> 21 & 31) == 4) left = writeControl(i >> 11 & 15, op.before, rt, left);
      else break;
      if(op.flags & Op::Last && self.status.halted && !(op.flags & Op::Delay)) { self.ipu.pc = op.address + 4 & 0xffc; left -= op.after; return Halt; }
      continue;
    }
    rspOne(i);
    if(op.flags & Op::Last && self.status.halted && !(op.flags & Op::Delay)) { self.ipu.pc = op.address + 4 & 0xffc; left -= op.after; return Halt; }
  }
  left -= block.clocks + (taken ? BranchClocks : 0);
  return taken ? Taken : Next;
}

//Brings the RSP's state up to date with the end of a block.
auto RSP::Recompiler::arrive(const Block& from, u32 exit) -> void {
  bool taken = exit == Taken;
  u32 pc = !taken ? from.ops.back().address + 4 & 0xffc : from.kind == End::Register ? target : from.target;
  toPipeline(self.pipeline, taken ? stalled(from.end, pc) : from.end);
  self.pipeline.clocks = taken ? BranchClocks : 0;
  self.ipu.pc = pc;
  if(from.kind != End::Next) self.branch.pc = pc;
}

//Where a block leads to. The program is still the same.
auto RSP::Recompiler::follow(Block& from, u32 exit) -> Link {
  if(from.kind == End::Register) {
    auto link = lookup(target, stalled(from.end, target));
    if(from.function && link.block->function == from.function) {
      from.function->tables[from.table][target >> 2] = link.block->entry + 1 | link.extra << 16;
    }
    return link;
  }
  auto& link = from.links[exit];
  if(!link.block) {
    u32 to = exit == Taken ? from.target : from.ops.back().address + 4 & 0xffc;
    link = lookup(to, exit == Taken ? stalled(from.end, to) : from.end);
  }
  return link;
}

//Runs until time is up or the RSP has halted.
PROFILE_NOINLINE auto RSP::Recompiler::run() -> void {
  auto& dma = self.dma;
  if(!program) findProgram();
  auto link = lookup(self.ipu.pc, self.pipeline.key());
  while(true) {
    auto block = link.block;
    if(unlikely(block->odd)) return self.interpretOdd();

    budget = time(); left = budget - link.extra;
    u32 exit;
    if(block->function) {
      auto& function = *block->function;
      highIn();
      u32 code = ((u32 (*)(u32, s32))(uintptr_t)function.slot)(block->entry + 1, left);
      highOut();
      exit = code & (1 << ExitBits) - 1; block = function.blocks[code >> ExitBits];
    } else {
      if(++block->runs == threshold) translate(*program, false);
      exit = interpret(*block);
    }
    settle(left);
    if(dma.busy.any() && dma.clock >= 0) self.dmaTransferStep();

    if(exit == Halt) {
      toPipeline(self.pipeline, block->end); self.pipeline.clocks = 0;
      return;
    }
    if(self.clock >= 0 || !program || self.status.halted) {
      arrive(*block, exit);
      if(self.clock >= 0 || self.status.halted) return;
      if(!program) findProgram();
      link = lookup(self.ipu.pc, self.pipeline.key());
      continue;
    }
    link = follow(*block, exit);
    if(unlikely(link.block->odd)) { arrive(*block, exit); continue; }
    //one function that leads to another all the time is better off together with it
    if(block->function && link.block->function && block->function != link.block->function && ++program->leaps == 16384u << program->patience * 2) {
      program->leaps = 0;
      if(program->patience < 2) program->patience++, translate(*program, true);
    }
  }
}

// ---- writing WebAssembly ----

namespace {

using namespace wasm;

//Functions of the core that generated code may call, in the order of the imports.
enum Import : u32 { Any, HighOut, HighIn, LoadAround, StoreAround, ReadControl, WriteControl, Divide, More, Imports };

//The vector unit's state in local variables. The accumulator's upper 32 bits are two vectors of four numbers, its
//lower 16 bits one of eight. Element n of a register is lane 7 - n, as in the core.
enum : u32 { AccLow = 32, AccHigh, CarryHigh, CarryLow, CompareHigh, CompareLow, ClipExtension, VectorSlots };
constexpr u64 Everything = (1ull << VectorSlots) - 1;
constexpr u64 bit(u32 n) { return 1ull << n; }
constexpr u64 Carry = bit(CarryHigh) | bit(CarryLow), Compare = bit(CompareHigh) | bit(CompareLow), Acc = bit(AccLow) | bit(AccHigh);

//What an instruction reads and replaces of the vector unit. A register that is replaced in part counts as read too.
struct Effects { u64 reads = 0, writes = 0; };
auto effects(u32 i) -> Effects {
  u32 vt = i >> 16 & 31, vs = i >> 11 & 31, vd = i >> 6 & 31, group = 0;
  switch(i >> 26) {
  case 0x32: if(vs == 11) { for(u32 n : range(8)) group |= 1u << (vt & 24) + n; return {group, group}; } if(vs > 9) return {}; return {bit(vt), bit(vt)};
  case 0x3a: if(vs == 11) { for(u32 n : range(8)) group |= 1u << (vt & 24) + n; return {group, 0}; } if(vs > 11) return {}; return {bit(vt), 0};
  case 0x12: break;
  default: return {};
  }
  if(!(i >> 25 & 1)) switch(i >> 21 & 31) {
    case 0: return {bit(vs), 0};
    case 2: return {(vs & 3) == 0 ? Carry : (vs & 3) == 1 ? Compare : bit(ClipExtension), 0};
    case 4: return {bit(vs), bit(vs)};
    case 6: return {0, (vs & 3) == 0 ? Carry : (vs & 3) == 1 ? Compare : bit(ClipExtension)};
    default: return {};
  }
  u64 both = bit(vs) | bit(vt), low = bit(vd) | bit(AccLow);
  switch(u32 f = i & 63) {
  case 0x00: case 0x01: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: return {both, bit(vd) | Acc};
  case 0x02: case 0x0a: return {bit(vt) | Acc, bit(vd) | Acc};
  case 0x0b: return {bit(AccHigh), bit(AccHigh) | bit(vd)};
  case 0x08: case 0x09: case 0x0c: case 0x0d: case 0x0e: return {both | Acc, bit(vd) | Acc};
  case 0x0f: return {both | bit(AccHigh), bit(vd) | bit(AccHigh)};
  case 0x10: case 0x11: return {both | bit(CarryLow), low | Carry};
  case 0x14: case 0x15: return {both, low | Carry};
  case 0x1d: { u32 e = i >> 21 & 15; return {e == 8 || e == 9 ? bit(AccHigh) : e == 10 ? bit(AccLow) : 0, bit(vd)}; }
  case 0x20: case 0x23: return {both | Carry, low | Carry | Compare};
  case 0x21: case 0x22: return {both | bit(CarryHigh), low | Carry | Compare};
  case 0x24: return {both | Carry | Compare | bit(ClipExtension), low | Carry | Compare | bit(ClipExtension)};
  case 0x25: case 0x26: return {both, low | Carry | Compare | bit(ClipExtension)};
  case 0x27: return {both | bit(CompareLow), low | Carry};
  case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: return {bit(vt) | bit(vd), low};
  case 0x37: case 0x3f: return {};
  }
  return {both, low};  //logic, VABS, and the reserved ones
}

//These remember something for the next one, whatever becomes of their result.
auto divides(u32 f) -> bool { return f >= 0x30 && f < 0x37 && f != 0x33; }

//Lane numbers that move the bytes between the last address of a line and any other to where they belong.
struct Tables {
  alignas(16) u8 from[16][16], upTo[16][16], keepFrom[16][16], keepUpTo[16][16];
  Tables() {
    for(s32 k : range(16)) for(s32 n : range(16)) {
      from[k][n] = n >= k ? 15 + k - n : 0x80; keepFrom[k][n] = n >= k ? 0 : 0xff;
      upTo[k][n] = n < k ? k - 1 - n : 0x80; keepUpTo[k][n] = n < k ? 0 : 0xff;
    }
  }
} tables;

struct RspWriter {
  using R = RSP::Recompiler; using Op = R::Op; using Block = R::Block; using End = R::End;
  R::Function& function;
  std::vector<Block*>& blocks;
  std::unordered_map<const Block*, u32> places;
    Bytes b, locals;                          //the types of the locals, after the two parameters
  enum : u32 { Entry = 0, Left = 1 };       //parameters
  s32 scalar[32], vector[VectorSlots + 1];  //the local of each register; AccHigh takes two
  bool held[32], dirty[32];                 //the local holds the register; memory has an older value
  bool heldVector[VectorSlots], dirtyVector[VectorSlots];
  bool known[32]; u32 value[32];            //the value is known, and in no local
  u32 code, at, one, two, taken, target;    //i32
  u32 x, y, z, w, p, q, none;               //v128; none is always zero
  u32 count = 0;                            //instructions
  u32 self = 0;                             //number of the block at work
  bool nested = false;                      //there are loops inside

  //where a branch can lead: everything that is open at the moment, by number
  std::vector<u32> open; u32 labels = 0;
  struct Loop { u32 first, last; };
  struct Item { u32 first, last; bool loop; u32 label; };
  struct Region { u32 first, last, label; std::vector<Item> items; u32 current = 0; };
  std::vector<Loop> loops; std::vector<Region*> regions; u32 leave = 0;

  RspWriter(R::Function& function) : function(function), blocks(function.blocks) {
    for(auto& s : scalar) s = -1; for(auto& s : vector) s = -1;
    for(u32 n = 0; n < blocks.size(); n++) places[blocks[n]] = n;
    for(auto l : {&code, &at, &one, &two, &taken, &target}) *l = local(I32);
    for(auto l : {&x, &y, &z, &w, &p, &q, &none}) *l = local(V128);
  }

  auto op(u8 v) -> void { b.push_back(v); }
  Hints hints;
  auto rarely(u8 v) -> void { hints.push_back({(u32)b.size(), 0}); op(v); }  //a branch that is hardly ever taken
  auto simd(u8 v) -> void { op(0xfd); leb(b, v); }
  auto local(u8 type) -> u32 { locals.push_back(type); return locals.size() + 1; }
  auto get(u32 l) -> void { op(0x20); leb(b, l); }
  auto set(u32 l) -> void { op(0x21); leb(b, l); }
  auto tee(u32 l) -> void { op(0x22); leb(b, l); }
  auto i32(s32 v) -> void { op(0x41); sleb(b, v); }
  auto memory(u8 o, u32 offset) -> void { op(o); op(0); leb(b, offset); }
  auto wide(u8 o, u32 offset) -> void { simd(o); op(0); leb(b, offset); }
  auto wideLane(u8 o, u32 offset, u32 lane) -> void { wide(o, offset); op(lane); }
  auto lane(u8 o, u32 lane) -> void { simd(o); op(lane); }
  template<typename F> auto shuffle(F&& from) -> void { simd(i8x16_shuffle); for(u32 n : range(16)) op(from(n)); }
  auto call(u32 f) -> void { op(call_); leb(b, f); }
  template<typename T> static auto place(T& field) -> u32 { return (u32)(uintptr_t)&field; }
  static auto dmem() -> u32 { return (u32)(uintptr_t)rsp.dmem.data; }

  //---- where branches lead ----
  auto begin(u8 kind) -> u32 { op(kind); op(Void); open.push_back(++labels); return labels; }
  auto end() -> void { op(end_); open.pop_back(); }
  auto rarelyTo(u32 label) -> void { hints.push_back({(u32)b.size(), 0}); to(br_if, label); }
  auto to(u8 kind, u32 label) -> void { u32 depth = 0; while(open[open.size() - 1 - depth] != label) depth++; op(kind); leb(b, depth); }
  auto depth(u32 label) -> u32 { u32 depth = 0; while(open[open.size() - 1 - depth] != label) depth++; return depth; }

  //---- registers ----
  // Within a block, registers live in local variables once they are used. At its end, those that have changed go back
  // to memory. Keeping them in locals for longer costs more than it saves: with that many of them, the browser's
  // compiler moves them around wherever two ways meet.
  auto forget() -> void {
    for(u32 r : range(32)) held[r] = dirty[r] = known[r] = false;
    for(auto& h : heldVector) h = false; for(auto& d : dirtyVector) d = false;
    known[0] = true; value[0] = 0;
  }
  //makes sure that the local holds the register, which has to happen before the ways of the code part
  auto touch(u32 r) -> void {
    if(known[r] || held[r]) return;
    if(scalar[r] < 0) scalar[r] = local(I32);
    i32(0); memory(i32_load, place(rsp.ipu.r[r])); set(scalar[r]); held[r] = true;
  }
  auto read(u32 r) -> void { touch(r); if(known[r]) i32(value[r]); else get(scalar[r]); }
  auto write(u32 r) -> void { if(scalar[r] < 0) scalar[r] = local(I32); set(scalar[r]); held[r] = dirty[r] = true; known[r] = false; }
  auto constant(u32 r, u32 v) -> void { if(!r) return; known[r] = dirty[r] = true; held[r] = false; value[r] = v; }
  auto lane(u32 r) -> u32 {
    if(vector[r] < 0) { vector[r] = local(V128); if(r == AccHigh) vector[VectorSlots] = local(V128); }
    return vector[r];
  }
  auto touchVector(u32 r) -> void { if(!heldVector[r]) load(r), heldVector[r] = true; }
  auto readVector(u32 r) -> void { touchVector(r); get(lane(r)); }
  auto changed(u32 r) -> void { heldVector[r] = dirtyVector[r] = true; }
  auto writeVector(u32 r) -> void { set(lane(r)); changed(r); }
  //the accumulator's upper part
  auto high(u32 half) -> u32 { lane(AccHigh); return half ? vector[VectorSlots] : vector[AccHigh]; }

  auto load(u32 r) -> void {
    if(r != AccHigh) { i32(0); wide(v128_load, home(r)); return set(lane(r)); }
    for(u32 half : range(2)) i32(0), wide(v128_load, place(rsp.recompiler.high[half])), set(high(half));
  }
  auto store(u32 r) -> void {
    if(r != AccHigh) { i32(0); get(lane(r)); return wide(v128_store, home(r)); }
    for(u32 half : range(2)) i32(0), get(high(half)), wide(v128_store, place(rsp.recompiler.high[half]));
  }
  static auto home(u32 r) -> u32 {
    auto& v = rsp.vpu;
    if(r < 32) return place(v.r[r]);
    return r == AccLow ? place(v.accl) : r == CarryHigh ? place(v.vcoh) : r == CarryLow ? place(v.vcol) : r == CompareHigh ? place(v.vcch) : r == CompareLow ? place(v.vccl) : place(v.vce);
  }
  auto storeScalarRegister(u32 r) -> void { i32(0); if(known[r]) i32(value[r]); else get(scalar[r]); memory(i32_store, place(rsp.ipu.r[r])); }
  //Everything that has changed goes to memory. The locals stay as they are.
  auto flush() -> void {
    for(u32 r : range(32)) if(dirty[r] && r) storeScalarRegister(r);
    for(u32 r : range((u32)VectorSlots)) if(dirtyVector[r]) store(r);
  }
  auto odd() -> void { shuffle([](u32 n) { return n * 2 - (n & 1) + 2; }); }    //the upper halves of eight numbers
  auto even() -> void { shuffle([](u32 n) { return n * 2 - (n & 1); }); }       //the lower ones
  auto accMiddle() -> void { touchVector(AccHigh); get(high(0)); get(high(1)); even(); }
  auto accUpper() -> void { touchVector(AccHigh); get(high(0)); get(high(1)); odd(); }

  //---- through memory: whatever is not written out here ----
  auto any(u32 i, u32 scalarReads, u32 scalarWrites) -> void {
    auto e = effects(i);
    for(u32 r : range(32)) if(r && scalarReads >> r & 1 && dirty[r]) storeScalarRegister(r);
    for(u32 r : range((u32)VectorSlots)) if((e.reads | e.writes) >> r & 1 && dirtyVector[r]) store(r);
    //the accumulator's upper part has another form in the core
    if(e.reads & bit(AccHigh)) call(HighOut);
    i32(i); call(Any);
    if(e.writes & bit(AccHigh)) call(HighIn);
    for(u32 r : range((u32)VectorSlots)) if(e.writes >> r & 1 && heldVector[r]) load(r);
    for(u32 r : range(32)) if(r && scalarWrites >> r & 1) known[r] = held[r] = dirty[r] = false;
  }
  auto anyMemory(u32 i) -> void { any(i, 1u << (i >> 21 & 31), 0); }

  //---- data memory ----
  struct Where { bool fixed; u32 address; };
  auto where(u32 rs, s32 offset) -> Where {
    if(known[rs]) return {true, value[rs] + offset & 0xfff};
    read(rs); if(offset) i32(offset), op(i32_add); i32(0xfff); op(i32_and); set(at);
    return {false, 0};
  }
  auto base(Where a) -> void { if(a.fixed) i32(0); else get(at); }
  auto offset(Where a) -> u32 { return dmem() + a.address; }
  auto address(Where a) -> void { if(a.fixed) i32(a.address); else get(at); }
  //what reaches past the end goes on at the start, which is rare
  template<typename F, typename G> auto around(Where a, u32 size, u8 type, F&& slow, G&& quick) -> void {
    if(size == 1 || a.fixed && a.address <= 0x1000 - size) return quick();
    if(a.fixed) return slow();
    get(at); i32(0x1000 - size); op(i32_gt_u); rarely(if_); op(type); open.push_back(0);
    slow(); op(else_); quick(); end();
  }
  auto swap16() -> void { set(one); get(one); i32(8); op(i32_shl); get(one); i32(8); op(i32_shr_u); op(i32_or); }
  auto swap32() -> void {
    set(one); get(one); i32(0x00ff00ff); op(i32_and); i32(8); op(i32_rotr); get(one); i32(8); op(i32_rotl); i32(0x00ff00ff); op(i32_and); op(i32_or);
  }
  auto loadScalar(u32 i) -> void {
    u32 rt = i >> 16 & 31, o = i >> 26 & 7; if(!rt) return;
    auto a = where(i >> 21 & 31, s16(i));
    around(a, o & 3 ? (o & 3) == 1 ? 2 : 4 : 1, I32, [&] { i32(i); address(a); call(LoadAround); }, [&] {
      base(a);
      switch(o) {
      case 0: return memory(i32_load8_s, offset(a));
      case 4: return memory(i32_load8_u, offset(a));
      case 1: memory(i32_load16_u, offset(a)); set(one); get(one); op(i32_extend8_s); i32(8); op(i32_shl); get(one); i32(8); op(i32_shr_u); return op(i32_or);
      case 5: memory(i32_load16_u, offset(a)); set(one); get(one); i32(8); op(i32_shl); i32(0xff00); op(i32_and); get(one); i32(8); op(i32_shr_u); return op(i32_or);
      }
      memory(i32_load, offset(a)); swap32();
    });
    write(rt);
  }
  auto storeScalar(u32 i) -> void {
    u32 rt = i >> 16 & 31, o = i >> 26 & 3;
    auto a = where(i >> 21 & 31, s16(i));
    touch(rt);
    around(a, o ? o == 1 ? 2 : 4 : 1, Void, [&] { i32(i); address(a); read(rt); call(StoreAround); }, [&] {
      base(a); read(rt);
      if(o == 0) return memory(i32_store8, offset(a));
      if(!rt) return memory(o == 1 ? i32_store16 : i32_store, offset(a));
      if(o == 1) { set(one); get(one); i32(8); op(i32_shl); get(one); i32(8); op(i32_shr_u); i32(0xff); op(i32_and); op(i32_or); return memory(i32_store16, offset(a)); }
      swap32(); memory(i32_store, offset(a));
    });
  }

  auto loadVector(u32 i) -> void;
  auto storeVector(u32 i) -> void;
  auto transpose(u32 i, u32 rs, u32 group, u32 first, s32 distance, bool isStore) -> void;
  auto move(u32 i, u64 live) -> void;
  auto compute(u32 i, u64 live) -> void;
  auto special(u32 i, u32 pc) -> void;
  auto condition(u32 i, u32 pc) -> s32;
  auto control(const Op& o, const Block& block) -> void;
  auto instruction(const Op& o, const Block& block, u64 live) -> void;

  auto halt(const Op& o) -> void;
  auto check() -> void;
  auto go(const Block& block, u32 exit, bool tail) -> void;
  auto jump(u32 v, bool tail) -> void;
  auto segment(u32 n) -> void;
  auto region(u32 first, u32 last, bool root) -> void;
  auto write() -> Code;
};

// ---- loads and stores of vectors ----

auto RspWriter::loadVector(u32 i) -> void {
  static const u8 shift[] = {0, 1, 2, 3, 4, 4, 3, 3, 4, 4, 4, 4};
  u32 rs = i >> 21 & 31, vt = i >> 16 & 31, kind = i >> 11 & 31, e = i >> 7 & 15;
  if(kind > 11 || kind == 10) return;
  s32 distance = (s32)(i << 25) >> 25;
  if(kind == 11 && !(e & 1)) return transpose(i, rs, vt & 24, e / 2, distance * 16, false);
  if(kind > 7 || kind > 3 && e) return anyMemory(i);
  auto a = where(rs, distance * (1 << shift[kind]));
  touch(rs); touchVector(vt);
  switch(kind) {
  case 0: base(a); readVector(vt); wideLane(v128_load8_lane, offset(a), 15 - e); return writeVector(vt);
  case 1: case 2: case 3: {
    u32 size = 1 << kind;
    around(a, size, Void, [&] { anyMemory(i); }, [&] {
      if(kind == 1 && !(e & 1)) {
        readVector(vt); base(a); memory(i32_load16_u, offset(a)); swap16(); lane(i16x8_replace, 7 - e / 2);
      } else {
        readVector(vt); base(a);
        if(kind == 1) i32(0), simd(i32x4_splat), wideLane(v128_load16_lane, offset(a), 0); else wide(kind == 2 ? v128_load32_zero : v128_load64_zero, offset(a));
        if(kind == 3 && !(e & 7)) {
          set(x); get(x); get(x); shuffle([](u32 n) { return n ^ 7; }); shuffle([&](u32 n) { return e ? (n < 8 ? 16 + n : n) : (n < 8 ? n : 8 + n); });
        } else shuffle([&](u32 n) { u32 from = 15 - e - n; return from < size ? 16 + from : n; });
      }
      writeVector(vt);
    });
    return;
  }
  case 4: case 5: {
    auto& lanes = kind == 4 ? tables.from : tables.upTo; auto& keep = kind == 4 ? tables.keepFrom : tables.keepUpTo;
    if(a.fixed) {
      u32 k = a.address & 15; if(kind == 5 && !k) return;
      readVector(vt); i32(0); wide(v128_load, dmem() + (a.address & 0xff0)); shuffle([&](u32 n) { return keep[k][n] ? n : 16 + lanes[k][n]; });
      return writeVector(vt);
    }
    auto general = [&] {
      get(at); i32(0xff0); op(i32_and); wide(v128_load, dmem());
      get(at); i32(15); op(i32_and); i32(4); op(i32_shl); tee(one); wide(v128_load, place(lanes)); simd(i8x16_swizzle);
      readVector(vt); get(one); wide(v128_load, place(keep)); simd(v128_and); simd(v128_or); writeVector(vt);
    };
    if(kind == 5) return general();
    get(at); i32(15); op(i32_and); rarely(if_); op(Void); open.push_back(0); general(); op(else_);
    get(at); wide(v128_load, dmem()); set(x); get(x); get(x); shuffle([](u32 n) { return 15 - n; }); writeVector(vt); end();
    return;
  }
  case 6: case 7: {
    auto quick = [&] {
      base(a); wide(v128_load64_zero, offset(a)); set(x); get(x); get(x); shuffle([](u32 n) { return n & 1 ? 7 - n / 2 : 15; });
      if(kind == 7) i32(1), simd(i16x8_shr_u);
      writeVector(vt);
    };
    if(a.fixed) { if(a.address & 7) anyMemory(i); else quick(); return; }
    get(at); i32(7); op(i32_and); rarely(if_); op(Void); open.push_back(0); anyMemory(i); op(else_); quick(); end();
  }
  }
}

//LTV and STV: each of eight registers has one element of a line. Element n belongs to register n + first, all within
//the group. A load moves the elements on by as many places, so that lines become columns.
auto RspWriter::transpose(u32 i, u32 rs, u32 group, u32 first, s32 distance, bool isStore) -> void {
  auto a = where(rs, distance);
  touch(rs); for(u32 n : range(8)) touchVector(group + n);
  auto quick = [&] {
    if(isStore) {
      //blends of two, of four, of all
      for(u32 n : range(8)) {
        get(lane(group + (n + first & 7)));
        for(u32 step = 1; n & step; step <<= 1) { shuffle([&](u32 k) { return 7 - k / 2 & step ? 16 + k : k; }); if(step == 4) break; }
      }
      set(x); base(a); get(x); get(x); shuffle([](u32 n) { return 15 - n; }); return wide(v128_store, offset(a));
    }
    base(a); wide(v128_load, offset(a)); set(x);
    get(x); get(x); shuffle([&](u32 k) { u32 n = 7 - k / 2, from = n + first & 7; return from * 2 + (k & 1 ? 0 : 1); }); set(x);
    for(u32 n : range(8)) {
      u32 r = group + (n + first & 7);
      get(lane(r)); get(x); shuffle([&](u32 k) { return k / 2 == 7 - n ? 16 + k : k; }); writeVector(r);
    }
  };
  u32 mask = isStore ? 7 : 15;
  if(a.fixed) { if(a.address & mask || a.address > 0xff0) anyMemory(i); else quick(); return; }
  get(at); i32(mask); op(i32_and); if(isStore) get(at), i32(0xff0), op(i32_gt_u), op(i32_or);
  rarely(if_); op(Void); open.push_back(0); anyMemory(i); op(else_); quick(); end();
}

auto RspWriter::storeVector(u32 i) -> void {
  static const u8 shift[] = {0, 1, 2, 3, 4, 4, 3, 3, 4, 4, 4, 4};
  u32 rs = i >> 21 & 31, vt = i >> 16 & 31, kind = i >> 11 & 31, e = i >> 7 & 15;
  if(kind > 11) return;
  s32 distance = (s32)(i << 25) >> 25;
  if(kind == 11) return transpose(i, rs, vt & 24, e / 2, distance * 16, true);
  if(kind > 7 || kind > 3 && e) return anyMemory(i);
  auto a = where(rs, distance * (1 << shift[kind]));
  touch(rs); touchVector(vt);
  switch(kind) {
  case 0: base(a); readVector(vt); return wideLane(v128_store8_lane, offset(a), 15 - e);
  case 1: case 2: case 3:
    around(a, 1 << kind, Void, [&] { anyMemory(i); }, [&] {
      base(a);
      if(kind == 1 && !(e & 1)) { readVector(vt); lane(i16x8_extract_u, 7 - e / 2); swap16(); return memory(i32_store16, offset(a)); }
      readVector(vt); readVector(vt);
      if(kind == 3 && !(e & 7)) { shuffle([](u32 n) { return n ^ 7; }); return wideLane(v128_store64_lane, offset(a), e ? 0 : 1); }
      shuffle([&](u32 n) { return 15 - (e + n & 15); });
      wideLane(kind == 1 ? v128_store16_lane : kind == 2 ? v128_store32_lane : v128_store64_lane, offset(a), 0);
    });
    return;
  case 4: case 5: {
    auto& lanes = kind == 4 ? tables.from : tables.upTo; auto& keep = kind == 4 ? tables.keepFrom : tables.keepUpTo;
    if(a.fixed) {
      u32 k = a.address & 15, line = dmem() + (a.address & 0xff0); if(kind == 5 && !k) return;
      i32(0); i32(0); wide(v128_load, line); readVector(vt); shuffle([&](u32 n) { return keep[k][n] ? n : 16 + lanes[k][n]; }); return wide(v128_store, line);
    }
    auto general = [&] {
      get(at); i32(0xff0); op(i32_and); tee(two);
      readVector(vt); get(at); i32(15); op(i32_and); i32(4); op(i32_shl); tee(one); wide(v128_load, place(lanes)); simd(i8x16_swizzle);
      get(two); wide(v128_load, dmem()); get(one); wide(v128_load, place(keep)); simd(v128_and); simd(v128_or); wide(v128_store, dmem());
    };
    if(kind == 5) return general();
    get(at); i32(15); op(i32_and); rarely(if_); op(Void); open.push_back(0); general(); op(else_);
    get(at); readVector(vt); readVector(vt); shuffle([](u32 n) { return 15 - n; }); wide(v128_store, dmem()); end();
    return;
  }
  case 6: case 7:
    around(a, 8, Void, [&] { anyMemory(i); }, [&] {
      base(a); readVector(vt); if(kind == 7) i32(1), simd(i16x8_shl); set(x); get(x); get(x);
      shuffle([](u32 n) { return n < 8 ? 15 - n * 2 : 0; }); wideLane(v128_store64_lane, offset(a), 0);
    });
  }
}

// ---- moves between the units ----

auto RspWriter::move(u32 i, u64 live) -> void {
  u32 rt = i >> 16 & 31, rd = i >> 11 & 31, e = i >> 7 & 15;
  switch(i >> 21 & 31) {
  case 0:  //MFC2
    if(!rt) return;
    if(!(e & 1)) { readVector(rd); lane(i16x8_extract_s, 7 - e / 2); return write(rt); }
    readVector(rd); lane(i8x16_extract_u, 15 - e); i32(8); op(i32_shl); readVector(rd); lane(i8x16_extract_u, 15 - (e + 1 & 15)); op(i32_or); op(i32_extend16_s);
    return write(rt);
  case 2:  //CFC2
    if(!rt) return;
    if(rd & 2) get(none); else readVector(rd & 1 ? CompareHigh : CarryHigh);
    readVector(rd & 2 ? ClipExtension : rd & 1 ? CompareLow : CarryLow);
    simd(i8x16_narrow_s); set(x); get(x); get(x); shuffle([](u32 n) { return 15 - n; }); simd(i8x16_bitmask); op(i32_extend16_s);
    return write(rt);
  case 4:  //MTC2
    if(!(live & bit(rd))) return;
    if(!(e & 1)) { readVector(rd); read(rt); lane(i16x8_replace, 7 - e / 2); return writeVector(rd); }
    readVector(rd); read(rt); i32(8); op(i32_shr_u); lane(i8x16_replace, 15 - e);
    if(e != 15) read(rt), lane(i8x16_replace, 14 - e);
    return writeVector(rd);
  case 6: {  //CTC2
    auto spread = [&](u32 shift, u32 to) {
      if(!(live & bit(to))) return;
      read(rt); if(shift) i32(shift), op(i32_shr_u); simd(i8x16_splat);
      simd(v128_const); for(u32 n : range(16)) op(1 << 7 - n / 2);
      tee(x); simd(v128_and); get(x); simd(i16x8_eq); writeVector(to);
    };
    spread(0, rd & 2 ? ClipExtension : rd & 1 ? CompareLow : CarryLow);
    if(!(rd & 2)) spread(8, rd & 1 ? CompareHigh : CarryHigh);
  }
  }
}

// ---- the vector unit ----

auto RspWriter::compute(u32 i, u64 live) -> void {
  u32 e = i >> 21 & 15, vt = i >> 16 & 31, vs = i >> 11 & 31, vd = i >> 6 & 31, f = i & 63;
  auto effect = effects(i);
  if(!(effect.writes & live) && !divides(f)) return;
  if(f == 0x02 || f == 0x03 || f == 0x0a || f == 0x0b) return any(i, 0, 0);
  bool wantD = live & bit(vd), wantLow = live & bit(AccLow), wantHigh = live & bit(AccHigh);

  auto A = [&] { readVector(vs); };
  //the second operand, with elements repeated as the instruction says
  touchVector(vt); u32 second = lane(vt);
  auto repeat = [&] {
    if(e < 2) return;
    get(lane(vt)); get(lane(vt));
    shuffle([&](u32 n) { u32 k = 7 - n / 2, from = e & 8 ? e & 7 : e & 4 ? k & 4 | e & 3 : k & 6 | e & 1; return (7 - from) * 2 + (n & 1); });
    set(w); second = w;
  };
  auto B = [&] { get(second); };
  auto zero = [&](u32 r) { if(live & bit(r)) get(none), writeVector(r); };
  //the result goes to the accumulator's low part and to the register
  auto result = [&] {
    if(wantLow) { if(wantD) { tee(lane(AccLow)); changed(AccLow); writeVector(vd); } else writeVector(AccLow); }
    else if(wantD) writeVector(vd); else op(drop_);
  };
  //products: x holds the lower halves of all eight, p and q all bits of the first and the last four
  auto low = [&] { A(); B(); simd(i16x8_mul); };
  auto signedProducts = [&] { A(); B(); simd(i32x4_extmul_low_s); set(p); A(); B(); simd(i32x4_extmul_high_s); set(q); };
  //one operand is signed, the other isn't
  auto mixedProducts = [&](bool signedFirst) {
    for(u32 half : range(2)) {
      A(); simd((signedFirst ? i32x4_extend_low_s : i32x4_extend_low_u) + half); B(); simd((signedFirst ? i32x4_extend_low_u : i32x4_extend_low_s) + half);
      simd(i32x4_mul); set(half ? q : p);
    }
  };
  auto upperProducts = [&] { A(); B(); simd(i32x4_extmul_low_u); A(); B(); simd(i32x4_extmul_high_u); odd(); };
  auto saturated = [&] { touchVector(AccHigh); get(high(0)); get(high(1)); simd(i16x8_narrow_s); };
  auto saturatedUnsigned = [&] { get(high(0)); get(high(1)); simd(i16x8_narrow_u); tee(x); get(x); i32(15); simd(i16x8_shr_s); simd(v128_or); };
  //the low part, unless the rest doesn't fit into 16 bits
  auto saturatedLow = [&] {
    readVector(AccLow); accUpper(); tee(x); i32(15); simd(i16x8_shr_s); simd(v128_not);
    get(x); accMiddle(); i32(15); simd(i16x8_shr_s); simd(i16x8_eq); simd(v128_bitselect);
  };
  //adds what is in x to the low part, and leaves the carries in y
  auto addLow = [&] { readVector(AccLow); get(x); simd(i16x8_add); tee(lane(AccLow)); changed(AccLow); get(x); simd(i16x8_lt_u); set(y); };
  auto addHigh = [&](s32 shift, bool carry) {
    touchVector(AccHigh);
    for(u32 half : range(2)) {
      get(high(half));
      if(shift >= 0) { get(half ? q : p); if(shift) i32(shift), simd(i32x4_shr_s); simd(i32x4_add); }
      if(carry) get(y), simd(i32x4_extend_low_s + half), simd(i32x4_sub);  //a carry is -1
      set(high(half));
    }
    changed(AccHigh);
  };
  auto setHigh = [&](s32 shift) { for(u32 half : range(2)) { get(half ? q : p); if(shift) i32(shift), simd(i32x4_shr_s); set(high(half)); } changed(AccHigh); };

  switch(f) {
  case 0x00: case 0x01: {  //VMULF, VMULU
    repeat();
    if(f == 0x00 && !wantLow && !wantHigh) { A(); B(); simd(i16x8_q15mulr); return writeVector(vd); }
    bool upper = wantHigh || f == 0x01 && wantD;
    if(upper) signedProducts();
    if(wantLow) low(), i32(1), simd(i16x8_shl), i32(0x8000), simd(i16x8_splat), simd(i16x8_add), set(z);
    if(f == 0x00 && wantD) A(), B(), simd(i16x8_q15mulr), writeVector(vd);
    if(upper) for(u32 half : range(2)) { get(half ? q : p); i32(0x4000); simd(i32x4_splat); simd(i32x4_add); i32(15); simd(i32x4_shr_s); set(high(half)); }
    if(upper) changed(AccHigh);
    if(wantLow) get(z), writeVector(AccLow);
    if(f == 0x01 && wantD) saturatedUnsigned(), writeVector(vd);
    return;
  }
  case 0x04:  //VMUDL
    repeat();
    if(wantLow || wantD) upperProducts(), result();
    if(wantHigh) { for(u32 half : range(2)) get(none), set(high(half)); changed(AccHigh); }
    return;
  case 0x05: case 0x06:  //VMUDM, VMUDN
    repeat();
    if(wantHigh || f == 0x05 && wantD) mixedProducts(f == 0x05);
    if(wantLow || f == 0x06 && wantD) low(), set(x);
    if(wantHigh || f == 0x05 && wantD) setHigh(16);
    if(wantLow) get(x), writeVector(AccLow);
    if(wantD) { if(f == 0x05) saturated(); else get(x); writeVector(vd); }
    return;
  case 0x07:  //VMUDH
    repeat(); signedProducts(); setHigh(0); zero(AccLow);
    if(wantD) saturated(), writeVector(vd);
    return;
  case 0x08: case 0x09:  //VMACF, VMACU
    repeat(); signedProducts(); low(); i32(1); simd(i16x8_shl); set(x); addLow(); addHigh(15, true);
    if(wantD) { if(f == 0x08) saturated(); else saturatedUnsigned(); writeVector(vd); }
    return;
  case 0x0c:  //VMADL
    repeat(); upperProducts(); set(x); addLow(); addHigh(-1, true);
    if(wantD) saturatedLow(), writeVector(vd);
    return;
  case 0x0d: case 0x0e:  //VMADM, VMADN
    repeat(); mixedProducts(f == 0x0d); low(); set(x); addLow(); addHigh(16, true);
    if(wantD) { if(f == 0x0d) saturated(); else saturatedLow(); writeVector(vd); }
    return;
  case 0x0f:  //VMADH
    repeat(); signedProducts(); addHigh(0, false);
    if(wantD) saturated(), writeVector(vd);
    return;
  case 0x10:  //VADD
    repeat();
    if(wantD) { A(); B(); simd(i16x8_min_s); readVector(CarryLow); simd(i16x8_sub_sat_s); A(); B(); simd(i16x8_max_s); simd(i16x8_add_sat_s); set(z); }
    if(wantLow) A(), B(), simd(i16x8_add), readVector(CarryLow), simd(i16x8_sub), writeVector(AccLow);
    zero(CarryLow); zero(CarryHigh);
    if(wantD) get(z), writeVector(vd);
    return;
  case 0x11:  //VSUB
    repeat();
    B(); readVector(CarryLow); simd(i16x8_sub); set(x);
    if(wantD) { B(); readVector(CarryLow); simd(i16x8_sub_sat_s); set(y); A(); get(y); simd(i16x8_sub_sat_s); get(y); get(x); simd(i16x8_gt_s); simd(i16x8_add_sat_s); set(z); }
    if(wantLow) A(), get(x), simd(i16x8_sub), writeVector(AccLow);
    zero(CarryLow); zero(CarryHigh);
    if(wantD) get(z), writeVector(vd);
    return;
  case 0x13:  //VABS
    repeat();
    A(); i32(15); simd(i16x8_shr_s); set(x);
    B(); A(); get(none); simd(i16x8_eq); simd(v128_andnot); get(x); simd(v128_xor); set(y);
    if(wantLow) get(y), get(x), simd(i16x8_sub), writeVector(AccLow);
    if(wantD) get(y), get(x), simd(i16x8_sub_sat_s), writeVector(vd);
    return;
  case 0x14:  //VADDC
    repeat(); A(); B(); simd(i16x8_add); set(x);
    if(live & bit(CarryLow)) get(x), A(), simd(i16x8_lt_u), writeVector(CarryLow);
    zero(CarryHigh); get(x); return result();
  case 0x15:  //VSUBC
    repeat(); A(); B(); simd(i16x8_sub); set(x);
    if(live & bit(CarryLow)) A(), B(), simd(i16x8_lt_u), writeVector(CarryLow);
    if(live & bit(CarryHigh)) A(), B(), simd(i16x8_ne), writeVector(CarryHigh);
    get(x); return result();
  case 0x1d:  //VSAR
    if(e == 8) accUpper(); else if(e == 9) accMiddle(); else if(e == 10) readVector(AccLow); else get(none);
    return writeVector(vd);
  case 0x20: case 0x21: case 0x22: case 0x23:  //VLT, VEQ, VNE, VGE
    repeat();
    if(f == 0x20) A(), B(), simd(i16x8_lt_s), A(), B(), simd(i16x8_eq), readVector(CarryHigh), simd(v128_and), readVector(CarryLow), simd(v128_and), simd(v128_or);
    if(f == 0x21) A(), B(), simd(i16x8_eq), readVector(CarryHigh), simd(v128_andnot);
    if(f == 0x22) A(), B(), simd(i16x8_ne), readVector(CarryHigh), simd(v128_or);
    if(f == 0x23) A(), B(), simd(i16x8_gt_s), A(), B(), simd(i16x8_eq), readVector(CarryHigh), readVector(CarryLow), simd(v128_and), simd(v128_andnot), simd(v128_or);
    set(x);
    if(live & bit(CompareLow)) get(x), writeVector(CompareLow);
    zero(CompareHigh); zero(CarryHigh); zero(CarryLow);
    A(); B(); get(x); simd(v128_bitselect); return result();
  case 0x24: {  //VCL
    repeat();
    B(); readVector(CarryLow); simd(v128_xor); readVector(CarryLow); simd(i16x8_sub); set(x);  //the negated operand, where the signs differ
    A(); get(x); simd(i16x8_sub); set(y);
    get(y); get(none); simd(i16x8_eq); set(p);
    get(y); A(); B(); simd(i16x8_add_sat_u); simd(i16x8_eq); set(q);
    get(p); get(q); simd(v128_or); get(p); get(q); simd(v128_and); readVector(ClipExtension); simd(v128_bitselect);
    readVector(CompareLow); readVector(CarryLow); readVector(CarryHigh); simd(v128_andnot); simd(v128_bitselect); set(p);  //less or equal
    readVector(CompareHigh); A(); B(); simd(i16x8_ge_u); readVector(CarryLow); readVector(CarryHigh); simd(v128_or); simd(v128_bitselect); set(q);  //greater or equal
    get(x); A(); get(p); get(q); readVector(CarryLow); simd(v128_bitselect); simd(v128_bitselect); set(z);
    if(live & bit(CompareHigh)) get(q), writeVector(CompareHigh);
    if(live & bit(CompareLow)) get(p), writeVector(CompareLow);
    zero(CarryHigh); zero(CarryLow); zero(ClipExtension);
    get(z); return result();
  }
  case 0x25: {  //VCH
    repeat();
    A(); B(); simd(v128_xor); i32(15); simd(i16x8_shr_s); set(z);  //where the signs differ
    B(); get(z); simd(v128_xor); get(z); simd(i16x8_sub); set(x);
    A(); get(x); simd(i16x8_sub); set(y);
    B(); i32(15); simd(i16x8_shr_s); get(y); get(none); simd(i16x8_ge_s); get(z); simd(v128_bitselect); set(q);
    get(y); get(none); simd(i16x8_le_s); B(); i32(15); simd(i16x8_shr_s); get(z); simd(v128_bitselect); set(p);
    if(live & (Carry | bit(ClipExtension))) {
      if(live & (bit(ClipExtension) | bit(CarryHigh))) {
        get(y); get(z); simd(i16x8_eq); get(z); simd(v128_and); writeVector(ClipExtension);
        if(live & bit(CarryHigh)) get(y), get(none), simd(i16x8_eq), readVector(ClipExtension), simd(v128_or), simd(v128_not), writeVector(CarryHigh);
      }
      if(live & bit(CarryLow)) get(z), writeVector(CarryLow);
    }
    if(live & bit(CompareHigh)) get(q), writeVector(CompareHigh);
    if(live & bit(CompareLow)) get(p), writeVector(CompareLow);
    if(!wantD && !wantLow) return;
    get(x); A(); get(p); get(q); get(z); simd(v128_bitselect); simd(v128_bitselect); return result();
  }
  case 0x26: {  //VCR
    repeat();
    A(); B(); simd(v128_xor); i32(15); simd(i16x8_shr_s); set(z);
    A(); get(z); simd(v128_and); B(); simd(i16x8_add); i32(15); simd(i16x8_shr_s); set(p);
    A(); get(z); simd(v128_or); B(); simd(i16x8_min_s); B(); simd(i16x8_eq); set(q);
    if(live & bit(CompareHigh)) get(q), writeVector(CompareHigh);
    if(live & bit(CompareLow)) get(p), writeVector(CompareLow);
    zero(CarryHigh); zero(CarryLow); zero(ClipExtension);
    if(!wantD && !wantLow) return;
    B(); get(z); simd(v128_xor); A(); get(p); get(q); get(z); simd(v128_bitselect); simd(v128_bitselect); return result();
  }
  case 0x27:  //VMRG
    repeat(); zero(CarryHigh); zero(CarryLow);
    A(); B(); readVector(CompareLow); simd(v128_bitselect); return result();
  case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d:
    repeat(); A(); B(); simd(f < 0x2a ? v128_and : f < 0x2c ? v128_or : v128_xor); if(f & 1) simd(v128_not);
    return result();
  case 0x30: case 0x31: case 0x34: case 0x35: case 0x32: case 0x36: case 0x33: {
    //VRCP, VRCPL, VRSQ, VRSQL, VRCPH, VRSQH, VMOV
    u32 de = vs & 7, from = vt;
    if(f == 0x33) {
      u32 k = e & 8 ? e & 7 : e & 4 ? de & 4 | e & 3 : e & 2 ? de & 6 | e & 1 : de;
      readVector(vt); lane(i16x8_extract_u, 7 - k); set(two);
    } else if(f == 0x32 || f == 0x36) {
      i32(0); memory(i32_load16_u, place(rsp.vpu.divout)); set(two);
      i32(0); readVector(vt); lane(i16x8_extract_u, 7 - (e & 7)); memory(i32_store16, place(rsp.vpu.divin));
      i32(0); i32(1); memory(i32_store8, place(rsp.vpu.divdp));
    } else {
      i32(f); readVector(vt); lane(i16x8_extract_u, 7 - (e & 7)); call(Divide); set(two);
    }
    if(wantLow) repeat(), B(), writeVector(AccLow);
    if(wantD) readVector(vd), get(two), lane(i16x8_replace, 7 - de), writeVector(vd);
    return;
  }
  }
  //reserved
  repeat();
  if(wantLow) A(), B(), simd(i16x8_add), writeVector(AccLow);
  zero(vd);
}

// ---- the scalar unit ----

auto RspWriter::special(u32 i, u32 pc) -> void {
  u32 rs = i >> 21 & 31, rt = i >> 16 & 31, rd = i >> 11 & 31, sa = i >> 6 & 31, f = i & 63;
  if(!rd) return;
  auto two = [&](u8 o) { read(rs); read(rt); op(o); write(rd); };
  switch(f) {
  case 0x00: case 0x02: case 0x03:
    if(known[rt]) return constant(rd, f == 0 ? value[rt] << sa : f == 2 ? value[rt] >> sa : (u32)((s32)value[rt] >> sa));
    read(rt); if(sa) i32(sa), op(f == 0 ? i32_shl : f == 2 ? i32_shr_u : i32_shr_s); return write(rd);
  case 0x04: case 0x06: case 0x07: read(rt); read(rs); op(f == 4 ? i32_shl : f == 6 ? i32_shr_u : i32_shr_s); return write(rd);
  case 0x20: case 0x21:
    if(known[rs] && known[rt]) return constant(rd, value[rs] + value[rt]);
    if(!rs || !rt) { read(rs | rt); return write(rd); }
    return two(i32_add);
  case 0x22: case 0x23: return two(i32_sub);
  case 0x24: return two(i32_and);
  case 0x25: if(!rs || !rt) { if(known[rs | rt]) return constant(rd, value[rs | rt]); read(rs | rt); return write(rd); } return two(i32_or);
  case 0x26: return two(i32_xor);
  case 0x27: read(rs); read(rt); op(i32_or); i32(-1); op(i32_xor); return write(rd);
  case 0x2a: return two(i32_lt_s);
  case 0x2b: return two(i32_lt_u);
  }
  //reserved
  read(rs); read(rs); op(i32_shr_u); write(rd);
}

// Leaves the condition of a branch on the stack, or returns 0 or 1 if it is known.
auto RspWriter::condition(u32 i, u32 pc) -> s32 {
  u32 rs = i >> 21 & 31, rt = i >> 16 & 31;
  switch(i >> 26) {
  case 0x04: case 0x05: {
    bool equal = i >> 26 == 4;
    if(rs == rt) return equal;
    if(!rs || !rt) { read(rs | rt); if(equal) op(i32_eqz); else i32(0), op(i32_ne); return -1; }
    read(rs); read(rt); op(equal ? i32_eq : i32_ne); return -1;
  }
  case 0x06: read(rs); i32(0); op(i32_le_s); return -1;
  case 0x07: read(rs); i32(0); op(i32_gt_s); return -1;
  }
  if((rt & 15) > 1) return 0;  //reserved
  read(rs); i32(0); op(rt & 1 ? i32_ge_s : i32_lt_s); set(taken);
  if(rt & 16) constant(31, pc + 8 & 0xfff);
  get(taken); return -1;
}

// The registers of the control unit: transfers, status, and the commands for the RDP.
auto RspWriter::control(const Op& o, const Block& block) -> void {
  u32 i = o.instruction, rs = i >> 21 & 31, rt = i >> 16 & 31, index = i >> 11 & 15;
  if(rs == 0) {
    if(index == 5 || index == 6) {  //transfers: is one waiting, or running?
      if(!rt) return;
      auto& s = index == 5 ? rsp.dma.full : rsp.dma.busy;
      i32(0); memory(i32_load8_u, place(s.read)); i32(0); memory(i32_load8_u, place(s.write)); op(i32_or); return write(rt);
    }
    if(index == 10) { if(rt) i32(0), memory(i32_load, place(rdp.command.current)), write(rt); return; }
    i32(index | o.before << 8); get(Left); call(ReadControl); if(rt) write(rt); else op(drop_);
    return;
  }
  if(rs == 4) {
    //where a transfer is to go
    static_assert(sizeof(rsp.dma.pending.pbusAddress) == 2 && sizeof(rsp.dma.pending.pbusRegion) == 1 && sizeof(rsp.dma.pending.dramAddress) == 4);
    if(index == 0) {
      i32(0); read(rt); i32(0xff8); op(i32_and); memory(i32_store16, place(rsp.dma.pending.pbusAddress));
      i32(0); read(rt); i32(12); op(i32_shr_u); i32(1); op(i32_and); return memory(i32_store8, place(rsp.dma.pending.pbusRegion));
    }
    if(index == 1) { i32(0); read(rt); i32(0xfffff8); op(i32_and); return memory(i32_store, place(rsp.dma.pending.dramAddress)); }
    //a transfer remembers where it was started
    if((index == 2 || index == 3) && dirty[31]) storeScalarRegister(31);
    i32(index | o.before << 8); read(rt); get(Left); call(WriteControl); return set(Left);
  }
  if(rs < 16) return;
  auto info = rsp.decoderEXECUTE(i);  //ares' own instructions
  any(i, info.r.use, info.r.def);
}

auto RspWriter::instruction(const Op& o, const Block& block, u64 live) -> void {
  u32 i = o.instruction, rs = i >> 21 & 31, rt = i >> 16 & 31; s32 imm = s16(i);
  switch(i >> 26) {
  case 0x00: return special(i, o.address);
  case 0x08: case 0x09:
    if(!rt) return;
    if(known[rs]) return constant(rt, value[rs] + imm);
    read(rs); if(imm) i32(imm), op(i32_add); return write(rt);
  case 0x0a: case 0x0b: if(!rt) return; read(rs); i32(imm); op(i >> 26 == 0x0a ? i32_lt_s : i32_lt_u); return write(rt);
  case 0x0c: if(!rt) return; if(known[rs]) return constant(rt, value[rs] & (u16)imm); read(rs); i32((u16)imm); op(i32_and); return write(rt);
  case 0x0d: if(!rt) return; if(known[rs]) return constant(rt, value[rs] | (u16)imm); read(rs); if(imm) i32((u16)imm), op(i32_or); return write(rt);
  case 0x0e: if(!rt) return; if(known[rs]) return constant(rt, value[rs] ^ (u16)imm); read(rs); if(imm) i32((u16)imm), op(i32_xor); return write(rt);
  case 0x0f: return constant(rt, i << 16);
  case 0x10: return control(o, block);
  case 0x12: if(i >> 25 & 1) return compute(i, live); return move(i, live);
  case 0x20: case 0x21: case 0x23: case 0x24: case 0x25: case 0x27: return loadScalar(i);
  case 0x28: case 0x29: case 0x2b: return storeScalar(i);
  case 0x32: if(effects(i).writes & live) loadVector(i); return;
  case 0x3a: return storeVector(i);
  }
}

// ---- from block to block ----

//The RSP has stopped, or may have.
auto RspWriter::halt(const Op& o) -> void {
  i32(0); i32(o.address + 4 & 0xffc); memory(i32_store, place(rsp.ipu.pc));
  get(Left); i32(o.after); op(i32_sub); set(Left);
  flush(); i32(self << R::ExitBits | R::Halt); set(code); to(br, leave);
}

//On to block v, which is part of this function. `tail` tells that its code may follow right here.
auto RspWriter::jump(u32 v, bool tail) -> void {
  for(u32 n = regions.size(); n--;) {
    auto& region = *regions[n];
    if(v < region.first || v > region.last) continue;
    u32 to = 0; while(region.items[to].last < v) to++;
    if(to > region.current) {
      auto& item = region.items[to];
      if(v != item.first) i32(v + 1), set(Entry);
      else if(tail && v == self + 1) return;
      return this->to(br, item.label);
    }
    if(v != region.first || !n) i32(v + 1), set(Entry);
    return this->to(br, region.label);
  }
}

//Time may be up: the clocks that are left are on the stack.
auto RspWriter::check() -> void {
  i32(0); op(i32_le_s); rarely(if_); op(Void); open.push_back(0);
  get(Left); call(More); tee(Left); op(i32_eqz); rarelyTo(leave); end();
}

//The block at work is over: on to the next one, unless time is up or the way there isn't known.
auto RspWriter::go(const Block& block, u32 exit, bool tail) -> void {
  i32(self << R::ExitBits | exit); set(code);
  get(Left); i32(block.clocks + (exit == R::Taken ? BranchClocks : 0)); op(i32_sub);
  if(exit == R::Taken && block.kind == End::Register) {
    tee(Left);
    if(block.stops) { op(drop_); return to(br, leave); }
    check();
    get(target); memory(i32_load, place(function.tables[block.table][0])); tee(two); op(i32_eqz); rarelyTo(leave);
    get(Left); get(two); i32(16); op(i32_shr_s); op(i32_sub); set(Left);
    get(two); i32(0xffff); op(i32_and); set(Entry); return to(br, regions[0]->label);
  }
  auto& link = block.links[exit];
  auto known = link.block && !block.stops ? places.find(link.block) : places.end();
  if(known == places.end()) { set(Left); return to(br, leave); }
  tee(Left); check();
  if(link.extra) get(Left), i32(link.extra), op(i32_sub), set(Left);
  jump(known->second, tail);
}

auto RspWriter::segment(u32 n) -> void {
  auto& block = *blocks[self = n]; auto& ops = block.ops;
  forget();
  if(nested) i32(0), set(Entry);
  //what is needed later on: whatever the function may leave behind, but not what is replaced before
  std::vector<u64> live(ops.size()); u64 needed = Everything; bool mayHalt = false;
  for(u32 k = ops.size(); k--;) {
    if(ops[k].flags & Op::Never) continue;
    u32 i = ops[k].instruction; auto e = effects(i);
    if(ops[k].flags & Op::Last) for(u32 m = k;; m--) { if(rsp.decoderEXECUTE(ops[m].instruction).mayHalt()) needed = Everything; if(!m || ops[m - 1].flags & Op::Last) break; }
    live[k] = needed;
    bool always = i >> 26 != 0x12 || !(i >> 25 & 1) || divides(i & 63);
    if(e.writes & needed || always) needed = needed & ~e.writes | e.reads;
  }
  s32 sure = -1;
  for(u32 k = 0; k < ops.size(); k++) {
    auto& o = ops[k]; u32 i = o.instruction; count++;
    auto info = rsp.decoderEXECUTE(i);
    mayHalt |= info.mayHalt();
    if(!info.branch()) instruction(o, block, live[k]);
    else {
      if(i >> 26 == 0) {
        if((i & 63) == 0x0d) { any(i, 0, 0); return halt(o); }
        read(i >> 21 & 31); i32(0xffc); op(i32_and); set(target);
        i32(0); get(target); memory(i32_store, place(rsp.recompiler.target));
        if(i & 1) constant(i >> 11 & 31, o.address + 8 & 0xfff);
        sure = 1;
      } else if(i >> 26 < 4 && i >> 26 > 1) {
        if(i >> 26 == 3) constant(31, o.address + 8 & 0xfff);
        sure = 1;
      } else {
        sure = condition(i, o.address);
        if(sure < 0) set(taken);
      }
    }
    if(o.flags & Op::Last) {
      if(mayHalt && !(o.flags & Op::Delay)) { i32(0); memory(i32_load8_u, place(rsp.status.halted)); rarely(if_); op(Void); open.push_back(0); halt(o); end(); }
      mayHalt = false;
    }
  }
  flush();
  if(block.kind == End::Next) return go(block, R::Next, true);
  if(sure == 1) return go(block, R::Taken, true);
  if(sure == 0) return go(block, R::Next, true);
  get(taken); op(if_); op(Void); open.push_back(0); go(block, R::Taken, false); end();
  go(block, R::Next, true);
}

// Blocks first to last, in a loop. They follow each other in the order of their addresses, so that nearly every jump
// leads forward, out of a WebAssembly block that ends where its target starts, or back to the start of a loop. A loop
// can still be entered anywhere: `Entry` then says where.
auto RspWriter::region(u32 first, u32 last, bool root) -> void {
  Region region{first, last}; auto& items = region.items;
  for(u32 n = first; n <= last;) {
    Item item{n, n, false};
    for(auto& loop : loops) if(loop.first == n && (n != first || root)) item.last = loop.last, item.loop = true;
    items.push_back(item); n = item.last + 1;
  }
  regions.push_back(&region);
  region.label = begin(loop_);
  for(u32 k = items.size(); k--;) items[k].label = begin(block_);
  if(!root) get(Entry), op(i32_eqz), to(br_if, items[0].label);
  if(root ? blocks.size() > 1 : true) {
    get(Entry); if(!root) i32(first + 1), op(i32_sub);
    op(br_table); leb(b, last - first + (root ? 1 : 0)); if(root) leb(b, depth(items[0].label));
    for(auto& item : items) for(u32 n = item.first; n <= item.last; n++) leb(b, depth(item.label));
  }
  for(region.current = 0; region.current < items.size(); region.current++) {
    auto item = items[region.current];
    end();
    if(item.loop) this->region(item.first, item.last, false); else segment(item.first);
  }
  end();
  regions.pop_back();
}

auto RspWriter::write() -> Code {
  //jumps back make loops; those that overlap are made to lie within each other
  std::map<u32, u32> ends;
  for(u32 n = 0; n < blocks.size(); n++) for(auto& link : blocks[n]->links) {
    if(!link.block || blocks[n]->stops) continue;
    auto to = places.find(link.block); if(to != places.end() && to->second <= n) { auto& end = ends[to->second]; end = max(end, n); }
  }
  for(bool changed = true; changed;) {
    changed = false;
    for(auto& [a, b] : ends) for(auto& [c, d] : ends) if(a < c && c <= b && b < d) b = d, changed = true;
  }
  for(auto& [first, last] : ends) loops.push_back({first, last});
  nested = !loops.empty();
  std::vector<RSP::Pipeline::Key> keys;
  for(auto block : blocks) if(block->kind == End::Register) {
    u32 k = 0; while(k < keys.size() && !(keys[k] == block->end)) k++;
    if(k == keys.size()) keys.push_back(block->end), function.tables.push_back(std::vector<u32>(1024));
    block->table = k;
  }

  leave = begin(block_);
  region(0, blocks.size() - 1, true);
  end();
  i32(0); get(Left); memory(i32_store, place(rsp.recompiler.left));
  get(code); op(end_);
  return assemble(locals, b, hints);
}

//what generated code calls
auto rspAny(u32 i) -> void { rspOne(i); }
auto rspLoadAround(u32 i, u32 address) -> u32 {
  auto& dmem = rsp.dmem;
  switch(i >> 26 & 7) {
  case 1: return s16(dmem.readUnaligned<Half>(address));
  case 5: return u16(dmem.readUnaligned<Half>(address));
  }
  return dmem.readUnaligned<Word>(address);
}
auto rspStoreAround(u32 i, u32 address, u32 value) -> void {
  if((i >> 26 & 3) == 1) rsp.dmem.writeUnaligned<Half>(address, value); else rsp.dmem.writeUnaligned<Word>(address, value);
}
auto rspRead(u32 what, s32 left) -> u32 { return rsp.recompiler.readControl(what & 255, what >> 8, left); }
auto rspHighOut() -> void { rsp.recompiler.highOut(); }
auto rspHighIn() -> void { rsp.recompiler.highIn(); }
auto rspMore(s32 left) -> s32 { return rsp.recompiler.more(left); }
auto rspWrite(u32 what, u32 value, s32 left) -> s32 { return rsp.recompiler.writeControl(what & 255, what >> 8, value, left); }
//VRCP, VRCPL, VRSQ and VRSQL, but for the registers
auto rspDivide(u32 f, u32 element) -> u32 {
  auto& v = rsp.vpu; bool isLong = f & 1, isRoot = f & 4;
  s32 result, input = isLong && v.divdp ? v.divin << 16 | element : (s32)(s16)element, mask = input >> 31, data = input ^ mask;
  if(input > -32768) data -= mask;
  if(data == 0) result = 0x7fff'ffff;
  else if(input == -32768) result = 0xffff'0000;
  else {
    u32 shift = __builtin_clz(data), index = (u64(data) << shift & 0x7fc0'0000) >> 22;
    result = (0x10000 | (isRoot ? rsp.inverseSquareRoots[index & 0x1fe | shift & 1] : rsp.reciprocals[index])) << 14;
    result = result >> (isRoot ? 31 - shift >> 1 : 31 - shift) ^ mask;
  }
  v.divdp = 0; v.divout = result >> 16;
  return result & 0xffff;
}

}

//Makes one function of the blocks that have run and are not translated yet, or of all that have run.
auto RSP::Recompiler::translate(Program& program, bool everything) -> void {
  auto function = std::make_unique<Function>();
  u32 size = 0;
  for(auto& block : program.blocks) {
    if(block->odd || !block->runs || block->function && !everything) continue;
    function->blocks.push_back(block.get()); size += block->ops.size();
  }
  if(function->blocks.empty()) return;
  if(everything) {
    std::vector<u32> slots;
    for(auto& old : program.functions) slots.push_back(old->slot), codeBytes -= old->bytes;
    translate_drop(slots.data(), slots.size()); spare.insert(spare.end(), slots.begin(), slots.end());
    program.functions.clear();
  }
  std::ranges::stable_sort(function->blocks, [](auto a, auto b) { return a->address < b->address; });

  RspWriter writer(*function);
  auto code = writer.write();
  static const Bytes types = {6, 0x60, 2, I32, I32, 1, I32, 0x60, 1, I32, 0, 0x60, 3, I32, I32, I32, 0, 0x60, 3, I32, I32, I32, 1, I32, 0x60, 1, I32, 1, I32, 0x60, 0, 0};
  static const Bytes imports = {1, 5, 5, 0, 2, 0, 3, 0, 4};
  static const u32 helpers[Imports] = {number(rspAny), number(rspHighOut), number(rspHighIn), number(rspLoadAround), number(rspStoreAround), number(rspRead), number(rspWrite), number(rspDivide), number(rspMore)};
  auto made = module(types, imports, {code});
  if(!spare.empty()) function->slot = spare.back(), spare.pop_back();
  translate_install(made.data(), made.size(), &function->slot, 1, helpers, Imports);
  function->bytes = made.size(); codeBytes += made.size();
  translatedRsp[0] += function->blocks.size(); translatedRsp[1] += made.size(); translatedRsp[2]++; translatedRsp[3] += writer.count;
  for(u32 n = 0; n < function->blocks.size(); n++) function->blocks[n]->function = function.get(), function->blocks[n]->entry = n;
  program.functions.push_back(std::move(function));
}

// For tests: runs a program from a random state and leaves all that is there afterwards in `out`, 256 words. `way` is 0
// for interpreted and 1 for translated, which must agree in everything, or 2 for ares' own interpreter, which stops at
// any instruction and not only between blocks when time is up.
extern "C" __attribute__((used, visibility("default"))) void web_trial_rsp(const u32* code, u32 count, u32 seed, u32 way, u32* out) {
  auto& recompiler = rsp.recompiler; auto& v = rsp.vpu;
  auto random = [&]() -> u32 { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
  auto element = [&]() -> u16 {
    static const u16 special[] = {0, 1, 0xffff, 0x7fff, 0x8000, 0x8001, 0x0100, 0xff00};
    return random() % 3 ? random() : special[random() % 8];
  };
  auto mask = [&](RSP::r128& r) { for(u32 n : range(8)) r.u16(n) = random() & 1 ? 0xffff : 0; };
  recompiler.forget(); recompiler.threshold = 0;
  u32 start = seed;
  for(u32 pass : range(2)) {
    seed = start;
    rsp.pipeline = {}; rsp.dma = {}; rsp.status.broken = 0; rsp.status.semaphore = 0; rsp.status.interruptOnBreak = 0;
    rsp.ipu.pc = 0; rsp.branch.setPc(0);
    for(u32 n : range(1024)) ((u32*)rsp.dmem.data)[n] = random(), rsp.imem.write<Word>(n * 4, n < count ? code[n] : 0);
    for(u32 n : range(31)) rsp.ipu.r[n + 1].u32 = random() % 4 ? random() & 0xfff & ~(random() % 3 ? 15 : 0) : random();
    for(auto& r : v.r) for(u32 n : range(8)) r.u16(n) = element();
    for(auto r : {&v.acch, &v.accm, &v.accl}) for(u32 n : range(8)) r->u16(n) = element();
    if(random() & 1) for(u32 n : range(8)) v.acch.u16(n) = v.accm.s16(n) >> 15;
    for(auto r : {&v.vcoh, &v.vcol, &v.vcch, &v.vccl, &v.vce}) mask(*r);
    v.divin = random(); v.divout = random(); v.divdp = random() & 1;
    rsp.status.halted = 0; rsp.clock = -(s64)(30 + random() % 3000);
    recompiler.reset();
    if(pass && way == 1 && recompiler.programs[0].blocks.size()) recompiler.translate(recompiler.programs[0], true);
    while(rsp.clock < 0 && !rsp.status.halted) {
      if(way < 2 && !rsp.branch.state) { recompiler.run(); continue; }
      auto clock = rsp.clock; if(!rsp.branch.state) rsp.branch.nextpc = u12(rsp.ipu.pc + 4);
      rsp.instruction(); rsp.dmaStep(rsp.clock - clock);
    }
  }
  for(u32 n : range(256)) out[n] = 0;
  for(u32 n : range(32)) out[n] = rsp.ipu.r[n].u32;
  std::memcpy(out + 32, &v.r[0], 40 * 16);
  out[192] = (u16)v.divin; out[193] = (u16)v.divout; out[194] = v.divdp;
  out[195] = rsp.clock; out[196] = rsp.ipu.pc; out[197] = rsp.branch.pc; out[198] = rsp.branch.state; out[199] = rsp.status.halted;
  auto key = rsp.pipeline.key(); std::memcpy(out + 200, &key, 32); out[208] = rsp.pipeline.clocks;
  out[209] = rsp.dma.busy.any(); out[210] = rsp.dma.clock; out[211] = rsp.dma.full.any();
  u32 h = 1; for(u32 n : range(1024)) h = (h ^ ((u32*)rsp.dmem.data)[n]) * 16777619, h ^= h >> 13; out[212] = h;
}

//A transfer in one go, if nothing about it is unusual. Returns whether that was so.
auto RSP::quickTransfer() -> bool {
  u32 size = (dma.current.length & ~7) + 8, from = dma.current.dramAddress, at = dma.current.pbusAddress;
  if(!rdram.mapIdentity || system.homebrewMode || from + size > rdram.ram.size || at + size > 4096 || dma.busy.write && dma.current.pbusRegion) return false;
  static const v128 swap = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
  using Ram = RDRAM::Writable;
  u8* ram = rdram.ram.data + from;
  if(dma.busy.read) {
    for(u32 a = from & ~(Ram::PageSize - 1); a < from + size; a += Ram::PageSize) Ram::touchRead(a);
    if(dma.current.pbusRegion) std::memcpy(imem.data + at, ram, size);
    else {
      u8* to = dmem.data + at; u32 n = 0;
      for(; n + 16 <= size; n += 16) _mm_storeu_si128((v128*)(to + n), _mm_shuffle_epi8(_mm_loadu_si128((const v128*)(ram + n)), swap));
      if(n < size) _mm_storel_epi64((v128*)(to + n), _mm_shuffle_epi8(_mm_loadl_epi64((const v128*)(ram + n)), swap));
    }
  }
  if(dma.busy.write) {
    for(u32 a = from & ~(Ram::PageSize - 1); a < from + size; a += Ram::PageSize) Ram::touchWrite(a);
    u8* data = dmem.data + at; u32 n = 0;
    for(; n + 16 <= size; n += 16) {
      auto v = _mm_shuffle_epi8(_mm_loadu_si128((const v128*)(data + n)), swap);
      _mm_storeu_si128((v128*)(ram + n), v); rdram.hidden.updateWords4(from + n, (const u32*)(ram + n));
    }
    for(; n < size; n += 4) { u32 v = dmem.read<Word>(at + n); *(u32*)(ram + n) = v; rdram.hidden.update<Word>(from + n, v); }
  }
  dma.current.dramAddress += size; dma.current.pbusAddress += size;
  return true;
}

