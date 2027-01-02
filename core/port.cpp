// Browser front end for the ares Nintendo 64 core.
#include <n64/n64.hpp>
#include <emscripten.h>
extern "C" int pthread_setname_np(pthread_t, const char*) { return 0; }
#define API extern "C" EMSCRIPTEN_KEEPALIVE

namespace ares::Nintendo64 { u32 webPad[4]; u32 webRumble; }
using namespace ares; using namespace ares::Nintendo64;

struct Cart { static auto ipl2checksum(u32 seed, std::span<const u8> rom) -> u64; static auto cic_detect(std::span<const u8> ipl3) -> string; static auto analyze(std::vector<u8>& data) -> string; };
static auto operator+=(string& l, const string& r) -> string& { l.append(r); return l; }
#define Nintendo64 Cart
#include "cart.inc"
#undef Nintendo64

struct WebPlatform : ares::Platform {
  std::shared_ptr<vfs::directory> system = std::make_shared<vfs::directory>(), game, pad[4];
  auto pak(Node::Object node) -> std::shared_ptr<vfs::directory> override {
    if(node->name() == "Nintendo 64") return system;
    if(node->name() == "Nintendo 64 Cartridge") return game;
    if(node->name() == "Gamepad" || node->name() == "Controller Pak") { for(u32 n : range(4)) if(auto p = ares::Node::parent(node)) if(p->name() == string{"Controller Port ", n + 1}) return pad[n]; return pad[0]; }
    return {};
  }
  auto status(string_view m) -> void override { printf("[ares] %s\n", string{m}.data()); }
  auto audio(Node::Audio::Stream stream) -> void override;
};
static WebPlatform web; ares::Node::System root; static string title;
static float audioRing[2 * 8192]; static u32 audioCount; static bool audioMuted;
auto WebPlatform::audio(Node::Audio::Stream stream) -> void {
  while(stream->pending()) { f64 s[2]; stream->read(s); if(!audioMuted && audioCount < 8192) { audioRing[audioCount * 2] = s[0]; audioRing[audioCount * 2 + 1] = s[1]; audioCount++; } }
}

API u8* web_alloc(u32 size) { return (u8*)malloc(size); }
API void web_free(u8* p) { free(p); }
API u32* web_pads() { return webPad; }
API u32 web_rumble() { return webRumble; }
API float* web_audio() { return audioRing; }
API u32 web_audio_count() { u32 n = audioCount; audioCount = 0; return n; }
API u32 web_audio_mark() { return audioCount; }
API void web_audio_rewind(u32 mark) { audioCount = mark; }  //when a field is run again
API void web_audio_mute(bool m) { audioMuted = m; }
API u8* web_rdram() { return rdram.ram.data; }
API u32 web_rdram_size() { return rdram.ram.size; }
API u32 web_pc() { return cpu.ipu.pc; }
API const char* web_title() { return title.data(); }
API u32 web_register(u32 n) { return cpu.ipu.r[n & 31].u32; }  // for tests

// What homebrew prints for a debugger is kept once somebody listens, up to 1 MB. web_said() hands it over.
static std::string said, given; static bool listens;
namespace ares::Nintendo64 { auto webSay(char c) -> void { if(listens && c && said.size() < 1 << 20) said.push_back(c); } }
API void web_listen(bool on) { listens = on; said = given = {}; }
API const char* web_said() { given = std::move(said); said = {}; return given.c_str(); }

static auto bootWithoutFirmware() -> void {
  // The console's boot chips (PIF and CIC) hand over to the cartridge's own loader. Their work is recreated here,
  // so no boot ROM image is needed: seeds are exchanged, the loader is copied to DMEM and registers get their documented values.
  pif.bootHLE();
  u32 seed = pif.intram.osInfo[1];
  auto& r = cpu.ipu.r;
  bool pal = Region::PAL();
  for(u32 a = 0; a < 0x1000; a += 4) rsp.dmem.write<Word>(a, cartridge.rom.read<Word>(a));
  static const u32 imem[] = {0x3c0dbfc0, 0x8da807fc, 0x25ad07c0, 0x31080080, 0x5500fffc, 0x3c0dbfc0, 0x8da80024, 0x3c0bb000};
  for(u32 n = 0; n < 8; n++) rsp.imem.write<Word>(n * 4, imem[n]);
  auto set = [&](u32 n, u64 v) { r[n].u64 = v; };
  set(1, 1); set(2, 0x0ebda536); set(3, 0x0ebda536); set(4, 0xa536); set(5, 0xffffffffc0f1d859); set(6, 0xffffffffa4001f0c); set(7, 0xffffffffa4001f08);
  set(8, 0xc0); set(10, 0x40); set(11, 0xffffffffa4000040); set(12, 0xffffffffed10d0b3); set(13, 0x1402a4cc); set(14, 0x2de108ea); set(15, 0x3103e121);
  set(19, 0); set(20, pal ? 0 : 1); set(21, 0); set(22, seed); set(23, 0); set(25, 0xffffffff9debb54f); set(29, 0xffffffffa4001ff0); set(31, pal ? 0xffffffffa4001554 : 0xffffffffa4001550);
  u32 h = cartridge.rom.read<Word>(0); Thread t; t.clock = 0;
  bus.write<Word>(0x04600014, h & 255, t, RBusDevice::ARES_JIT); bus.write<Word>(0x04600018, h >> 8 & 255, t, RBusDevice::ARES_JIT);
  bus.write<Word>(0x0460001c, h >> 16 & 15, t, RBusDevice::ARES_JIT); bus.write<Word>(0x04600020, h >> 20 & 3, t, RBusDevice::ARES_JIT);
  auto& cause = cpu.scc.cause; cause.exceptionCode = 31; cause.coprocessorError = 3; cause.branchDelay = 1;  // as after power-on
  cpu.setControlRegister(12, 0x34000000); cpu.setControlRegister(16, 0x0006e463);  // the boot ROM starts with these two
  pi.io.readLength = 0x7f;  // what a console shows before the first transfer
  cpu.pipeline.setPc(0xffffffffa4000040ull);
}

// The cartridge image, handed over without a spare copy: it can be 64 MiB.
struct RomFile : vfs::file {
  std::vector<u8> bytes; u64 position = 0;
  RomFile(std::vector<u8>&& b) : bytes(std::move(b)) {}
  auto data() const -> const u8* override { return bytes.data(); }
  auto data() -> u8* override { return bytes.data(); }
  auto size() const -> u64 override { return bytes.size(); }
  auto offset() const -> u64 override { return position; }
  auto resize(u64) -> bool override { return false; }
  auto seek(s64 offset, vfs::index mode = vfs::index::absolute) -> void override { position = mode == vfs::index::absolute ? offset : position + offset; }
  auto read() -> u8 override { return position < bytes.size() ? bytes[position++] : 0; }
  auto write(u8) -> void override {}
};
static std::vector<u8> romBytes; static string manifest; static VFS::Pak padPak[4]; static Markup::Node document;
API u8* web_rom(u32 size) { romBytes = {}; romBytes.resize(size + 3 & ~3); return romBytes.data(); }

// Plugs a controller in (0 nothing, 1 what the game likes, 2 Controller Pak, 3 Rumble Pak, 4 no accessory) or out.
static u32 portKind[4];
API void web_port(u32 id, u32 kind) {
  if(!root || id > 3 || portKind[id] == kind) return;
  auto port = root->find<Node::Port>({"Controller Port ", 1 + id}); if(!port) return;
  if(portKind[id]) { root->save(); port->disconnect(); }
  portKind[id] = kind; if(!kind) return;
  auto peripheral = port->allocate("Gamepad"); port->connect();
  if(auto slot = peripheral->find<Node::Port>("Pak")) {
    bool pak = kind == 2, rumble = kind == 3;
    if(kind == 1) { pak = (bool)document[{"game/controllers/port", id + 1, "/cpak"}]; rumble = !pak && (bool)document[{"game/controllers/port", id + 1, "/rpak"}]; }
    if(pak) slot->allocate("Controller Pak"), slot->connect(); else if(rumble) slot->allocate("Rumble Pak"), slot->connect();
  }
}
API u32 web_port_kind(u32 id) { return portKind[id & 3]; }
// What the game database says: bit 0 Controller Pak, bit 1 Rumble Pak, bit 2 PAL, bit 3 found in the database.
API u32 web_game_info() { return (bool)document["game/controllers/port1/cpak"] | (bool)document["game/controllers/port1/rpak"] << 1 | document["game/region"].string().beginsWith("PAL") << 2; }
API const char* web_game_id() { static string id; id = document["game/id"].string(); return id.data(); }

// Loads the cartridge in web_rom(). Returns 0 on success.
API int web_load(u32 region, u32 expansion) {
  platform = &web; auto rom = std::move(romBytes); romBytes = {}; if(rom.size() < 0x1000) return 1;
  if(root) { root->unload(); root.reset(); }
  ares::Nintendo64::cpu.recompiler.forget(); ares::Nintendo64::rsp.recompiler.forget();
  manifest = Cart::analyze(rom); if(!manifest) return 1;
  document = BML::unserialize(manifest); if(!document) return 2;
  title = {}; for(u32 n = 0x20; n < 0x34; n++) title.append((char)(rom[n] >= 32 && rom[n] < 127 ? rom[n] : ' '));
  web.game = std::make_shared<vfs::directory>(); auto& pak = web.game;
  pak->setAttribute("id", document["game/id"].string()); pak->setAttribute("title", title); pak->setAttribute("region", document["game/region"].string());
  pak->setAttribute("cic", document["game/board/cic"].string()); pak->setAttribute("dd", false);
  auto romFile = std::make_shared<RomFile>(std::move(rom)); pak->append("program.rom", std::static_pointer_cast<vfs::node>(romFile));
  auto save = [&](string query, string name) { if(auto node = document[query]) pak->append(name, node["size"].natural()); };
  save("game/board/memory(type=RAM,content=Save)", "save.ram"); save("game/board/memory(type=EEPROM,content=Save)", "save.eeprom");
  save("game/board/memory(type=Flash,content=Save)", "save.flash"); save("game/board/memory(type=RTC,content=Save)", "save.rtc");
  if(auto node = document["game/board/memory(type=Flash,content=Save)"]) pak->setAttribute("flash/model", node["model"].string());
  option("Quality", "SD"); option("Supersampling", "false"); option("Enable GPU acceleration", "true"); option("Disable Video Interface Processing", "false"); option("Weave Deinterlacing", "true");
  option("Deterministic Entropy", "true"); option("Expansion Pak", expansion ? "true" : "false"); option("Controller Pak Banks", "32KiB (Default)");
  bool isPal = document["game/region"].string().beginsWith("PAL"); if(region) isPal = region == 2;
  if(!load(root, isPal ? "[Nintendo] Nintendo 64 (PAL)" : "[Nintendo] Nintendo 64 (NTSC)")) return 3;
  if(auto port = root->find<Node::Port>("Cartridge Slot")) { port->allocate(); port->connect(); }
  pak->remove(std::static_pointer_cast<vfs::node>(romFile)); romFile.reset();  // the core has its own copy by now
  for(u32 id : range(4)) { web.pad[id] = std::make_shared<vfs::directory>(); web.pad[id]->append("save.pak", 32_KiB); portKind[id] = 0; }
  web_port(0, 1);
  ai.stream->setResamplerFrequency(48000);
  return 0;
}
// After writing saves into web_save_data(), this makes the cartridge and controllers read them.
API void web_reload_saves() {
  u32 kinds[4]; for(u32 id : range(4)) kinds[id] = portKind[id];
  for(u32 id : range(4)) if(kinds[id]) { if(auto port = root->find<Node::Port>({"Controller Port ", 1 + id})) port->disconnect(); portKind[id] = 0; }
  using namespace ares::Nintendo64;
  if(auto fp = web.game->read("save.ram")) cartridge.ram.load(fp);
  if(auto fp = web.game->read("save.eeprom")) cartridge.eeprom.load(fp);
  if(auto fp = web.game->read("save.flash")) cartridge.flash.load(fp);
  if(web.game->read("save.rtc")) cartridge.rtc.load();
  for(u32 id : range(4)) if(kinds[id]) web_port(id, kinds[id]);
}
// Cartridge and Controller Pak saves are files in memory: index 0-3 cartridge kinds, 4-7 Controller Paks.
static auto saveFile(u32 n) -> std::shared_ptr<vfs::file> { static const char* names[] = {"save.ram", "save.eeprom", "save.flash", "save.rtc"}; if(n < 4) return web.game ? web.game->read(names[n]) : nullptr; return web.pad[n - 4] ? web.pad[n - 4]->read("save.pak") : nullptr; }
API u8* web_save_data(u32 n) { auto f = saveFile(n); return f ? f->data() : nullptr; }
API u32 web_save_size(u32 n) { auto f = saveFile(n); return f ? f->size() : 0; }
API void web_save_flush() { if(root) root->save(); }
alignas(16) u8 webHidden[4 * 1024 * 1024];  // the ninth RDRAM bits, two per halfword
API void web_power() {
  root->power(false); rdram.hidden.data = webHidden; memset(webHidden, 3, sizeof webHidden);
  #if defined(WEBGPU_RDP)
  vulkan.reset();
  #endif
  bootWithoutFirmware();
}
API u8* web_hidden() { return webHidden; }
API void web_sync() {  // brings RDRAM up to date with what the GPU drew
  #if defined(WEBGPU_RDP)
  vulkan.sync();
  #endif
}
#if defined(WEBGPU_RDP)
extern "C" void rdp_flush_web();
API void web_flush() { rdp_flush_web(); }  // hands all pending drawing to the GPU
API u8* web_page_owner() { return ares::Nintendo64::RDRAM::Writable::pageOwner; }
#endif
// The game that comes with Prong has a letter box at the end of its boot area: a mark, and a word that says whose picture it
// shall draw and for how many more fields nobody will see one (game/main.c). Returns whether this cartridge has it.
API u32 web_mail(u32 word) {
  auto& rom = ares::Nintendo64::cartridge.rom; if(rom.size < 0x1000 || *(u32*)&rom.data[0xff0] != 0x53574c31) return 0;
  *(u32*)&rom.data[0xff4] = word; return 1;
}
API void web_jit_reset() { using namespace ares::Nintendo64; cpu.recompiler.forget(); rsp.recompiler.forget(); }
API void web_direct(u32 way) { ares::Nintendo64::cpu.recompiler.direct = way; }  // before anything runs: 0 where functions may not jump to each other
API void web_idle(bool skip) { ares::Nintendo64::cpu.recompiler.skipIdle = skip; }  // for tests: idle loops are run or skipped
API void web_hot(u32 calculations) { ares::Nintendo64::cpu.recompiler.hot = calculations; }  // for tests: when a window is written in the full form, 0 for at once
API void web_threshold(u32 runs) { ares::Nintendo64::cpu.recompiler.threshold = ares::Nintendo64::rsp.recompiler.threshold = runs; }  // for tests: when a block is translated, 0 for never
// Translated code from one session to the next. web_code_save() leaves it at web_code_data(). web_code_load() takes it
// from there and leaves a module; the page has it compiled and reports each function with web_code_ready().
static std::vector<u8> codeBuffer; namespace ares::Nintendo64 { auto translateHelper(u32 n) -> u32; }
API u8* web_code_data(u32 size) { if(size) codeBuffer.resize(size); return codeBuffer.data(); }
API u32 web_code_save(u32 limit) { codeBuffer = ares::Nintendo64::cpu.recompiler.save(limit); return codeBuffer.size(); }
API u32 web_code_load() { codeBuffer = ares::Nintendo64::cpu.recompiler.load(codeBuffer.data(), codeBuffer.size()); return codeBuffer.size(); }
API u32 web_code_count() { return ares::Nintendo64::cpu.recompiler.arriving.size(); }
API bool web_code_ready(u32 number, u32 slot) { return ares::Nintendo64::cpu.recompiler.ready(number, slot); }
API void web_code_done() { ares::Nintendo64::cpu.recompiler.arrived(); codeBuffer = {}; }
API void web_code_free() { codeBuffer = {}; }
//Where the large parts of the two processors begin. What translated code uses all the time lies before that, and an ARM
//processor reaches the first 32 KB with a single instruction.
API u32 web_reach() { return (u32)(uintptr_t)&ares::Nintendo64::cpu.tlb; }
API u32 web_code_helper(u32 n) { return ares::Nintendo64::translateHelper(n); }
API bool web_code_unsaved() { return ares::Nintendo64::cpu.recompiler.unsaved; }
API void web_code_limit(u32 bytes, u32 instructions) { auto& r = ares::Nintendo64::cpu.recompiler; r.codeLimit = bytes; r.opLimit = instructions; }  // for tests
API void web_batch(u32 windows, u32 patience) { ares::Nintendo64::cpu.recompiler.batch = windows; ares::Nintendo64::cpu.recompiler.patience = patience; }  // for tests
API void web_recompiler(bool on) { option("Recompiler", on ? "true" : "false"); }
namespace ares::Nintendo64 { extern s64 webClock; }
API void web_clock(double seconds) { webClock = seconds; }  // local time, set by the page
API void web_run() { root->run(); ares::Nintendo64::cpu.recompiler.endField(); }
namespace ares::Nintendo64 { extern u32 translated[4], translatedRsp[4]; }
u32 webCount[4];
// What the core has done since it was started, for the page's report and for the tests. All of it wraps around.

API u32 web_stat(u32 n) {
  switch(n) {
  case 0: return ares::Nintendo64::translatedRsp[0] + ares::Nintendo64::translated[0];                    // blocks translated
  case 1: return ares::Nintendo64::translatedRsp[1] + ares::Nintendo64::translated[1];                      // bytes of WebAssembly made from them
  case 2: return ares::Nintendo64::rsp.recompiler.codeBytes;  // bytes of the RSP's code that are kept
  case 3: return ares::Nintendo64::cpu.recompiler.codeBytes;  // bytes of the CPU's code that are kept
  case 4: return webCount[0];                       // times the CPU handed back control
  case 5: return webCount[1];                       // changes of the RSP's program memory
  case 11: return ares::Nintendo64::cpu.recompiler.opCount;   // instructions of the console's in all known windows
  case 7: case 8: case 9: case 10: return ares::Nintendo64::translated[n - 7];  // of the CPU alone: blocks, bytes, modules, instructions
  case 12: case 13: case 14: case 15: return ares::Nintendo64::translatedRsp[n - 12];  // of the RSP alone: blocks, bytes, functions, instructions
  case 6: return webCount[2];                       // RSP blocks looked up the slow way
  case 16: return webCount[3];                      // times translated code of the CPU was started from outside
  }
  return 0;
}
API u32 web_vi(u32 n) { Thread t; t.clock = 0; return vi.readWord(0x04400000 + n * 4, t); }
API void web_debug() { for(auto& d : pi.devices) printf("device %p prio %d vt %x size %d\n", d.device, d.priority, *(u32*)d.device, (int)pi.devices.size()); printf("rom %p %u\n", cartridge.rom.data, cartridge.rom.size); }
