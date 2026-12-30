#pragma once

// paraLLEl-RDP's command decoding and state tracking, with the Vulkan back end replaced by a
// small recorder that WebGPU (gpu.js) executes. Derived from paraLLEl-RDP, Copyright (c) 2020
// Themaister, MIT licence.

#include <algorithm>
#include <utility>
#include <vector>
#include <cstdio>
#include "rdp_common.hpp"
#include "rdp_data_structures.hpp"

namespace Util
{
inline unsigned leading_zeroes(uint32_t v) { return v ? __builtin_clz(v) : 32; }
}

namespace RDP
{
enum class FBFormat : uint32_t { I4 = 0, I8 = 1, RGBA5551 = 2, IA88 = 3, RGBA8888 = 4 };
enum class UploadMode : uint32_t { Tile = 0, TLUT = 1, Block = 2 };

struct LoadTileInfo
{
	uint32_t tex_addr;
	uint32_t tex_width;
	uint16_t slo, tlo, shi, thi;
	TextureFormat fmt;
	TextureSize size;
	UploadMode mode;
};

// The uniform block of every shader (web_buffers.h).
struct Globals
{
	uint32_t fb_addr_index, fb_depth_addr_index, fb_width, fb_height;
	uint32_t group_mask, primitive_count, fb_fmt, color_depth_alias;
	int32_t dx_shift; uint32_t dx_mask; int32_t fb_size; uint32_t base_primitive_index;
	uint32_t rdram_mask, num_uploads, uploads_base, jobs_base;
	uint32_t triangle_base, attribute_base, derived_base, scissor_base;
	uint32_t raster_base, blend_base, indices_base, tiles_base;
	uint32_t offsets_base, lut_base, jobs_count;
	uint32_t tile_base; // of 8x8 pixels: the first one that is drawn, x and from bit 16 on y
};

// Each 64 byte page of RDRAM belongs to the CPU, to the GPU, or is the same on both sides.
namespace Memory
{
constexpr unsigned PageBits = 6; // as RDRAM::Writable::PageBits
constexpr unsigned PageSize = 1 << PageBits;
enum : uint8_t { Shared, OwnedByCPU, OwnedByGPU, OwnedByCPUSaved };
extern uint8_t *owner, *rdram, *hidden;
extern unsigned size;
// Set while rollback snapshots are on: logs pages the GPU is about to change.
extern void (*before_gpu_write)(unsigned first, unsigned count);
// Tells the CPU side that the GPU has drawn over these pages.
extern void (*after_gpu_write)(unsigned first, unsigned count);
#if defined(RDP_TRACE)
extern void (*on_upload)(unsigned first, unsigned count);
#endif
}

class Recorder
{
public:
	Recorder() { waiting.reserve(4096); }
	uint32_t push(const void *data, uint32_t bytes); // returns the word index inside the state buffer
	void reserve(uint32_t bytes);
	void use_range(uint32_t addr, uint32_t bytes);   // makes the GPU copy current
	void announce_write(uint32_t addr, uint32_t bytes);
	void mark_written(uint32_t addr, uint32_t bytes);
	void flush_uploads();                            // before anything else that is recorded for the GPU
	uint32_t add_uniforms(const void *data, uint32_t bytes);
	void submit();
	void drop(); // forgets what was recorded for a device that is gone
	bool empty() const { return !recorded; }
	void note_pass() { recorded = true; }
	uint32_t note_submitted_pass() { return ++passes; }

	// Tells whether a range of the GPU's memory is as it was when watch() was last called for the same one.
	bool watch(uint32_t addr, uint32_t bytes);
	void changed(uint32_t first, uint32_t count) { if (first < watched.end && watched.first < first + count) watched.same = false; }
	void changed() { watched.same = false; }
private:
	void upload_pages(uint32_t page, uint32_t count);
	struct { uint32_t first = 0, end = 0; bool same = false; } watched;
	std::vector<uint32_t> waiting; // pages that go to the GPU: the number, and where the data lies in the state buffer
	uint32_t top = 0x3140, uniforms = 0, passes = 0;
	bool recorded = false;
};
extern Recorder recorder;

class Renderer
{
public:
	void init();

	void draw_flat_primitive(TriangleSetup &setup);
	void draw_shaded_primitive(TriangleSetup &setup, const AttributeSetup &attr);
	void set_color_framebuffer(uint32_t addr, uint32_t width, FBFormat fmt);
	void set_depth_framebuffer(uint32_t addr);
	void set_scissor_state(const ScissorState &state);
	void set_static_rasterization_state(const StaticRasterizationState &state);
	void set_depth_blend_state(const DepthBlendState &state);
	void set_tile(uint32_t tile, const TileMeta &info);
	void set_tile_size(uint32_t tile, uint32_t slo, uint32_t shi, uint32_t tlo, uint32_t thi);
	void load_tile(uint32_t tile, const LoadTileInfo &info);
	void load_tile_iteration(uint32_t tile, const LoadTileInfo &info, uint32_t tmem_offset);
	void set_blend_color(uint32_t color);
	void set_fog_color(uint32_t color);
	void set_env_color(uint32_t color);
	void set_primitive_color(uint8_t min_level, uint8_t prim_lod_frac, uint32_t color);
	void set_fill_color(uint32_t color);
	void set_primitive_depth(uint16_t prim_depth, uint16_t prim_dz);
	void set_enable_primitive_depth(bool enable);
	void set_convert(uint16_t k0, uint16_t k1, uint16_t k2, uint16_t k3, uint16_t k4, uint16_t k5);
	void set_color_key(unsigned component, uint32_t width, uint32_t center, uint32_t scale);
	void flush_queues();

	// Everything below is plain data, so a save state can copy it.
	size_t rdram_size = 0;

	struct Framebuffer
	{
		uint32_t addr = 0;
		uint32_t depth_addr = 0;
		uint32_t width = 0;
		uint32_t deduced_height = 0;
		FBFormat fmt = FBFormat::I8;
		bool depth_write_pending = false;
		bool color_write_pending = false;
	} fb;

	struct Constants
	{
		uint32_t blend_color = 0;
		uint32_t fog_color = 0;
		uint32_t env_color = 0;
		uint32_t primitive_color = 0;
		uint32_t fill_color = 0;
		uint8_t min_level = 0;
		uint8_t prim_lod_frac = 0;
		int32_t prim_depth = 0;
		uint16_t prim_dz = 0;
		uint16_t convert[6] = {};
		uint16_t key_width[3] = {};
		uint8_t key_center[3] = {};
		uint8_t key_scale[3] = {};
		bool use_prim_depth = false;
	} constants;

	TileInfo tiles[Limits::MaxNumTiles] = {};
	uint32_t base_primitive_index = 0;
	bool tmem_instance_stale = true;

	struct StreamCaches
	{
		ScissorState scissor_state = {};
		StaticRasterizationState static_raster_state = {};
		DepthBlendState depth_blend_state = {};

		StateCache<StaticRasterizationState, Limits::MaxStaticRasterizationStates> static_raster_state_cache;
		StateCache<DepthBlendState, Limits::MaxDepthBlendStates> depth_blend_state_cache;
		StateCache<TileInfo, Limits::MaxTileInfoStates> tile_info_state_cache;

		StreamCache<TriangleSetup, Limits::MaxPrimitives> triangle_setup;
		StreamCache<ScissorState, Limits::MaxPrimitives> scissor_setup;
		StreamCache<AttributeSetup, Limits::MaxPrimitives> attribute_setup;
		StreamCache<DerivedSetup, Limits::MaxPrimitives> derived_setup;
		StreamCache<InstanceIndices, Limits::MaxPrimitives> state_indices;
		StreamCache<SpanInfoOffsets, Limits::MaxPrimitives> span_info_offsets;
		StreamCache<SpanInterpolationJob, Limits::MaxSpanSetups> span_info_jobs;

		std::vector<UploadInfo> tmem_upload_infos;
		unsigned max_shaded_tiles = 0;

		// The part of the picture that all primitives together can touch, in pixels.
		struct Box { int x0 = 1 << 16, y0 = 1 << 16, x1 = -1, y1 = -1; } box;
	} stream;

	//what the last primitive was made of still holds for the next one, unless a command came between that changes it
	struct { InstanceIndices indices; int tile = -1; } last;

private:
	bool tmem_upload_needs_flush(uint32_t addr) const;
	void reset_context();
	bool need_flush() const;
	void update_deduced_height(const TriangleSetup &setup);
	void update_box(const TriangleSetup &setup);
	SpanInfoOffsets allocate_span_jobs(const TriangleSetup &setup);
	DerivedSetup build_derived_attributes(const AttributeSetup &attr) const;
	void build_combiner_constants(DerivedSetup &setup, unsigned cycle) const;
	void deduce_static_texture_state(unsigned tile, unsigned max_lod_level);
	void deduce_noise_state();
	static StaticRasterizationState normalize_static_state(StaticRasterizationState state);
	void fixup_triangle_setup(TriangleSetup &setup) const;
	uint32_t color_bytes_per_pixel() const;
};

class CommandProcessor
{
public:
	void init();
	void enqueue_command(const uint32_t *words);

	Renderer renderer;

	ScissorState scissor_state = {};
	StaticRasterizationState static_state = {};
	DepthBlendState depth_blend = {};
	struct TextureImage
	{
		uint32_t addr;
		uint32_t width;
		TextureFormat fmt;
		TextureSize size;
	} texture_image = {};

private:
#define OP(x) void op_##x(const uint32_t *words)
	OP(fill_triangle); OP(fill_z_buffer_triangle); OP(texture_triangle); OP(texture_z_buffer_triangle);
	OP(shade_triangle); OP(shade_z_buffer_triangle); OP(shade_texture_triangle); OP(shade_texture_z_buffer_triangle);
	OP(texture_rectangle); OP(texture_rectangle_flip); OP(sync_load); OP(sync_pipe);
	OP(sync_tile); OP(sync_full); OP(set_key_gb); OP(set_key_r);
	OP(set_convert); OP(set_scissor); OP(set_prim_depth); OP(set_other_modes);
	OP(load_tlut); OP(set_tile_size); OP(load_block);
	OP(load_tile); OP(set_tile); OP(fill_rectangle); OP(set_fill_color);
	OP(set_fog_color); OP(set_blend_color); OP(set_prim_color); OP(set_env_color);
	OP(set_combine); OP(set_texture_image); OP(set_mask_image); OP(set_color_image);
#undef OP
	void decode_triangle_setup(TriangleSetup &setup, const uint32_t *words) const;
};

class VideoInterface
{
public:
	void set_vi_register(VIRegister reg, uint32_t value) { vi_registers[unsigned(reg)] = value; }
	uint32_t register_value(unsigned n) const { return vi_registers[n]; }
	bool scanout(bool field);
	bool hidden = false; // re-simulated frames are not shown

private:
	struct HorizontalInfo { int32_t h_start, h_start_clamp, h_end_clamp, x_start, x_add, y_start, y_add, y_base; };
	struct HorizontalInfoLines { HorizontalInfo lines[VI_MAX_OUTPUT_SCANLINES]; };
	struct Registers
	{
		int vi_width;
		int vi_offset;
		int v_current_line;
		bool is_pal;
		uint32_t status;
		int init_y_add;
		int h_start_clamp, h_res_clamp;
		int h_start, h_res;
		int v_start, v_res;
		int max_x, max_y;
	};
	Registers decode_vi_registers(HorizontalInfoLines *lines) const;
	uint32_t vi_registers[unsigned(VIRegister::Count)] = {};
	uint32_t frame_count = 0;
	uint32_t last_valid_frame_count = 0;
	bool previous_frame_blank = false;
};

void recorder_init_tables();
}

void rdp_flush(); // records everything decoded so far and submits it
