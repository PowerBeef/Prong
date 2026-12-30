#ifndef WEB_BUFFERS_H_
#define WEB_BUFFERS_H_

// WebGPU has no 8/16-bit storage and allows eight storage buffers per stage, so every small
// state structure lives in one word buffer ("state") and is unpacked here.

#include "data_structures.h"

layout(set = 0, binding = 7, std140) uniform Globals
{
	uint fb_addr_index, fb_depth_addr_index, fb_width, fb_height;
	uint group_mask, primitive_count, fb_fmt, color_depth_alias;
	int dx_shift, dx_mask, fb_size; uint base_primitive_index;
	uint rdram_mask, num_uploads, uploads_base, jobs_base;
	uint triangle_base, attribute_base, derived_base, scissor_base;
	uint raster_base, blend_base, indices_base, tiles_base;
	uint offsets_base, lut_base, jobs_count;
	uint tile_base; // of 8x8 pixels: the first one that is drawn, x and from bit 16 on y
} globals;

uvec2 first_tile() { return uvec2(globals.tile_base & 0xffffu, globals.tile_base >> 16u); }

// What the primitives of a pass can need at all. The full program does everything. Compiled for less, it leaves out what
// these say is never used, which makes it a good deal smaller (gpu.js looks after that).
#ifdef USE_SHADING
layout(constant_id = 0) const uint USED_RASTER = 0xffffffffu;   // flags of the rasterizer that some primitive has
layout(constant_id = 1) const uint USED_BLEND = 0xffffffffu;    // flags of the blender, and from bit 16 on the depth modes
layout(constant_id = 2) const uint USED_TEXTURES = 0xffffffffu; // a bit for each format * 4 + size
layout(constant_id = 3) const uint USED_TARGET = 0xffffffffu;   // format of the picture, + 16 where depth lies in the same place
// (functions, since naga does not know calculations with constants of this kind)
uint used_raster() { return USED_RASTER; }
uint used_blend() { return USED_BLEND; }
uint used_textures() { return USED_TEXTURES; }
uint used_target() { return USED_TARGET; }
#define HAS_TEXTURE(format, size) ((used_textures() >> uint((format) * 4 + (size)) & 1u) != 0u)
#define HAS_SIZE(size) ((used_textures() >> uint(size) & 0x11111111u) != 0u)
#define HAS_DEPTH_MODE(mode) ((used_blend() >> uint(16 + (mode)) & 1u) != 0u)
#endif

layout(set = 0, binding = 3, std430) readonly buffer StateBuffer { uint state[]; };

#define RDRAM_MASK_8 globals.rdram_mask
#define RDRAM_MASK_16 (globals.rdram_mask >> 1u)
#define RDRAM_MASK_32 (globals.rdram_mask >> 2u)

ivec4 unpack_u8x4(uint w) { return ivec4((uvec4(w) >> uvec4(0u, 8u, 16u, 24u)) & 0xffu); }
ivec2 unpack_i16x2(uint w) { return ivec2(int(w << 16u) >> 16, int(w) >> 16); }
ivec4 state_ivec4(uint b) { return ivec4(uvec4(state[b], state[b + 1u], state[b + 2u], state[b + 3u])); }

#ifdef USE_TRIANGLES
uint triangle_flags(uint index) { return (state[globals.triangle_base + index * 8u + 7u] >> 16u) & 0xffu; }
uint triangle_tile(uint index) { return state[globals.triangle_base + index * 8u + 7u] >> 24u; }

TriangleSetup load_triangle_setup(uint index)
{
	uint b = globals.triangle_base + index * 8u;
	ivec2 y = unpack_i16x2(state[b + 3u]);
	uint last = state[b + 7u];
	return TriangleSetup(int(state[b]), int(state[b + 1u]), int(state[b + 2u]), y.x, y.y,
	                     int(state[b + 4u]), int(state[b + 5u]), int(state[b + 6u]),
	                     int(last << 16u) >> 16, int((last >> 16u) & 0xffu), int(last >> 24u));
}

ScissorState load_scissor_state(uint index)
{
	ivec4 v = state_ivec4(globals.scissor_base + index * 4u);
	return ScissorState(v.x, v.y, v.z, v.w);
}
#endif

#ifdef USE_ATTRIBUTES
AttributeSetup load_attribute_setup(uint index)
{
	uint b = globals.attribute_base + index * 32u;
	return AttributeSetup(state_ivec4(b), state_ivec4(b + 4u), state_ivec4(b + 8u), state_ivec4(b + 12u),
	                      state_ivec4(b + 16u), state_ivec4(b + 20u), state_ivec4(b + 24u), state_ivec4(b + 28u));
}
#endif

#ifdef USE_SHADING
uvec4 static_depth_tmem(uint index) { return uvec4(unpack_u8x4(state[globals.indices_base + index * 4u])); }

uint tile_info_index(uint index, uint tile)
{
	return (state[globals.indices_base + index * 4u + 2u + (tile >> 2u)] >> ((tile & 3u) * 8u)) & 0xffu;
}

uint derived_fill_color(uint index) { return state[globals.derived_base + index * 14u + 10u]; }

DerivedSetup load_derived_setup(uint index)
{
	uint b = globals.derived_base + index * 14u;
	uint dz = state[b + 11u];
	ivec2 f0 = unpack_i16x2(state[b + 12u]);
	ivec2 f1 = unpack_i16x2(state[b + 13u]);
	return DerivedSetup(unpack_u8x4(state[b]), unpack_u8x4(state[b + 1u]), unpack_u8x4(state[b + 2u]), unpack_u8x4(state[b + 3u]),
	                    unpack_u8x4(state[b + 4u]), unpack_u8x4(state[b + 5u]), unpack_u8x4(state[b + 6u]), unpack_u8x4(state[b + 7u]),
	                    unpack_u8x4(state[b + 8u]), unpack_u8x4(state[b + 9u]), state[b + 10u],
	                    int(dz & 0xffffu), int((dz >> 16u) & 0xffu), int(dz >> 24u), ivec4(f0, f1));
}

StaticRasterizationState load_static_rasterization_state(uint index)
{
	uint b = globals.raster_base + index * 8u;
	return StaticRasterizationState(unpack_u8x4(state[b]), unpack_u8x4(state[b + 1u]), unpack_u8x4(state[b + 2u]),
	                                unpack_u8x4(state[b + 3u]), state[b + 4u] & used_raster(), int(state[b + 5u]), 0, 0);
}

DepthBlendState load_depth_blend_state(uint index)
{
	uint b = globals.blend_base + index * 4u;
	uint m = state[b + 3u];
	return DepthBlendState(unpack_u8x4(state[b]), unpack_u8x4(state[b + 1u]), state[b + 2u] & used_blend(),
	                       int(m & 0xffu), int((m >> 8u) & 0xffu), 0, 0);
}

TileInfo load_tile_info(uint index)
{
	uint b = globals.tiles_base + index * 8u;
	ivec4 p = unpack_u8x4(state[b + 6u]);
	ivec4 q = unpack_u8x4(state[b + 7u]);
	return TileInfo(state[b], state[b + 1u], state[b + 2u], state[b + 3u], state[b + 4u], state[b + 5u],
	                p.x, p.y, p.z, p.w, q.x, q.y, q.z, q.w);
}

SpanInfoOffsets load_span_offsets(uint index)
{
	uint b = globals.offsets_base + index * 4u;
	return SpanInfoOffsets(int(state[b]), int(state[b + 1u]), int(state[b + 2u]), 0);
}

// 1 / w, from the fixed tables (PerspectiveTableBase in gpu.hpp)
ivec2 perspective_entry(uint index) { return unpack_i16x2(state[globals.lut_base + 0x3100u + index]); }

int blender_divide(uint index)
{
	return int((state[globals.lut_base + (index >> 2u)] >> ((index & 3u) * 8u)) & 0xffu);
}

layout(set = 0, binding = 2, std430) readonly buffer TMEMBuffer { uint tmem_words[]; };
uint tmem8(uint instance, uint index) { return (tmem_words[instance * 1024u + (index >> 2u)] >> ((index & 3u) * 8u)) & 0xffu; }
uint tmem16(uint instance, uint index) { return (tmem_words[instance * 1024u + (index >> 1u)] >> ((index & 1u) * 16u)) & 0xffffu; }

layout(set = 0, binding = 4, std430) readonly buffer SpanBuffer { ivec4 spans[]; };
uint span_valid_line(uint index) { return uint(spans[index * 4u + 3u].w) >> 16u; }
ivec4 span_stzw(uint index) { return spans[index * 4u + 1u]; }

SpanSetup load_span_setup(uint index)
{
	ivec4 x = spans[index * 4u + 2u];
	ivec4 m = spans[index * 4u + 3u];
	return SpanSetup(spans[index * 4u], spans[index * 4u + 1u],
	                 ivec4(x.x & 0xffff, int(uint(x.x) >> 16u), x.y & 0xffff, int(uint(x.y) >> 16u)),
	                 ivec4(x.z & 0xffff, int(uint(x.z) >> 16u), x.w & 0xffff, int(uint(x.w) >> 16u)),
	                 m.x, m.y, m.z, (m.w << 16) >> 16, int(uint(m.w) >> 16u));
}

layout(set = 0, binding = 5, std430) readonly buffer BinningBuffer { uint tile_binning[]; };
layout(set = 0, binding = 6, std430) readonly buffer CoarseBuffer { uint tile_binning_coarse[]; };
#endif

#ifdef SPAN_WRITE
layout(set = 0, binding = 4, std430) buffer SpanBuffer { ivec4 spans[]; };
void store_span_setup(uint index, SpanSetup s)
{
	spans[index * 4u] = s.rgba;
	spans[index * 4u + 1u] = s.stzw;
	spans[index * 4u + 2u] = ivec4((s.xleft.x & 0xffff) | (s.xleft.y << 16), (s.xleft.z & 0xffff) | (s.xleft.w << 16),
	                               (s.xright.x & 0xffff) | (s.xright.y << 16), (s.xright.z & 0xffff) | (s.xright.w << 16));
	spans[index * 4u + 3u] = ivec4(s.interpolation_base_x, s.start_x, s.end_x, (s.lodlength & 0xffff) | (s.valid_line << 16));
}
#endif

#endif
