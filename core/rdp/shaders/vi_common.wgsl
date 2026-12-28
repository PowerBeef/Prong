// VI output: the AA / dither fetch filter, the divot filter, scaling and gamma, following
// paraLLEl-RDP's extract_vram, vi_fetch, vi_divot and vi_scale shaders (MIT, Themaister).
struct VI {
  fb_offset: u32, fb_width: u32, fetch_width: i32, fetch_height: i32,
  status: u32, fetch_bug: u32, divot: u32, rdram_mask: u32,
  v_start: i32, y_add: i32, frame_count: u32, info_base: u32,
  gamma_base: u32, serrate_shift: u32, serrate_mask: i32, serrate_select: i32,
}
@group(0) @binding(7) var<uniform> vi: VI;
const FMT_MASK = 3u;
const FMT_8888 = 3u;
const GAMMA_DITHER = 4u;
const GAMMA_ENABLE = 8u;
const DITHER_FILTER = 0x10000u;
const META_AA = 0x20000u;
const META_SCALE = 0x40000u;
