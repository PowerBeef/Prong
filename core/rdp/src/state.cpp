// Save states and rollback.
//
// A save state is ares' own serialization plus what it leaves out (hidden RDRAM bits, the
// renderer's state, texture memory). Rollback needs something far quicker: the chips are plain
// memory and are copied as such, while RDRAM is logged copy-on-write. The first change to a
// 64 byte page in a frame saves its old contents, on the CPU or on the GPU, whichever side owned it.
#include <n64/n64.hpp>
#include "rdp.hpp"
#include "gpu.hpp"
#include "core.hpp"

#define API extern "C" __attribute__((used, visibility("default")))
extern u8 webHidden[];
extern ares::Node::System root;
extern "C" void web_port(unsigned id, unsigned kind);
extern "C" unsigned web_port_kind(unsigned id);

namespace ares::Nintendo64 {

using Page = RDRAM::Writable;
static constexpr u32 Depth = 12;            //frames kept
static constexpr u32 GpuLogBytes = 16_MiB;  //shared by all kept frames

struct Epoch {
  u32 frame = 0;
  bool usable = false;
  std::vector<u8> chips;
  std::vector<u32> cpuPages;  //page numbers, old contents follow in cpuData
  std::vector<u8> cpuData;
  std::vector<u32> claimed;   //pages the CPU took over in this frame, logged or not
  struct Range { u32 first, count, offset; };
  std::vector<Range> gpuPages;
  u32 gpuBytes = 0;
};
static Epoch epochs[Depth];
static bool logging = false;
static u32 current = 0, frameNumber = 0, gpuHead = 0;
static constexpr u32 S = RDRAM::Writable::PageSize, Bits = RDRAM::Writable::PageBits;
static u32 savedIn[(8_MiB >> Bits) + 1];  //frame in which a page was last logged, plus one

struct Blob { u8* data; u32 size; };
static std::vector<Blob> blobs;

static auto collect() -> void {
  blobs.clear();
  auto add = [](void* data, u32 size) { if(data && size) blobs.push_back({(u8*)data, size}); };
  auto around = [&](void* object, u32 size, void* hole, u32 holeSize) {
    u8* a = (u8*)object; u8* h = (u8*)hole;
    add(a, h - a); add(h + holeSize, a + size - (h + holeSize));
  };
  auto memory = [&](Memory::Writable& m) { add(m.data, m.size); };
  around(&cpu, sizeof(cpu), &cpu.recompiler, sizeof(cpu.recompiler));
  around(&rsp, sizeof(rsp), &rsp.recompiler, sizeof(rsp.recompiler));
  add(&rdp, sizeof(rdp)); add(&rdram, sizeof(rdram)); add(&mi, sizeof(mi)); add(&vi, sizeof(vi)); add(&ai, sizeof(ai));
  add(&pi, sizeof(pi)); add(&pif, sizeof(pif)); add(&ri, sizeof(ri)); add(&si, sizeof(si)); add(&cic, sizeof(cic));
  add(&cartridge, sizeof(cartridge)); add(&queue, sizeof(queue)); add(&random, sizeof(random));
  memory(rsp.dmem); memory(rsp.imem); memory(pif.ram);
  memory(cartridge.ram); memory(cartridge.eeprom); memory(cartridge.flash); memory(cartridge.rtc.ram);
  for(auto port : {&controllerPort1, &controllerPort2, &controllerPort3, &controllerPort4}) {
    if(auto pad = dynamic_cast<Gamepad*>(port->device.get())) { add(pad, sizeof(Gamepad)); memory(pad->ram); }
  }
  auto& g = *vulkan.implementation; auto& r = g.processor.renderer;
  add(&r.fb, sizeof(r.fb)); add(&r.constants, sizeof(r.constants)); add(r.tiles, sizeof(r.tiles)); add(&r.base_primitive_index, 4);
  add(&r.stream.scissor_state, sizeof(r.stream.scissor_state)); add(&r.stream.static_raster_state, sizeof(r.stream.static_raster_state)); add(&r.stream.depth_blend_state, sizeof(r.stream.depth_blend_state));
  add(&g.processor.scissor_state, sizeof(g.processor.scissor_state)); add(&g.processor.static_state, sizeof(g.processor.static_state));
  add(&g.processor.depth_blend, sizeof(g.processor.depth_blend)); add(&g.processor.texture_image, sizeof(g.processor.texture_image));
  add(&g.vi, sizeof(g.vi)); add(&g.queueSize, 4); add(&g.queueOffset, 4);
}

static auto beforeGpuWrite(u32 first, u32 count) -> void {
  auto& epoch = epochs[current % Depth];
  for(u32 page = first; page < first + count; page++) {
    if(savedIn[page] == frameNumber + 1) continue;
    u32 run = 0;
    while(page + run < first + count && savedIn[page + run] != frameNumber + 1) savedIn[page + run++] = frameNumber + 1;
    u32 bytes = run << Bits;
    if(gpuHead + bytes > GpuLogBytes) gpuHead = 0;
    ::RDP::recorder.flush_uploads();
    //older frames whose log gets overwritten can't be returned to any more
    for(u32 n = 1; n < Depth; n++) {
      auto& old = epochs[(current + n) % Depth];
      for(auto& range : old.gpuPages) if(range.offset < gpuHead + bytes && gpuHead < range.offset + (range.count << Bits)) { old.usable = false; break; }
    }
    gpu_log_pages(page << Bits, gpuHead, bytes, 0);
    epoch.gpuPages.push_back({page, run, gpuHead}); epoch.gpuBytes += bytes;
    if(epoch.gpuBytes > GpuLogBytes) epoch.usable = false;
    gpuHead += bytes;
    page += run;
  }
}

//Without JSPI a field that needs data from the GPU is run again once that is here (gpu.js). Logging the pages
//where they are asked for gives them back to the GPU, so that every repetition asks for the same things.
API void web_asked(u32 first, u32 count) { if(logging) beforeGpuWrite(first, count); }

auto RDRAM::Writable::claimPage(u32 address) -> void {
  touchRead(address);
  u32 page = address >> Bits & PageMask;
  if(logging && savedIn[page] != frameNumber + 1) {
    savedIn[page] = frameNumber + 1;
    auto& epoch = epochs[current % Depth];
    epoch.cpuPages.push_back(page);
    auto size = epoch.cpuData.size(); epoch.cpuData.resize(size + S * 3 / 2);
    std::memcpy(&epoch.cpuData[size], rdram.ram.data + (page << Bits), S);
    std::memcpy(&epoch.cpuData[size + S], webHidden + (page << Bits - 1), S / 2);
  }
  if(logging) epochs[current % Depth].claimed.push_back(page);
  pageOwner[page] = OwnedByCPU;
}

static auto begin(u32 frame) -> void {
  auto& epoch = epochs[current % Depth];
  epoch.frame = frame; epoch.usable = true;
  u32 size = 0; for(auto& blob : blobs) size += blob.size;
  epoch.chips.resize(size); u8* p = epoch.chips.data();
  for(auto& blob : blobs) std::memcpy(p, blob.data, blob.size), p += blob.size;
  epoch.cpuPages.clear(); epoch.cpuData.clear(); epoch.claimed.clear(); epoch.gpuPages.clear(); epoch.gpuBytes = 0;
  gpu_log_tmem(current % Depth, 0);
}

//Turns snapshots on or off. How the recompilers cut the code into blocks may differ between consoles,
//but never shows in timing.
API void web_rollback(bool enable) {
  logging = enable;
  ::RDP::Memory::before_gpu_write = enable ? beforeGpuWrite : nullptr;
  for(auto& epoch : epochs) epoch.usable = false;
  current = frameNumber = gpuHead = 0; std::memset(savedIn, 0, sizeof savedIn);
  collect();
}

//Call before running a frame.
API void web_snapshot(u32 frame) {
  rdp_flush();
  auto& last = epochs[current % Depth];
  if(current) for(u32 page : last.claimed) if(Page::pageOwner[page] == Page::OwnedByCPU) Page::pageOwner[page] = Page::OwnedByCPUSaved;
  if(!current) for(auto& owner : Page::pageOwner) if(owner == Page::OwnedByCPU) owner = Page::OwnedByCPUSaved;
  current++; frameNumber = current;
  begin(frame);
  ::RDP::recorder.note_pass(); ::RDP::recorder.submit();
}

auto forgetEarlyCopies(bool all) -> void;
//Returns to the start of an earlier frame. The caller then runs the frames again.
API bool web_restore(u32 frame) {
  rdp_flush(); forgetEarlyCopies(false);
  u32 back = 0;
  for(; back < Depth && back < current; back++) {
    auto& epoch = epochs[(current - back) % Depth];
    if(!epoch.usable) return false;
    if(epoch.frame == frame) break;
  }
  if(back == Depth || back == current) return false;
  for(u32 n = 0; n <= back; n++) {
    auto& epoch = epochs[(current - n) % Depth];
    for(u32 k = 0; k < epoch.cpuPages.size(); k++) {
      u32 page = epoch.cpuPages[k];
      std::memcpy(rdram.ram.data + (page << Bits), &epoch.cpuData[k * (S * 3 / 2)], S);
      std::memcpy(webHidden + (page << Bits - 1), &epoch.cpuData[k * (S * 3 / 2) + S], S / 2);
      Page::pageOwner[page] = Page::OwnedByCPUSaved;
      cpu.recompiler.invalidateRange(page << Bits, S);
    }
    for(auto& range : epoch.gpuPages) {
      gpu_log_pages(range.first << Bits, range.offset, range.count << Bits, 1);
      ::RDP::recorder.changed(range.first, range.count);
      std::memset(Page::pageOwner + range.first, Page::OwnedByGPU, range.count);
    }
  }
  current -= back; frameNumber = current;
  auto& epoch = epochs[current % Depth];
  u8 code[4096]; std::memcpy(code, rsp.imem.data, 4096);
  u8* p = epoch.chips.data();
  for(auto& blob : blobs) std::memcpy(blob.data, p, blob.size), p += blob.size;
  if(std::memcmp(code, rsp.imem.data, 4096)) rsp.recompiler.invalidate(0);
  cpu.recompiler.forgetPages();
  gpu_log_tmem(current % Depth, 1);
  vulkan.implementation->processor.renderer.tmem_instance_stale = true;
  //run this frame with the log it already has: pages saved in it keep their original contents
  std::memset(savedIn, 0, sizeof savedIn);
  epoch.cpuPages.clear(); epoch.cpuData.clear(); epoch.claimed.clear(); epoch.gpuPages.clear(); epoch.gpuBytes = 0;
  ::RDP::recorder.note_pass(); ::RDP::recorder.submit();
  return true;
}

//The graphics device is gone, and with it all that only the GPU had: pictures nobody has read yet, texture memory,
//the undo log. The console goes on from the CPU's copy of memory, and the new device gets every page again.
//Call it while there is no device: what is still waiting to be drawn is flushed into the void.
API void web_gpu_lost() {
  if(!vulkan.implementation) return;
  auto& renderer = vulkan.implementation->processor.renderer;
  renderer.flush_queues(); ::RDP::recorder.drop(); forgetEarlyCopies(true);
  std::memset(Page::pageOwner, Page::OwnedByCPU, rdram.ram.size >> Bits);
  renderer.tmem_instance_stale = true;
  if(logging) web_rollback(true);  //no earlier frame can be returned to any more
}

//For tests: the memory that makes up the chips.
API u8* web_blob(u32 n) { return n < blobs.size() ? blobs[n].data : nullptr; }
API u32 web_blob_size(u32 n) { return n < blobs.size() ? blobs[n].size : 0; }

API void web_show(bool visible) { vulkan.implementation->vi.hidden = !visible; }

//A checksum that every netplay peer must agree on: registers, caches and RSP memory. Which side
//owns a page of RDRAM may differ between peers, so RDRAM is only included after a full sync.
API u32 web_checksum(bool everything) {
  u64 h = 14695981039346656037ull;
  auto mix = [&](const void* data, u32 size) { auto p = (const u64*)data; for(u32 n = 0; n < size / 8; n++) h = (h ^ p[n]) * 1099511628211ull, h ^= h >> 29; };
  mix(&cpu.ipu.r, sizeof(cpu.ipu.r)); mix(&cpu.ipu.pc, 8); mix(&cpu.scc.count, 8); mix(&cpu.fpu.r, sizeof(cpu.fpu.r));
  for(auto& words : cpu.dcache.words) mix(words, sizeof words);
  mix(rsp.dmem.data, 4096); mix(rsp.imem.data, 4096);
  if(everything) { mix(rdram.ram.data, rdram.ram.size); mix(webHidden, rdram.ram.size / 2); }
  return h ^ h >> 32;
}

static std::vector<u8> stateBuffer;
static constexpr u32 StateMagic = 0x4e363453, StateVersion = 2;  //"N64S"
struct RendererState {
  ::RDP::Renderer::Framebuffer fb; ::RDP::Renderer::Constants constants; ::RDP::TileInfo tiles[8]; u32 base;
  ::RDP::ScissorState scissor[2]; ::RDP::StaticRasterizationState raster[2]; ::RDP::DepthBlendState blend[2];
  ::RDP::CommandProcessor::TextureImage texture; u32 queueSize; u32 viRegisters[16];
};

API u32 web_state_save() {
  vulkan.sync();
  auto s = root->serialize();
  auto& g = *vulkan.implementation; auto& r = g.processor.renderer;
  RendererState extra = {}; extra.fb = r.fb; extra.constants = r.constants; std::memcpy(extra.tiles, r.tiles, sizeof extra.tiles); extra.base = r.base_primitive_index;
  extra.scissor[0] = r.stream.scissor_state; extra.scissor[1] = g.processor.scissor_state; extra.raster[0] = r.stream.static_raster_state; extra.raster[1] = g.processor.static_state;
  extra.blend[0] = r.stream.depth_blend_state; extra.blend[1] = g.processor.depth_blend; extra.texture = g.processor.texture_image; extra.queueSize = g.queueSize;
  for(u32 n : range(14)) extra.viRegisters[n] = g.vi.register_value(n);
  u32 hiddenSize = rdram.ram.size / 8;
  u32 header[8] = {StateMagic, StateVersion, (u32)s.size(), (u32)sizeof(extra), hiddenSize, 4096, extra.queueSize * 8, 0x80000000u};
  for(u32 id : range(4)) header[7] |= web_port_kind(id) << id * 4;
  stateBuffer.resize(sizeof(header) + s.size() + sizeof(extra) + hiddenSize + 4096 + extra.queueSize * 8);
  u8* p = stateBuffer.data(); auto put = [&](const void* d, u32 n) { std::memcpy(p, d, n); p += n; };
  put(header, sizeof header); put(s.data(), s.size()); put(&extra, sizeof extra);
  for(u32 n = 0; n < hiddenSize; n++) *p++ = (webHidden[n * 4] & 3) | (webHidden[n * 4 + 1] & 3) << 2 | (webHidden[n * 4 + 2] & 3) << 4 | (webHidden[n * 4 + 3] & 3) << 6;
  gpu_tmem(p, 0); p += 4096; put(g.buffer, extra.queueSize * 8);
  return stateBuffer.size();
}
//A number that changes when states of this core stop being readable by the one before: made from the size of every
//part, with the same cartridge each time (describe.cjs).
API u32 web_state_layout() {
  if(!root) return 0;
  u32 h = 2166136261u; auto mix = [&](u32 v) { h = (h ^ v) * 16777619u; };
  auto part = [&](auto&... parts) { ([&] { serializer s; s(parts); mix(s.size()); }(), ...); };
  part(random, queue, cartridge, controllerPort1, rdram, mi, vi, ai, pi, pif, cic, ri, si, cpu, rdp, rsp, dd, aleck64);
  mix(sizeof(RendererState)); mix(StateVersion); return h;
}
API u8* web_state_data(u32 size) { if(size) stateBuffer.resize(size); return stateBuffer.data(); }

//Loads what web_state_data() holds. Returns 0 on success, 2 for a state from another build or memory size, 3 for a damaged one.
API u32 web_state_load() {
  u32 header[8]; if(stateBuffer.size() < sizeof header) return 1;
  u8* p = stateBuffer.data(); std::memcpy(header, p, sizeof header); p += sizeof header;
  if(header[0] != StateMagic || header[1] != StateVersion || header[3] != sizeof(RendererState) || header[4] != rdram.ram.size / 8) return 2;
  if(stateBuffer.size() != sizeof(header) + header[2] + header[3] + header[4] + header[5] + header[6]) return 3;
  rdp_flush();
  //ares writes down only the controllers that are connected. So connect what was connected then, load, and
  //go back to what is connected now: for the game, that is a controller being plugged in or pulled out.
  u32 now[4]; for(u32 id : range(4)) now[id] = web_port_kind(id);
  auto connect = [&](u32 id, u32 kind) { if(web_port_kind(id) != kind) web_port(id, kind); };
  if(header[7]) { for(u32 id : range(4)) connect(id, header[7] >> id * 4 & 15); }
  else if(root->serialize().size() != header[2]) { //written before controllers were noted: their number shows in the size
    for(u32 count = 0; count <= 4; count++) { for(u32 id : range(4)) connect(id, id < count ? 1 : 0); if(root->serialize().size() == header[2]) break; }
  }
  bool fits = root->serialize().size() == header[2];
  if(fits) { serializer s{p, header[2]}; fits = root->unserialize(s); } p += header[2];
  for(u32 id : range(4)) connect(id, now[id]);
  if(!fits) return 2;  //nothing has been changed yet
  vulkan.reset();
  RendererState extra; std::memcpy(&extra, p, sizeof extra); p += sizeof extra;
  for(u32 n = 0; n < header[4]; n++, p++) for(u32 k : range(4)) webHidden[n * 4 + k] = *p >> k * 2 & 3;
  gpu_tmem(p, 1); p += 4096;
  auto& g = *vulkan.implementation; auto& r = g.processor.renderer;
  r.fb = extra.fb; r.constants = extra.constants; std::memcpy(r.tiles, extra.tiles, sizeof extra.tiles); r.base_primitive_index = extra.base;
  r.stream.scissor_state = extra.scissor[0]; g.processor.scissor_state = extra.scissor[1]; r.stream.static_raster_state = extra.raster[0]; g.processor.static_state = extra.raster[1];
  r.stream.depth_blend_state = extra.blend[0]; g.processor.depth_blend = extra.blend[1]; g.processor.texture_image = extra.texture;
  g.queueSize = extra.queueSize; g.queueOffset = 0; std::memcpy(g.buffer, p, header[6]);
  for(u32 n : range(14)) g.vi.set_vi_register(::RDP::VIRegister(n), extra.viRegisters[n]);
  return 0;
}

}
