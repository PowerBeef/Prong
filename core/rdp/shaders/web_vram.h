#ifndef WEB_VRAM_H_
#define WEB_VRAM_H_

// RDRAM as 32-bit words. Neighbouring invocations own neighbouring bytes of one word, so a
// partial write flips just its own bits. Hidden bits are packed two per halfword.
layout(set = 0, binding = 0, std430) buffer VRAMBuffer { uint vram[]; };
layout(set = 0, binding = 1, std430) buffer HiddenBuffer { uint hidden[]; };

uint vram_load8(uint index) { return (vram[index >> 2u] >> ((3u - (index & 3u)) * 8u)) & 0xffu; }
uint vram_load16(uint index) { return (vram[index >> 1u] >> ((1u - (index & 1u)) * 16u)) & 0xffffu; }
uint hidden_load(uint index) { return (hidden[index >> 4u] >> ((index & 15u) * 2u)) & 3u; }

void vram_store8(uint index, uint value)
{
	uint shift = (3u - (index & 3u)) * 8u;
	uint old = (vram[index >> 2u] >> shift) & 0xffu;
	atomicXor(vram[index >> 2u], (old ^ (value & 0xffu)) << shift);
}

void vram_store16(uint index, uint value)
{
	uint shift = (1u - (index & 1u)) * 16u;
	uint old = (vram[index >> 1u] >> shift) & 0xffffu;
	atomicXor(vram[index >> 1u], (old ^ (value & 0xffffu)) << shift);
}

void vram_store32(uint index, uint value) { atomicExchange(vram[index], value); }

void hidden_store(uint index, uint value)
{
	uint shift = (index & 15u) * 2u;
	uint old = (hidden[index >> 4u] >> shift) & 3u;
	atomicXor(hidden[index >> 4u], (old ^ (value & 3u)) << shift);
}
#endif
