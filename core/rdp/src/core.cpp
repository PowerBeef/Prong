// Connects the WebGPU renderer to the emulator, in place of ares/n64/vulkan/vulkan.cpp.
#include <n64/n64.hpp>
#include "rdp.hpp"
#include "gpu.hpp"
#include "core.hpp"

extern u8 webHidden[];

namespace ares::Nintendo64 {

Vulkan vulkan;

#if defined(RDP_TRACE)
//Records everything the renderer sees, so that the original renderer can replay it (golden.cpp).
//Memory is recorded when it is uploaded, and commands when their pass is, which keeps the two in order.
static std::vector<u32> trace, waiting; static bool tracing = false; static u32 viRegisters[32];
static auto tracePages(unsigned first, unsigned count) -> void {
  if(!tracing) return;
  constexpr u32 S = RDRAM::Writable::PageSize;
  for(u32 page = first; page < first + count; page++) {
    u8* a = rdram.ram.data + page * S; u8* h = webHidden + page * (S / 2);
    trace.push_back(1); trace.push_back(page);
    trace.insert(trace.end(), (u32*)a, (u32*)(a + S)); trace.insert(trace.end(), (u32*)h, (u32*)(h + S / 2));
  }
}
static auto traceCommands(u32 keep) -> void { trace.insert(trace.end(), waiting.begin(), waiting.end() - keep); waiting.erase(waiting.begin(), waiting.end() - keep); }
static u32 underWay = 0;
static auto flushed() -> void { if(tracing) traceCommands(underWay); }
extern "C" __attribute__((used, visibility("default"), export_name("web_trace"))) u32* web_trace(u32 on) {
  using Page = RDRAM::Writable;
  if(on == 1) { tracing = true; trace.clear(); waiting.clear(); ::RDP::Memory::on_upload = tracePages; std::memset(Page::pageOwner, Page::OwnedByCPU, rdram.ram.size / Page::PageSize); }
  if(on == 2) { rdp_flush(); traceCommands(0); for(u32 page : range(rdram.ram.size / Page::PageSize)) if(Page::pageOwner[page] == Page::OwnedByCPU || Page::pageOwner[page] == Page::OwnedByCPUSaved) tracePages(page, 1); }
  return trace.data();
}
extern "C" __attribute__((used, visibility("default"), export_name("web_trace_size"))) u32 web_trace_size() { return trace.size(); }
#endif

static Vulkan::Implementation* gpu = nullptr;

static u32 lastFetch; extern "C" __attribute__((used, visibility("default"), export_name("web_last_fetch"))) u32 web_last_fetch() { return lastFetch; }  //for finding out what makes a game wait
//Many games look at what was drawn: depth for lens flares, the picture for menus, or a buffer to draw on by hand.
//Ranges that were wanted before are brought back as soon as they are drawn, so that the CPU rarely has to wait.
struct Wanted { u32 first, count, unused; bool drawn, coming; };
static Wanted wanted[8];
static u32 wantedUsed = 0;

//For browsers without JSPI: which command of this field last drew on each page (0: none yet). Data that was
//fetched when a field ran before can be used again where these numbers are the same.
static u32 drawnAt[8_MiB >> RDRAM::Writable::PageBits], serial = 0, lastDraw = 0; static bool versions = false;
extern "C" __attribute__((used, visibility("default"), export_name("web_versions"))) u32* web_versions() { versions = true; serial = lastDraw = 0; std::memset(drawnAt, 0, sizeof drawnAt); return drawnAt; }

static auto drawnOver(unsigned first, unsigned count) -> void {
  if(versions) std::fill(drawnAt + first, drawnAt + first + count, lastDraw);
  for(u32 n : range(wantedUsed)) if(auto& w = wanted[n]; first < w.first + w.count && w.first < first + count) w.drawn = true, w.coming = false;
}
static auto bringBack() -> void {
  bool any = false; for(u32 n : range(wantedUsed)) any |= wanted[n].drawn && wanted[n].unused < 8;
  if(!any) return;
  ::RDP::recorder.submit();
  for(u32 n : range(wantedUsed)) if(auto& w = wanted[n]; w.drawn && w.unused < 8) {
    gpu_prefetch(n, w.first << RDRAM::Writable::PageBits, w.count << RDRAM::Writable::PageBits);
    w.drawn = false; w.coming = true; w.unused++;
  }
}
auto forgetEarlyCopies(bool all) -> void { for(auto& w : wanted) w.drawn = true, w.coming = false; if(all) wantedUsed = 0; }

auto RDRAM::Writable::fetchPage(u32 address) -> void {
  lastFetch = address;
  namespace M = ::RDP::Memory;
  u32 page = address >> PageBits & PageMask, first = page, last = page;
  auto fetch = [&](u32 from, u32 to) {  //the whole run of pages the GPU owns: the CPU rarely wants just one
    while(first > from && pageOwner[first - 1] == OwnedByGPU) first--;
    while(last + 1 < to && pageOwner[last + 1] == OwnedByGPU) last++;
    return last - first + 1;
  };
  if(wantedUsed) {
    gpu->processor.renderer.flush_queues();  //anything still to be drawn there makes the early copy worthless
    for(u32 n : range(wantedUsed)) if(auto& w = wanted[n]; w.coming && page >= w.first && page < w.first + w.count) {
      u32 count = fetch(w.first, w.first + w.count);
      gpu_early(n, first << PageBits, count << PageBits, M::rdram + (first << PageBits), M::hidden + (first << PageBits - 1));
      std::memset(pageOwner + first, Shared, count); w.unused = 0;
      return;
    }
  }
  rdp_flush();
  u32 count = fetch(0, M::size >> PageBits);
  gpu_readback(first << PageBits, count << PageBits, M::rdram + (first << PageBits), M::hidden + (first << PageBits - 1));
  std::memset(pageOwner + first, Shared, count);
  if(count > 4096) return;  //a full sync, not a game
  for(u32 n : range(wantedUsed)) if(auto& w = wanted[n]; first < w.first + w.count && w.first < first + count) {
    u32 end = max(w.first + w.count, first + count); w.first = min(w.first, first); w.count = end - w.first; w.unused = 0; w.drawn = w.coming = false; return;
  }
  u32 slot = 0; if(wantedUsed < 8) slot = wantedUsed++; else for(u32 n : range(8)) if(wanted[n].unused > wanted[slot].unused) slot = n;
  wanted[slot] = {first, count, 0, false, false};
}

auto Vulkan::load(Node::Object) -> bool {
  if(!gpu) reset();
  return true;
}

auto Vulkan::unload() -> void {
}

auto Vulkan::reset() -> void {
  if(!gpu) { ::RDP::recorder_init_tables(); gpu = implementation = new Implementation; }
  rdram.hidden.data = webHidden;
  namespace M = ::RDP::Memory;
  M::owner = RDRAM::Writable::pageOwner; M::after_gpu_write = drawnOver; forgetEarlyCopies(true);
  M::rdram = rdram.ram.data;
  M::hidden = webHidden;
  M::size = rdram.ram.size;
  std::memset(M::owner, M::OwnedByCPU, M::size >> M::PageBits);
  gpu->queueSize = gpu->queueOffset = 0;
  gpu->processor.init();
  gpu->vi = {}; ::RDP::recorder.changed();
}

auto Vulkan::render() -> bool {
  static constexpr u32 commandLength[64] = {
    1, 1, 1, 1, 1, 1, 1, 1, 4, 6,12,14,12,14,20,22,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  };

  auto& command = rdp.command;
  u32 current = command.current & ~7;
  u32 end = command.end & ~7;
  u32 length = (end - current) / 8;
  if(current >= end) return true;

  u32* buffer = gpu->buffer;
  u32& queueSize = gpu->queueSize;
  u32& queueOffset = gpu->queueOffset;
  if(queueSize + length >= 0x8000) return true;

  if(!command.source && rdram.mapIdentity && !system.homebrewMode && end <= rdram.ram.size) {
    for(u32 page = current & ~(RDRAM::Writable::PageSize - 1); page < end; page += RDRAM::Writable::PageSize) rdram.ram.touchRead(page);
    std::memcpy(buffer + queueSize * 2, rdram.ram.data + current, length * 8); queueSize += length;
  } else if(!command.source) {
    do {
      buffer[queueSize * 2 + 0] = rdram.ram.read<Word>(current, RBusDevice::DP_DMA); current += 4;
      buffer[queueSize * 2 + 1] = rdram.ram.read<Word>(current, RBusDevice::DP_DMA); current += 4;
      queueSize++;
    } while(--length);
  } else {
    do {
      buffer[queueSize * 2 + 0] = rsp.dmem.read<Word>(current); current += 4;
      buffer[queueSize * 2 + 1] = rsp.dmem.read<Word>(current); current += 4;
      queueSize++;
    } while(--length);
  }

  while(queueOffset < queueSize) {
    u32 code = buffer[queueOffset * 2] >> 24 & 63;
    u32 length = commandLength[code];

    if(queueOffset + length > queueSize) {
      //partial command, keep data around for next processing call
      command.start = command.current = command.end;
      return true;
    }

    #if defined(RDP_TRACE)
    if(tracing && code >= 8) { waiting.push_back(2); waiting.push_back(length * 2); waiting.insert(waiting.end(), buffer + queueOffset * 2, buffer + (queueOffset + length) * 2); underWay = 2 + length * 2; }
    #endif
    if(serial++, code >= 8 && code < 16 || code == 0x24 || code == 0x25 || code == 0x36) lastDraw = serial;
    if(code >= 8) gpu->processor.enqueue_command(buffer + queueOffset * 2);
    //RDRAM coherency is lazy (see RDRAM::Writable::touchRead), so nothing has to wait here
    #if defined(RDP_TRACE)
    underWay = 0;
    #endif
    if(::RDP::Op(code) == ::RDP::Op::SyncFull) {
      gpu->processor.renderer.flush_queues();  //from here on the CPU may touch what was drawn, so its owner has to be known
      bringBack(); gpu_send(); rdp.syncFull();
    }

    queueOffset += length;
  }

  queueOffset = 0;
  queueSize = 0;
  command.current = command.end;
  return true;
}

auto Vulkan::frame() -> void {
}


static u32 pinnedPicture = 0;
auto Vulkan::writeWord(u32 address, u32 data) -> void {
  #if defined(RDP_TRACE)
  viRegisters[address & 31] = data;
  #endif
  if(pinnedPicture && ::RDP::VIRegister(address) == ::RDP::VIRegister::Origin) data = pinnedPicture;
  gpu->vi.set_vi_register(::RDP::VIRegister(address), data);
}

auto Vulkan::scanoutAsync(bool field) -> bool {
  rdp_flush();
  #if defined(RDP_TRACE)
  if(tracing) { traceCommands(0); trace.push_back(3); for(u32 n : range(14)) trace.push_back(viRegisters[n]); trace.push_back(field); }
  #endif
  gpu->vi.scanout(field);
  return true;
}

auto Vulkan::mapScanoutRead(const u8*& rgba, u32& width, u32& height) -> void { rgba = nullptr; width = height = 0; }
auto Vulkan::unmapScanoutRead() -> void {}
auto Vulkan::endScanout() -> void {}
auto Vulkan::crashed() -> const char* { return nullptr; }

//makes the CPU's copy of all of RDRAM current
auto Vulkan::sync() -> void {
  for(u32 page : range(rdram.ram.size >> RDRAM::Writable::PageBits)) RDRAM::Writable::touchRead(page << RDRAM::Writable::PageBits);
}

}

void rdp_flush() {
  if(!ares::Nintendo64::gpu) return;
  ares::Nintendo64::gpu->processor.renderer.flush_queues();
  ::RDP::recorder.submit();
}

#if defined(RDP_TRACE)
//feeds a trace to the renderer without the rest of the console (fuzz.py)
extern "C" __attribute__((used, visibility("default"), export_name("web_replay"))) u32 web_replay(const u32* t, u32 n) {
  using namespace ares::Nintendo64;
  for(u32 i = 0; i < n;) {
    u32 op = t[i++];
    if(op == 1) {
      u32 page = t[i++]; constexpr u32 S = RDRAM::Writable::PageSize; RDRAM::Writable::touchWrite(page * S);
      std::memcpy(rdram.ram.data + page * S, t + i, S); i += S / 4; std::memcpy(webHidden + page * (S / 2), t + i, S / 2); i += S / 8;
    } else if(op == 2) { u32 words = t[i++]; gpu->processor.enqueue_command(t + i); i += words; }
    else if(op == 3) { for(u32 r : range(14)) gpu->vi.set_vi_register(::RDP::VIRegister(r), t[i + r]); u32 field = t[i + 14]; i += 15; rdp_flush(); gpu->vi.scanout(field); }
  }
  rdp_flush();
  return 0;
}
#endif

#if defined(RDP_TRACE)
void trace_flushed_hook() { ares::Nintendo64::flushed(); }
#endif
extern "C" void rdp_flush_web() { rdp_flush(); }
//For tests: the next picture for the screen is made from the start, even if it is the same as the last one.
extern "C" __attribute__((used, visibility("default"), export_name("web_picture_anew"))) void web_picture_anew() { ::RDP::recorder.changed(); }
//And the screen shows one place in memory from here on, whatever the game says: also while it is being drawn there.
extern "C" __attribute__((used, visibility("default"), export_name("web_picture_pin"))) void web_picture_pin(u32 address) { ares::Nintendo64::pinnedPicture = address; }
