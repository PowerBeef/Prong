// Collects the data of a batch of RDP passes in one arena, keeps the CPU and GPU copies of
// RDRAM coherent page by page, and hands both to WebGPU.
#include "rdp.hpp"
#include "gpu.hpp"
#include "luts.hpp"
#if defined(RDP_TRACE)
void trace_flushed_hook();
#define trace_flushed trace_flushed_hook
#endif

namespace RDP
{
Recorder recorder;

namespace Memory
{
uint8_t *owner, *rdram, *hidden;
unsigned size;
void (*before_gpu_write)(unsigned first, unsigned count);
void (*after_gpu_write)(unsigned first, unsigned count);
#if defined(RDP_TRACE)
void (*on_upload)(unsigned first, unsigned count);
#endif
static bool newer_on_cpu(unsigned page) { return owner[page] == OwnedByCPU || owner[page] == OwnedByCPUSaved; }
}

static_assert(DynamicBase == 0x3140); // Recorder::top starts here
alignas(16) static uint32_t arena[StateBytes / 4];
alignas(16) static uint8_t uniform_arena[MaxUniforms * UniformStride];

// 1 / w for the texture coordinates: a value, and how it goes on to the next one.
static const int16_t perspective_table[64][2] = {
	{0x4000, -252 * 4}, {0x3f04, -244 * 4}, {0x3e10, -238 * 4}, {0x3d22, -230 * 4}, {0x3c3c, -223 * 4}, {0x3b5d, -218 * 4}, {0x3a83, -210 * 4}, {0x39b1, -205 * 4},
	{0x38e4, -200 * 4}, {0x381c, -194 * 4}, {0x375a, -189 * 4}, {0x369d, -184 * 4}, {0x35e5, -179 * 4}, {0x3532, -175 * 4}, {0x3483, -170 * 4}, {0x33d9, -166 * 4},
	{0x3333, -162 * 4}, {0x3291, -157 * 4}, {0x31f4, -155 * 4}, {0x3159, -150 * 4}, {0x30c3, -147 * 4}, {0x3030, -143 * 4}, {0x2fa1, -140 * 4}, {0x2f15, -137 * 4},
	{0x2e8c, -134 * 4}, {0x2e06, -131 * 4}, {0x2d83, -128 * 4}, {0x2d03, -125 * 4}, {0x2c86, -123 * 4}, {0x2c0b, -120 * 4}, {0x2b93, -117 * 4}, {0x2b1e, -115 * 4},
	{0x2aab, -113 * 4}, {0x2a3a, -110 * 4}, {0x29cc, -108 * 4}, {0x2960, -106 * 4}, {0x28f6, -104 * 4}, {0x288e, -102 * 4}, {0x2828, -100 * 4}, {0x27c4, -98 * 4},
	{0x2762, -96 * 4}, {0x2702, -94 * 4}, {0x26a4, -92 * 4}, {0x2648, -91 * 4}, {0x25ed, -89 * 4}, {0x2594, -87 * 4}, {0x253d, -86 * 4}, {0x24e7, -85 * 4},
	{0x2492, -83 * 4}, {0x243f, -81 * 4}, {0x23ee, -80 * 4}, {0x239e, -79 * 4}, {0x234f, -77 * 4}, {0x2302, -76 * 4}, {0x22b6, -74 * 4}, {0x226c, -74 * 4},
	{0x2222, -72 * 4}, {0x21da, -71 * 4}, {0x2193, -70 * 4}, {0x214d, -69 * 4}, {0x2108, -67 * 4}, {0x20c5, -67 * 4}, {0x2082, -65 * 4}, {0x2041, -65 * 4}};

void recorder_init_tables()
{
	memcpy(arena + BlenderTableBase, blender_lut, sizeof(blender_lut));
	memcpy(arena + GammaTableBase, gamma_table, sizeof(gamma_table));
	memcpy(arena + PerspectiveTableBase, perspective_table, sizeof(perspective_table));
	static_assert(GammaTableBase * 4 + sizeof(gamma_table) <= PerspectiveTableBase * 4);
	static_assert(PerspectiveTableBase * 4 + sizeof(perspective_table) <= DynamicBase * 4);
	gpu_submit(arena, DynamicBase * 4, DynamicBase * 4, uniform_arena, 0);
}

void Recorder::reserve(uint32_t bytes)
{
	if (top * 4 + bytes > StateBytes || uniforms + 2 > MaxUniforms)
		submit();
}

uint32_t Recorder::push(const void *data, uint32_t bytes)
{
	reserve(bytes);
	uint32_t base = top;
	memcpy(arena + base, data, bytes);
	top += (bytes + 3) >> 2;
	return base;
}

uint32_t Recorder::add_uniforms(const void *data, uint32_t bytes)
{
	uint32_t offset = uniforms++ * UniformStride;
	memcpy(uniform_arena + offset, data, bytes);
	return offset;
}

void Recorder::submit()
{
	if (!recorded)
		return;
	gpu_submit(arena, DynamicBase * 4, top * 4, uniform_arena, uniforms * UniformStride);
	top = DynamicBase;
	uniforms = 0;
	recorded = false;
	passes = 0;
}

void Recorder::drop()
{
	top = DynamicBase;
	uniforms = passes = 0;
	recorded = false;
}

void Recorder::upload_pages(uint32_t page, uint32_t count)
{
	using namespace Memory;
	// Hidden bits: one byte per halfword on the CPU, two bits per halfword on the GPU.
	constexpr uint32_t hidden_words = PageSize / 32;
	reserve(count * (PageSize + hidden_words * 4));
	uint32_t base = push(rdram + page * PageSize, count * PageSize);
	uint32_t hidden_base = top;
	const uint8_t *source = hidden + page * (PageSize / 2);
	for (uint32_t i = 0; i < count * hidden_words; i++, source += 16)
	{
		// Four bytes at a time: gather the low two bits of each into one byte.
		uint32_t word = 0;
		for (unsigned k = 0; k < 4; k++)
		{
			uint32_t b;
			memcpy(&b, source + k * 4, 4);
			b &= 0x03030303;
			word |= ((b | b >> 6 | b >> 12 | b >> 18) & 0xff) << (k * 8);
		}
		arena[top++] = word;
	}
	gpu_copy(base, page * PageSize, count * PageSize, hidden_base);
	recorded = true;
	memset(owner + page, Shared, count);
#if defined(RDP_TRACE)
	if (on_upload)
		on_upload(page, count);
#endif
}

void Recorder::use_range(uint32_t addr, uint32_t bytes)
{
	using namespace Memory;
	if (!bytes)
		return;
	addr &= size - 1;
	uint32_t first = addr >> PageBits;
	uint32_t last = std::min(size - 1, addr + bytes - 1) >> PageBits;
	for (uint32_t page = first; page <= last; page++)
	{
		if (!newer_on_cpu(page))
			continue;
		// one copy may run over a few pages that are the same on both sides
		uint32_t count = 1;
		for (uint32_t next = 1, gap = 0; page + next <= last && next < 4096 && gap < 32; next++)
		{
			if (newer_on_cpu(page + next))
				count = next + 1, gap = 0;
			else if (owner[page + next] == Shared)
				gap++;
			else
				break;
		}
		upload_pages(page, count);
		page += count;
	}
}

void Recorder::announce_write(uint32_t addr, uint32_t bytes)
{
	using namespace Memory;
	if (!bytes)
		return;
	addr &= size - 1;
	uint32_t first = addr >> PageBits;
	before_gpu_write(first, (std::min(size - 1, addr + bytes - 1) >> PageBits) - first + 1);
	recorded = true;
}

void Recorder::mark_written(uint32_t addr, uint32_t bytes)
{
	using namespace Memory;
	if (!bytes)
		return;
	addr &= size - 1;
	uint32_t first = addr >> PageBits;
	uint32_t last = std::min(size - 1, addr + bytes - 1) >> PageBits;
	memset(owner + first, OwnedByGPU, last - first + 1);
	after_gpu_write(first, last - first + 1);
}

void Renderer::init()
{
	rdram_size = Memory::size;
	fb = {};
	constants = {};
	for (auto &tile : tiles)
		tile = {};
	base_primitive_index = 0;
	stream.scissor_state = {};
	stream.static_raster_state = {};
	stream.depth_blend_state = {};
	reset_context();
	tmem_instance_stale = true;
}

void Renderer::flush_queues()
{
	auto &s = stream;
	uint32_t uploads = uint32_t(s.tmem_upload_infos.size());
	if (!uploads && s.span_info_jobs.empty())
	{
		base_primitive_index += s.triangle_setup.size();
		reset_context();
		return;
	}

	uint32_t color_bytes = get_byte_size_for_bound_color_framebuffer();
	uint32_t depth_bytes = get_byte_size_for_bound_depth_framebuffer();
	bool draws = !s.span_info_jobs.empty() && fb.width && fb.deduced_height;
	if (draws)
	{
		recorder.use_range(fb.addr, color_bytes);
		recorder.use_range(fb.depth_addr, depth_bytes);
		if (Memory::before_gpu_write)
		{
			recorder.announce_write(fb.addr, color_bytes);
			if (fb.depth_write_pending)
				recorder.announce_write(fb.depth_addr, depth_bytes);
		}
	}

	// One reservation, so that the bases below all belong to the same submission.
	recorder.reserve(256 << 10);

	Globals g = {};
	uint32_t primitives = s.triangle_setup.size();
	g.fb_width = fb.width;
	g.fb_height = fb.deduced_height;
	g.fb_fmt = uint32_t(fb.fmt);
	g.color_depth_alias = fb.addr == fb.depth_addr;
	g.primitive_count = primitives;
	g.group_mask = (1u << ((primitives + 31) / 32)) - 1;
	g.base_primitive_index = base_primitive_index;
	g.rdram_mask = uint32_t(rdram_size) - 1;
	g.fb_depth_addr_index = fb.depth_addr >> 1;
	switch (fb.fmt)
	{
	case FBFormat::I4: g.fb_addr_index = fb.addr; break;
	case FBFormat::I8: g.fb_addr_index = fb.addr; g.fb_size = 1; g.dx_mask = ~7u; g.dx_shift = 3; break;
	case FBFormat::RGBA5551:
	case FBFormat::IA88: g.fb_addr_index = fb.addr >> 1; g.fb_size = 2; g.dx_mask = ~3u; g.dx_shift = 2; break;
	case FBFormat::RGBA8888: g.fb_addr_index = fb.addr >> 2; g.fb_size = 4; g.dx_mask = ~1u; g.dx_shift = 1; break;
	}

	const auto push = [](const auto &cache) { return recorder.push(cache.data(), cache.byte_size()); };
	g.num_uploads = uploads;
	g.uploads_base = uploads ? recorder.push(s.tmem_upload_infos.data(), uploads * sizeof(UploadInfo)) : 0;
	if (draws)
	{
		g.jobs_base = push(s.span_info_jobs);
		g.triangle_base = push(s.triangle_setup);
		g.attribute_base = push(s.attribute_setup);
		g.derived_base = push(s.derived_setup);
		g.scissor_base = push(s.scissor_setup);
		g.raster_base = push(s.static_raster_state_cache);
		g.blend_base = push(s.depth_blend_state_cache);
		g.indices_base = push(s.state_indices);
		g.tiles_base = push(s.tile_info_state_cache);
		g.offsets_base = push(s.span_info_offsets);
		g.lut_base = BlenderTableBase;
		g.jobs_count = s.span_info_jobs.size();
	}

	uint32_t raster = 0, blend = 0, textures = 0;
	if (draws)
	{
		for (uint32_t i = 0; i < s.static_raster_state_cache.size(); i++)
			raster |= s.static_raster_state_cache.data()[i].flags;
		for (uint32_t i = 0; i < s.depth_blend_state_cache.size(); i++)
		{
			const DepthBlendState &state = s.depth_blend_state_cache.data()[i];
			blend |= (state.flags & 0xffff) | 0x10000u << (uint32_t(state.z_mode) & 3);
		}
		if (raster & (RASTERIZATION_USES_TEXEL0_BIT | RASTERIZATION_USES_TEXEL1_BIT | RASTERIZATION_USES_PIPELINED_TEXEL1_BIT | RASTERIZATION_COPY_BIT))
			for (uint32_t i = 0; i < s.tile_info_state_cache.size(); i++)
			{
				const TileInfo &tile = s.tile_info_state_cache.data()[i];
				textures |= 1u << ((uint32_t(tile.meta.fmt) & 7) * 4 + (uint32_t(tile.meta.size) & 3));
			}
	}

	uint32_t offset = recorder.add_uniforms(&g, sizeof(g));
	bool update_tmem = uploads || (draws && tmem_instance_stale);
	recorder.note_pass();
	gpu_pass(offset, update_tmem, draws ? g.jobs_count : 0,
	         (primitives + 31) / 32, (fb.width + 63) / 64, (fb.deduced_height + 31) / 32,
	         (fb.width + 7) / 8, (fb.deduced_height + 7) / 8, raster, blend, textures, g.fb_fmt | g.color_depth_alias << 4);
	if (update_tmem)
		tmem_instance_stale = uploads != 0;

	if (draws)
	{
		recorder.mark_written(fb.addr, color_bytes);
		if (fb.depth_write_pending)
			recorder.mark_written(fb.depth_addr, depth_bytes);
	}

	base_primitive_index += primitives;
	reset_context();
#if defined(RDP_TRACE)
	trace_flushed();
#endif
	if (recorder.note_submitted_pass() >= 12)
		recorder.submit();
}
}

