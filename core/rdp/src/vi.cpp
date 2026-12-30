// Video output: register decoding from paraLLEl-RDP's video_interface.cpp.
// Copyright (c) 2020 Themaister, MIT licence.
#include "rdp.hpp"
#include "gpu.hpp"

namespace RDP
{
VideoInterface::Registers VideoInterface::decode_vi_registers(HorizontalInfoLines *lines) const
{
	Registers reg = {};

	// Definitely should not change per scanline ...
	reg.status = vi_registers[unsigned(VIRegister::Control)];
	reg.vi_width = vi_registers[unsigned(VIRegister::Width)] & 0xfff;
	reg.vi_offset = vi_registers[unsigned(VIRegister::Origin)] & 0xffffff;
	reg.v_current_line = vi_registers[unsigned(VIRegister::VCurrentLine)] & 1;
	reg.v_start = (vi_registers[unsigned(VIRegister::VStart)] >> 16) & 0x3ff;

	// It might be possible to change YStart/YAdd per scanline, but it's dubious ...
	int y_start = (vi_registers[unsigned(VIRegister::YScale)] >> 16) & 0xfff;
	int y_add = vi_registers[unsigned(VIRegister::YScale)] & 0xfff;
	reg.init_y_add = y_add;

	// Must be constant for a frame, or things won't make any sense.
	int v_end = vi_registers[unsigned(VIRegister::VStart)] & 0x3ff;
	int v_sync = vi_registers[unsigned(VIRegister::VSync)] & 0x3ff;

	reg.is_pal = unsigned(v_sync) > (VI_V_SYNC_NTSC + 25);

	// Clamp vertical ranges.
	// Restrict the area we might have to scan out to AA buffers as a performance optimization
	// and safety since we iterate over v_start/v_end later.
	int v_end_max = reg.is_pal ? VI_V_END_PAL : VI_V_END_NTSC;
	if (v_end > v_end_max)
		v_end = v_end_max;
	if (reg.v_start > v_end_max)
		reg.v_start = v_end_max;

	int v_start_offset = reg.is_pal ? VI_V_OFFSET_PAL : VI_V_OFFSET_NTSC;
	reg.v_res = (v_end - reg.v_start) >> 1;
	reg.v_start = (reg.v_start - v_start_offset) / 2;

	if (reg.v_start < 0)
	{
		// If YAdd can change per scanline, this won't be correct.
		y_start -= y_add * reg.v_start;
		// v_res is not adjusted here for some reason, but h_res is?
		reg.v_start = 0;
	}

	// Clamp v_res to scanout range.
	reg.v_res = std::min(reg.v_res, int(VI_MAX_OUTPUT_SCANLINES) - reg.v_start);

	// Horizontal shenanigans.
	int h_start_clamp_lo = INT32_MAX;
	int h_end_clamp_hi = 0;
	int h_start_lo = INT32_MAX;
	int h_end_hi = 0;

	reg.max_x = 0;
	bool degenerate_y = reg.v_res <= 0;

	// Clear out degenerate lines.
	if (lines)
	{
		if (degenerate_y)
		{
			for (auto &line : lines->lines)
				line = {};
		}
		else
		{
			for (int line = 0; line < reg.v_start; line++)
				lines->lines[line] = {};
			for (int line = reg.v_start + reg.v_res; line < int(VI_MAX_OUTPUT_SCANLINES); line++)
				lines->lines[line] = {};
		}
	}

	const auto analyze_line = [&](int x_start, int x_add, int h_start, int h_end, HorizontalInfo *line) {
		// Clamp horizontal region to [0, 640].
		bool left_clamp = false;
		bool right_clamp = false;

		h_start -= reg.is_pal ? VI_H_OFFSET_PAL : VI_H_OFFSET_NTSC;
		h_end -= reg.is_pal ? VI_H_OFFSET_PAL : VI_H_OFFSET_NTSC;

		if (h_start < 0)
		{
			x_start -= x_add * h_start;
			h_start = 0;
			// Reference weirdness that doesn't really make sense.
			left_clamp = true;
		}

		if (h_end > VI_SCANOUT_WIDTH)
		{
			h_end = VI_SCANOUT_WIDTH;
			// Reference weirdness that doesn't really make sense.
			right_clamp = true;
		}

		int h_start_clamp = h_start + (left_clamp ? 0 : 8);
		int h_end_clamp = h_end - (right_clamp ? 0 : 7);

		// Effectively, these are bounding boxes.
		int h_res = h_end - h_start;
		int max_x = (x_start + h_res * x_add) >> 10;
		reg.max_x = std::max(reg.max_x, max_x);
		h_start_lo = std::min(h_start_lo, h_start);
		h_end_hi = std::max(h_end_hi, h_end);
		h_start_clamp_lo = std::min(h_start_clamp_lo, h_start_clamp);
		h_end_clamp_hi = std::max(h_end_clamp_hi, h_end_clamp);

		if (line)
		{
			auto &l = *line;
			l.h_start = h_start;
			l.h_start_clamp = h_start_clamp;
			l.h_end_clamp = h_end_clamp;
			l.x_start = x_start;
			l.x_add = x_add;
			l.y_start = y_start;
			l.y_add = y_add;
			l.y_base = 0; // TODO: If we start adjusting YAdd per scanline, we'll need to begin a new base region.
		}
	};

	if (true)
	{
		int x_start = (vi_registers[unsigned(VIRegister::XScale)] >> 16) & 0xfff;
		int x_add = vi_registers[unsigned(VIRegister::XScale)] & 0xfff;
		int h_start = (vi_registers[unsigned(VIRegister::HStart)] >> 16) & 0x3ff;
		int h_end = vi_registers[unsigned(VIRegister::HStart)] & 0x3ff;

		HorizontalInfo line_info;

		// Need to make sure we update bounding box state for X at least.
		// This is treated as a degenerate frame, not necessarily invalid frame (null handle).
		// This is to have same behavior as reference.
		analyze_line(x_start, x_add, h_start, h_end, &line_info);

		if (lines)
			for (int line = reg.v_start; line < reg.v_start + reg.v_res; line++)
				lines->lines[line] = line_info;
	}

	// Effectively, these are bounding boxes.
	reg.max_y = (y_start + reg.v_res * y_add) >> 10;
	reg.h_start = h_start_lo;
	reg.h_res = h_end_hi - h_start_lo;
	reg.h_start_clamp = h_start_clamp_lo;
	reg.h_res_clamp = h_end_clamp_hi - h_start_clamp_lo;

	// The basic formula is that a frame is counted with an active horizontal range of
	// X(range) = [H_OFFSET, H_OFFSET + H_RES], giving 640 output pixels per line.
	// Similarly, vertical scanout has an active range of Y(range) = [V_OFFSET, V_OFFSET + V_RES].
	// Y is counted in terms of interlaced lines (i.e. 480 and 576).
	// We will scan out half of these per field (e.g. 240p or 480i for NTSC).
	// The HStart and VStart registers are used to signal where on screen we render.
	// HStart and VStart registers might carve out a portion of the screen, or use a larger one,
	// the active area on screen is an intersection of the VI register state and the X(range)/Y(range).
	// When the X counter hits HStart, we begin computing the X coordinate we want to sample based on
	// X(sample) = XStart + XAdd * (X - HStart).
	// Similarly, Y(sample) = YStart + YAdd * (Y - (VStart >> 1)), YAdd increments once per scanline.
	// We always normalize the interpolations to be progressive.
	// Interlacing just shifts positions on screen after the fact.
	//
	// VRAM(X, Y) is fetched with any post-processing required, looking at neighboring VRAM pixels.
	// For this reason, we compute the maximum X and Y we might access, and build an X x Y image
	// which is already preprocessed with AA, Divot filters, etc.
	// The final scaling pass interpolates that result.
	// The mental model here is that the VI could have a line buffer to keep some scanlines in cache to support the
	// processing. XStart/YStart registers just control how fast we iterate through these lines,
	// which implements scaling effects.
	//
	// As another weird quirk, it seems like we need to account for a
	// 8 pixel guard band horizontally (reg.left_clamp / reg.right_clamp)
	// if we begin scanout inside the active region for whatever reason.
	// This is to match reference.

	return reg;
}

// Matches struct VI in vi_common.wgsl.
struct VIUniforms
{
	uint32_t fb_offset, fb_width; int32_t fetch_width, fetch_height;
	uint32_t status, fetch_bug, divot, rdram_mask;
	int32_t v_start, y_add; uint32_t frame_count, info_base;
	uint32_t gamma_base, serrate_shift; int32_t serrate_mask, serrate_select;
};

// The picture that the GPU has made last. Many games draw 20 or 30 pictures a second, so the same one often comes again.
static struct
{
	uint32_t registers[9];
	bool visible;
} last_picture;

static void blank()
{
	gpu_blank();
	last_picture.visible = false;
}

// Returns false when the picture is blank.
bool VideoInterface::scanout(bool field)
{
	set_vi_register(VIRegister::VCurrentLine, field);

	HorizontalInfoLines lines;
	auto regs = decode_vi_registers(&lines);

	if (regs.vi_offset == 0)
	{
		if (!hidden)
			blank();
		return false;
	}

	bool aa = (regs.status & VI_CONTROL_AA_MODE_MASK) < VI_CONTROL_AA_MODE_RESAMP_ONLY_BIT;
	bool bilinear = (regs.status & VI_CONTROL_AA_MODE_MASK) < VI_CONTROL_AA_MODE_RESAMP_REPLICATE_BIT;
	regs.status &= ~(VI_CONTROL_AA_MODE_MASK | VI_CONTROL_META_AA_BIT | VI_CONTROL_META_SCALE_BIT);
	if (aa)
		regs.status |= VI_CONTROL_META_AA_BIT;
	if (bilinear)
		regs.status |= VI_CONTROL_META_SCALE_BIT;

	bool is_blank = (regs.status & VI_CONTROL_TYPE_RGBA5551_BIT) == 0;
	if (is_blank && previous_frame_blank)
	{
		frame_count++;
		if (!hidden)
			blank();
		return false;
	}
	regs.status |= VI_CONTROL_TYPE_RGBA5551_BIT;
	previous_frame_blank = is_blank;

	if (regs.h_res <= 0 || regs.h_start >= VI_SCANOUT_WIDTH)
	{
		frame_count++;
		// Some games strobe an invalid state and expect the picture to stay.
		if (frame_count - last_valid_frame_count >= 4 && !hidden)
			blank();
		return false;
	}
	last_valid_frame_count = frame_count;
	if (hidden)
	{
		frame_count++;
		return true;
	}

	bool divot = (regs.status & VI_CONTROL_DIVOT_ENABLE_BIT) != 0;
	bool wide = (regs.status & VI_CONTROL_TYPE_MASK) == VI_CONTROL_TYPE_RGBA8888_BIT;
	unsigned pixel_size = wide ? 4 : 2;
	int height = int((regs.is_pal ? VI_V_RES_PAL : VI_V_RES_NTSC) >> 1);

	VIUniforms u = {};
	u.fb_offset = uint32_t(regs.vi_offset) / pixel_size;
	u.fb_width = uint32_t(regs.vi_width);
	u.fetch_width = std::clamp(regs.max_x + 3 + int(divot) * 2, 1, 1024);
	u.fetch_height = std::clamp(regs.max_y + 2, 1, 1024);
	u.status = regs.status;
	u.fetch_bug = regs.init_y_add < 1024;
	u.divot = divot;
	u.rdram_mask = Memory::size - 1;
	u.v_start = regs.v_start;
	u.y_add = regs.init_y_add;
	u.frame_count = frame_count;
	u.gamma_base = GammaTableBase;

	int border = 3 + 2 * regs.vi_width;
	int first = std::max(0, int(u.fb_offset) - border) * int(pixel_size);
	int pixels = (u.fetch_height + 4) * regs.vi_width + u.fetch_width + 2 * border;
	bool degenerate = regs.v_res <= 0;

	recorder.reserve(sizeof(lines) + 4096);
	bool same = false;
	if (!degenerate)
	{
		uint32_t start = uint32_t(first) & (Memory::size - 1), bytes = uint32_t(pixels) * pixel_size;
		recorder.use_range(start, bytes);
		same = recorder.watch(start, bytes);
	}
	const uint32_t registers[] = {
		vi_registers[unsigned(VIRegister::Control)], vi_registers[unsigned(VIRegister::Origin)], vi_registers[unsigned(VIRegister::Width)],
		vi_registers[unsigned(VIRegister::VCurrentLine)], vi_registers[unsigned(VIRegister::VSync)], vi_registers[unsigned(VIRegister::HStart)],
		vi_registers[unsigned(VIRegister::VStart)], vi_registers[unsigned(VIRegister::XScale)], vi_registers[unsigned(VIRegister::YScale)] };
	static_assert(sizeof(registers) == sizeof(last_picture.registers));
	same = same && !memcmp(registers, last_picture.registers, sizeof(registers));
	memcpy(last_picture.registers, registers, sizeof(registers));
	// (with dithering, the noise is another one every time)
	if (same && last_picture.visible && !(u.status & VI_CONTROL_GAMMA_DITHER_ENABLE_BIT))
	{
		frame_count++;
		return true;
	}
	last_picture.visible = true;
	recorder.flush_uploads();
	u.info_base = recorder.push(&lines, sizeof(lines));
	uint32_t offset = recorder.add_uniforms(&u, sizeof(u));

	recorder.note_pass();
	gpu_scanout(offset, degenerate || same ? 0 : u.fetch_width, u.fetch_height, regs.h_start, regs.v_start,
	            regs.h_res, degenerate ? 0 : regs.v_res, height,
	            (regs.status & VI_CONTROL_SERRATE_BIT) ? 1 + (regs.v_current_line == 0) : 0);
	recorder.submit();
	frame_count++;
	return true;
}
}
