// Minimal bare-metal N64 definitions, written for this project's own demo cartridge.
#pragma once
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef signed char s8; typedef short s16; typedef int s32; typedef long long s64; typedef float f32;
#define IO(a) (*(volatile u32 *)(0xa0000000u | (a)))
#define SP_DMEM ((volatile u32 *)0xa4000000u)
#define DPC_START IO(0x04100000)
#define DPC_END IO(0x04100004)
#define DPC_STATUS IO(0x0410000c)
#define MI_MODE IO(0x04300000)
#define MI_INTR IO(0x04300008)
#define MI_MASK IO(0x0430000c)
#define VI(n) IO(0x04400000 + (n) * 4)
#define AI(n) IO(0x04500000 + (n) * 4)
#define PI(n) IO(0x04600000 + (n) * 4)
#define SI(n) IO(0x04800000 + (n) * 4)
#define PHYS(p) ((u32)(p) & 0x1fffffff)
#define UNCACHED(p) ((void *)(PHYS(p) | 0xa0000000u))
static inline u32 cop0_count(void) { u32 v; __asm__ volatile("mfc0 %0,$9" : "=r"(v)); return v; }
static inline void dcache_wb(void *p, u32 n) { u32 a = (u32)p & ~15u, e = (u32)p + n; for (; a < e; a += 16) __asm__ volatile("cache 0x19,0(%0)" :: "r"(a)); }
static inline void dcache_inv(void *p, u32 n) { u32 a = (u32)p & ~15u, e = (u32)p + n; for (; a < e; a += 16) __asm__ volatile("cache 0x15,0(%0)" :: "r"(a)); }
