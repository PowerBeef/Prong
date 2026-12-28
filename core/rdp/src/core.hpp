#pragma once
//what state.cpp needs to know about the renderer behind the core
namespace ares::Nintendo64 {
struct Vulkan::Implementation {
  ::RDP::CommandProcessor processor;
  ::RDP::VideoInterface vi;
  //commands are u64 words, but the backend uses u32 swapped words.
  //size and offset are in u64 words.
  u32 buffer[0x10000] = {};
  u32 queueSize = 0;
  u32 queueOffset = 0;
};
}
