// The parts of the console that this game touches.
#pragma once
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed char s8;
typedef short s16;
typedef int s32;
typedef long long s64;
typedef float f32;
#define IO(a) (*(volatile u32 *)(0xa0000000u | (a)))
#define SP_DMEM(a) IO(0x04000000 + (a))
#define SP_IMEM(a) IO(0x04001000 + (a))
#define SP_STATUS IO(0x04040010)
#define SP_PC IO(0x04080000)
#define DPC_START IO(0x04100000)
#define DPC_END IO(0x04100004)
#define DPC_STATUS IO(0x0410000c)
#define MI_MODE IO(0x04300000)
#define MI_INTR IO(0x04300008)
#define MI_MASK IO(0x0430000c)
#define VI(n) IO(0x04400000 + (n) * 4)
#define AI(n) IO(0x04500000 + (n) * 4)
#define PIO(n) IO(0x04600000 + (n) * 4)
#define SI(n) IO(0x04800000 + (n) * 4)
enum { IntSP = 1, IntSI = 2, IntAI = 4, IntVI = 8, IntPI = 16, IntDP = 32 };
#define PHYS(p) ((u32)(p) & 0x1fffffff)
#define UNCACHED(p) ((void *)(PHYS(p) | 0xa0000000u))
#define ALIGNED __attribute__((aligned(16)))
#define NOINLINE __attribute__((noinline))

static inline u32 ticks(void) { // 46.875 million a second
  u32 v;
  __asm__ volatile("mfc0 %0,$9" : "=r"(v));
  return v;
}
static inline void store(const void *p, u32 n) { // from the cache to memory, for the other chips
  u32 a = (u32)p & ~15u, e = (u32)p + n;
  for (; a < e; a += 16) __asm__ volatile("cache 0x19,0(%0)" ::"r"(a));
}
static inline void forget(const void *p, u32 n) { // what other chips wrote is read anew
  u32 a = (u32)p & ~15u, e = (u32)p + n;
  for (; a < e; a += 16) __asm__ volatile("cache 0x15,0(%0)" ::"r"(a));
}
static inline void interrupts(int on) {
  u32 v;
  __asm__ volatile("mfc0 %0,$12\n\tnop" : "=r"(v));
  v = on ? v | 0x401 : v & ~1u;
  __asm__ volatile("mtc0 %0,$12\n\tnop\n\tnop\n\tnop" ::"r"(v));
}
