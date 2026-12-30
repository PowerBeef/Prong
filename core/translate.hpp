// Part of struct CPU: how the console's code becomes WebAssembly. translate.cpp has the rest.
//
// A window is the code from one address on, up to a jump that never returns, an instruction that changes how the
// processor works, or the end of the 4 KB page. A window can be entered at its start and at its entries: the targets of
// its own branches and the places its calls come back to. The code from one entry to the next is a block. Blocks are
// interpreted first. Those that run often become a function together; that never shows in what the console does.
//
// Functions have two forms. The short one calls the core for every calculation with decimals. A window that calculates
// and turns out to run very often is written once more, in the full form, with the calculations in place.
struct Recompiler {
  CPU& self;
  Recompiler(CPU& self) : self(self) {}

  enum : u32 {
    SectionShift = 12, SectionSize = 1 << SectionShift, SectionMask = SectionSize - 1, SectionWords = SectionSize / 4,
    LineShift = 5, SectionLines = SectionSize >> LineShift,
    RdramSize = 8_MiB, SectionCount = RdramSize >> SectionShift,
  };
  enum : u32 { Never = ~0u };

  // What the generated code relies on, besides the instructions themselves.
  enum Key : u32 {
    Float      = 1 << 0,  //the floating point unit is on
    Float64    = 1 << 1,  //it shows its 32 registers one by one
    Kernel     = 1 << 2,  //cached memory can be used directly
    NoLong     = 1 << 3,  //64-bit instructions are not allowed
    Reversed   = 1 << 4,  //reversed byte order
    Mapped     = 1 << 5,  //RDRAM has its usual addresses
  };

  struct Window; struct Block;
  struct Op {
    enum : u8 {
      Guard   = 1 << 0,  //the instruction cache is looked at first
      Delay   = 1 << 1,  //in the delay slot of a branch
      Check   = 1 << 2,  //... of a conditional one: if it isn't taken, time may be up
      Dynamic = 1 << 3,  //... of a jump to a register
      Endless = 1 << 4,  //jumps to itself
      Loose   = 1 << 5,  //may change what code means, so it isn't known which block follows
    };
    u32 instruction;
    u32 before;   //clocks from the start of the window to here, if everything takes the quick way
    s32 target;   //of the branch before, from the start of the window
    Block* link;  //where that led last time
    u16 block;    //the block that starts here or was running
    u8  cost;     //clocks if this takes the quick way
    u8  flags;
  };
  struct Block {
    Window* window = nullptr;
    Block* next = nullptr;       //another block at the same address
    u32 function = 0;            //in the function table
    u16 index = 0, entry = 0;    //first instruction; number of the entry within the function
    u32 runs = 0;                //interpreted so far
    bool entered = false;        //by a jump, or from another function
    bool idle = false;           //starts with a jump to itself: a game that has nothing to do until the next interrupt
    bool linked = false;
    auto execute(CPU& self) -> void { self.recompiler.run(this); }
  };
  struct Function {
    u32 slot = 0;              //in the function table, 0 while the browser compiles it
    std::vector<u16> entries;  //the blocks it can be entered at
    std::vector<u16> parts;    //all blocks in it
    std::vector<u8> body, hints;
  };
  struct Window {
    u64 vaddr;
    u32 address;
    u32 key;
    u32 used = 0;  //the last period in which it was looked up
    u32 age = 0;   //sessions since then, for one that was kept
    std::vector<Op> ops;
    std::vector<Block> blocks;
    std::vector<Function> functions;
    bool queued = false;
    bool plain = false;  //stays interpreted
    bool light = false;  //some of its functions calculate in the short form
    u32 rounds = 0;      //times it was written in the full one
    auto at(u32 n) -> Block* { auto& b = blocks[ops[n].block]; return b.index == n ? &b : nullptr; }
  };
  struct Section {
    Block* blocks[SectionWords];
    u8 lines[SectionLines];  //holds code that is in use
  };

  auto isRdramAddress(u32 address) const -> bool { return address < rdram.ram.size; }
  auto sectionIndex(u32 address) const -> u32 { return (address & RdramSize - 1) >> SectionShift; }

  //Which lines count as code depends on what was looked at so far, so leaving a block because of a write
  //must not become a point of synchronization: see CPU::instruction().
  auto leaveBlock() -> void {
    if(!(self.pipeline.state & Pipeline::EndBlock)) leftEarly = true;
    self.pipeline.state |= Pipeline::EndBlock;
  }
  auto changed(u32 index) -> void {
    if(!sectionDirty[index]) unlink(index);
    //the code of the running block may have changed
    if(activeSection == index) leaveBlock();
  }
  auto invalidateSection(u32 address) -> void { invalidateRange(address, 1); }
  auto invalidateRange(u32 address, u32 length) -> void {
    if(!length || address >= RdramSize) return;
    u32 last = min(address + length - 1, RdramSize - 1);
    for(u32 index = address >> SectionShift; index <= last >> SectionShift; index++) {
      auto section = sections[index].get();
      if(!section) continue;
      if(!sectionDirty[index]) {
        u32 from = index == address >> SectionShift ? (address & SectionMask) >> LineShift : 0;
        u32 to = index == last >> SectionShift ? (last & SectionMask) >> LineShift : SectionLines - 1;
        while(from <= to && !section->lines[from]) from++;
        if(from > to) continue;
      }
      changed(index);
    }
  }

  auto reset() -> void;
  auto unlink(u32 index) -> void;
  //Other code may be at an address that is looked up in the TLB.
  auto forgetPages() -> void {
    for(auto& page : pages) page.vaddr = 1;
    for(auto jump : mapped) if(isMapped(jump->address)) jump->clear();
    mapped.clear();
  }
  static auto isMapped(u32 vaddr) -> bool { return vaddr >> 30 != 2; }
  auto key() -> u32;
  auto block(u64 vaddr, u32 address) -> Block*;
  auto follow(u64 vaddr, const Window& from) -> Block*;
  auto blockSlow(u64 vaddr, u32 address, u32 key) -> Block*;
  auto section(u32 address) -> Section&;
  auto plan(u64 vaddr, u32 address, u32 key, const u32* words = nullptr) -> std::unique_ptr<Window>;
  static auto name(u64 vaddr, u32 address, u32 key) -> u64 { return vaddr ^ (u64)key << 32 ^ (u64)address << 20; }
  auto forget() -> void;
  auto detach() -> void;
  auto endField() -> void;
  auto release(Window& window) -> void;
  auto trim() -> void;
  auto save(u32 limit) -> std::vector<u8>;
  auto load(const u8* data, u32 size) -> std::vector<u8>;
  auto ready(u32 number, u32 slot) -> bool;
  auto arrived() -> void;
  auto run(Block* block) -> void;
  auto interpret(Window& window, u32 n) -> u32;
  auto execute(const Op& op) -> bool;
  auto fillLine(u32 n) -> void;
  auto assist(u32 n, u32 taken) -> u32;
  auto putBack(DataCache::Line& line) -> bool;
  auto bring(u64 vaddr, u32 low) -> u32;
  auto shortly(u32 n, u64 vaddr) -> u32;
  auto quickFloat(u32 instruction) -> bool;
  auto settleFloat() -> void;
  auto lookFloat() -> void { auto& csr = self.fpu.csr; self.fpu.easy = !csr.roundMode && !csr.enable.inexact() && csr.flag.inexact(); }
  auto want(Window* window) -> void;
  auto translateWanted() -> void;
  auto translate(const std::vector<Window*>& list, bool full) -> void;
  auto translateBusy() -> void;
  static auto warmth(const Window& window) -> u32&;
  static auto extraCost(u32 instruction) -> u32;

  bool enabled = false;
  bool callInstructionPrologue = false;
  bool leftEarly = false;
  bool onward = true;       //go from block to block without returning (off for tests)
  u32 direct = 1;           //functions jump to each other, which not every browser can take. If not, they call each other
  u32 deep = 48;            //calls within calls then
  bool skipIdle = true;     //the outcome is the same without it (for tests)
  u32 threshold = 16;       //runs of a block before it is translated
  u32 batch = 16;           //windows translated together, since every module has a price of its own
  u32 patience = 4096;      //instructions of theirs that may be interpreted meanwhile
  u32 waited = 0;
  u32 hot = 300000;         //calculations of a window in the short form until it is written in the full one. 0: at once
  u32 activeSection = Never;
  Window* active = nullptr;
  struct Quick { u64 vaddr = 1; u32 address = 0, key = 0; Block* block = nullptr; };
  std::array<Quick, 4096>& quick = *new std::array<Quick, 4096>;  //elsewhere, like all that is large: see cpu.cpp
  //Where functions find each other without coming back here. What is in this table can be entered as it is: whatever
  //takes that away, like a write to the code or a new entry in the TLB, removes it.
  struct Jump {
    u32 address, key, function, entry; Window* window; u32 section; s32 before; u32 padding = 0;
    //a key that no code has, since a game could jump to any address, even a wrong one
    auto clear() -> void { address = 1; key = Never; }
  };
  struct alignas(4096) Jumps : std::array<Jump, 4096> {};
  Jumps& jumps = *new Jumps{};
  std::vector<Jump*> mapped;
  struct Page { u64 vaddr = 1; u32 address = 0; u8 space = 0; } pages[64];  //where mapped code is
  u64 keyInputs[3] = {};
  u32 keyValue = 0, keyOther = ~0u;
  std::vector<std::unique_ptr<Section>> sections;
  std::vector<u8> sectionDirty;
  std::unordered_map<u64, std::vector<std::unique_ptr<Window>>> windows;
  std::vector<Window*> wanted, lights;  //to be translated, and those that have the short form
  //what all windows together take; beyond the limits, those that have not run for longest go
  u32 codeBytes = 0, codeLimit = 16_MiB, opCount = 0, opLimit = 1 << 20, period = 1, fields = 0;
  bool unsaved = false;
  std::vector<u32> spare;                         //free places in the function table
  std::vector<std::pair<Window*, u32>> arriving;  //functions from the last session that the browser still compiles
} recompiler{*this};
static constexpr u32 IdlePassClocks = (64 + 1) * 2;  //of a jump to itself and the empty delay slot
