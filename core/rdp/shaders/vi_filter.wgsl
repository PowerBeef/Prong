//include vi_common
@group(0) @binding(0) var<storage, read> vram: array<u32>;
@group(0) @binding(1) var<storage, read> hidden: array<u32>;
@group(0) @binding(2) var<storage, read_write> fetched: array<u32>;

fn fetch_color(x: i32, y: i32) -> vec4<u32> {
  let linear = u32(y * i32(vi.fb_width) + x + i32(vi.fb_offset));
  var color: vec4<u32>;
  if ((vi.status & FMT_MASK) == FMT_8888) {
    let word = vram[linear & (vi.rdram_mask >> 2u)];
    color = (vec4<u32>(word) >> vec4<u32>(24u, 16u, 8u, 5u)) & vec4<u32>(0xffu, 0xffu, 0xffu, 7u);
  } else {
    let i = linear & (vi.rdram_mask >> 1u);
    let word = (vram[i >> 1u] >> ((1u - (i & 1u)) * 16u)) & 0xffffu;
    let h = (hidden[i >> 4u] >> ((i & 15u) * 2u)) & 3u;
    color = vec4<u32>((word >> 8u) & 0xf8u, (word >> 3u) & 0xf8u, (word << 2u) & 0xf8u, ((word & 1u) << 2u) | h);
  }
  if ((vi.status & META_AA) == 0u) { color.a = 7u; }
  return color;
}

struct Range { lo: vec3<u32>, hi: vec3<u32>, lo2: vec3<u32>, hi2: vec3<u32> }

fn check_neighbor(c: vec4<u32>, r: ptr<function, Range>) {
  if (c.a == 7u) {
    (*r).lo2 = min((*r).lo2, max(c.rgb, (*r).lo));
    (*r).hi2 = max((*r).hi2, min(c.rgb, (*r).hi));
    (*r).lo = min(c.rgb, (*r).lo);
    (*r).hi = max(c.rgb, (*r).hi);
  }
}

fn blend_background(mid: vec4<u32>, r: Range) -> vec3<u32> {
  let offset = r.lo2 + r.hi2 - (mid.rgb << vec3<u32>(1u));
  let coeff = 7u - mid.a;
  return (mid.rgb + (((offset * coeff) + 4u) >> vec3<u32>(3u))) & vec3<u32>(0xffu);
}

fn dither_step(c: vec4<u32>, base: vec3<i32>) -> vec3<i32> {
  return clamp(vec3<i32>(c.rgb >> vec3<u32>(3u)) - base, vec3<i32>(-1), vec3<i32>(1));
}

fn pack(c: vec3<u32>, a: u32) -> u32 { return c.r | (c.g << 8u) | (c.b << 16u) | (a << 24u); }

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) id: vec3<u32>) {
  if (i32(id.x) >= vi.fetch_width || i32(id.y) >= vi.fetch_height) { return; }
  let x = i32(id.x) - i32(vi.divot);
  let y = i32(id.y);
  let mid = fetch_color(x, y);
  let bug = vi.fetch_bug != 0u;
  var color = mid.rgb;
  var color_bug = mid.rgb;

  if (mid.a != 7u) {
    var r = Range(mid.rgb, mid.rgb, mid.rgb, mid.rgb);
    let to_left = fetch_color(x - 2, y);
    let to_right = fetch_color(x + 2, y);
    check_neighbor(fetch_color(x - 1, y - 1), &r);
    check_neighbor(fetch_color(x + 1, y - 1), &r);
    check_neighbor(to_left, &r);
    check_neighbor(to_right, &r);
    var b = r;
    check_neighbor(fetch_color(x - 1, y + 1), &r);
    check_neighbor(fetch_color(x + 1, y + 1), &r);
    if (bug) {
      check_neighbor(to_left, &b);
      check_neighbor(to_right, &b);
      r.lo2 = select(r.lo2, r.lo, mid.rgb == r.lo);
      r.hi2 = select(r.hi2, r.hi, mid.rgb == r.hi);
      b.lo2 = select(b.lo2, b.lo, mid.rgb == b.lo);
      b.hi2 = select(b.hi2, b.hi, mid.rgb == b.hi);
      color_bug = blend_background(mid, b);
    }
    color = blend_background(mid, r);
  } else if ((vi.status & DITHER_FILTER) != 0u) {
    let base = vec3<i32>(mid.rgb >> vec3<u32>(3u));
    let left = dither_step(fetch_color(x - 1, y), base);
    let right = dither_step(fetch_color(x + 1, y), base);
    let sum = dither_step(fetch_color(x - 1, y - 1), base) + dither_step(fetch_color(x, y - 1), base) +
              dither_step(fetch_color(x + 1, y - 1), base) + left + right;
    let below = dither_step(fetch_color(x - 1, y + 1), base) + dither_step(fetch_color(x, y + 1), base) +
                dither_step(fetch_color(x + 1, y + 1), base);
    let top = mid.rgb & vec3<u32>(0xf8u);
    color = vec3<u32>(vec3<i32>(top) + sum + below) & vec3<u32>(0xffu);
    color_bug = vec3<u32>(vec3<i32>(top) + sum + left + right) & vec3<u32>(0xffu);
  }

  let index = id.y * u32(vi.fetch_width) + id.x;
  fetched[index] = pack(color, mid.a);
  if (bug) { fetched[u32(vi.fetch_width * vi.fetch_height) + index] = pack(color_bug, mid.a); }
}
