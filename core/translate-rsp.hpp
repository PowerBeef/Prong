// Part of struct RSP: how the programs of the RSP become WebAssembly. translate-rsp.cpp has the rest.
//
// What is in IMEM at one time is a program. Games switch between a few of them, so each keeps what is known about it. A
// program consists of blocks: the code from one address on, up to a branch and its delay slot. How long the first
// instructions of a block take depends on those before it, which is what a pipeline key stands for. Blocks are
// interpreted first. Those that have run together become one function, in which the registers are local variables and
// jumps lead straight to the next block. Which way a block runs never shows in what the console does.
struct Recompiler {
  RSP& self;
  Recompiler(RSP& self) : self(self) {}

  struct Program; struct Block;
  struct Op {
    enum : u8 {
      Delay = 1 << 0,  //in the delay slot of the branch before
      Last  = 1 << 1,  //the last one of those that are issued together
      Never = 1 << 2,  //behind BREAK
    };
    u32 instruction;
    u16 address;
    u16 before;        //clocks from the start of the block to here, and to the end of those issued together
    u16 after;
    u8  flags;
  };
  //How a block is left.
  enum Exit : u32 {
    Next  = 0,         //to the instruction behind it
    Taken = 1,         //the branch at its end is taken
    Halt  = 2,         //the RSP has stopped
    ExitBits = 2,
  };
  enum class End : u8 { Next, Jump, Branch, Register, Halt };
  //Where a block leads to. Blocks that differ in nothing but the time that their first instructions wait are the same
  //one, which `extra` makes up for.
  struct Link { Block* block = nullptr; s32 extra = 0; };
  struct Function {
    u32 slot = 0;                //in the function table
    u32 bytes = 0;
    std::vector<Block*> blocks;  //each can be entered, under its place in here
    std::vector<std::vector<u32>> tables;  //for jumps to a register: where in this function an address is
  };
  struct Block {
    std::vector<Op> ops;
    u32 address;
    u32 target = 0;              //of the branch at the end
    s32 clocks = 0;              //until the end, if the branch isn't taken
    Pipeline::Key end;           //what the pipeline looks like then
    End kind = End::Next;
    bool transfers = false;      //may start a transfer, which counts its clocks from the start of this very block
    bool stops = false;          //may halt at its very end
    bool odd = false;            //a branch in the delay slot of another: ares' own interpreter knows what to do
    u32 runs = 0;                //interpreted so far
    Function* function = nullptr;
    u32 entry = 0, table = 0;
    Link links[2];               //by Exit
  };
  struct Program {
    struct Entry { Link link; Pipeline::Key key; u32 next; };
    u64 hashcode = 0;
    u64 lastUsed = 0;            //0: never
    u32 first[1024];             //by address: index into entries plus one
    std::vector<Entry> entries;
    std::vector<std::unique_ptr<Block>> blocks;
    std::vector<std::unique_ptr<Function>> functions;
    alignas(16) u8 code[4096];   //what IMEM looks like
    Program* after[4] = {};      //which ones followed it, the last one first
    u32 leaps = 0, patience = 0; //times that one function led to another
  };

  auto reset() -> void { program = nullptr; }  //memory may hold anything now
  auto invalidate(u32, u32 = 1) -> void { program = nullptr; }
  auto forget() -> void;
  auto run() -> void;
  auto interpret(Block& block) -> u32;

  auto findProgram() -> void;
  auto lookup(u32 address, const Pipeline::Key& key) -> Link;
  auto plan(u32 address, const Pipeline::Key& key) -> std::unique_ptr<Block>;
  auto follow(Block& from, u32 exit) -> Link;
  auto arrive(const Block& from, u32 exit) -> void;
  auto translate(Program& program, bool everything) -> void;
  auto release(Program& program) -> void;
  static auto stalled(Pipeline::Key key, u32 target) -> Pipeline::Key;
  auto settle(s32 left) -> void;
  auto readControl(u32 index, u32 before, s32 left) -> u32;
  auto writeControl(u32 index, u32 before, u32 value, s32 left) -> s32;
  auto highIn() -> void;
  auto highOut() -> void;
  auto time() -> s32;
  auto more(s32 left) -> s32;

  bool enabled = false;
  u32 threshold = 16;            //runs of a block before its program is translated, 0 for never
  std::array<Program, 64>& programs = *new std::array<Program, 64>;
  Program* program = nullptr;    //of what is in IMEM now
  Program* recent = nullptr;     //the last one
  u64 programUses = 0;
  s32 budget = 0;                //clocks that were left when Thread::clock was up to date
  s32 left = 0;                  //when a function returned
  u32 target = 0;                //of a jump to a register
  alignas(16) u32 high[2][4];    //the accumulator's upper 32 bits, while a function runs
  u32 codeBytes = 0;
  std::vector<u32> spare;        //free places in the function table
} recompiler{*this};
