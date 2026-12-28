//include vi_common
@group(0) @binding(2) var<storage, read> fetched: array<u32>;
@group(0) @binding(3) var<storage, read> state: array<u32>;

@vertex fn vertex(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
  return vec4<f32>(f32((i << 1u) & 2u) * 2.0 - 1.0, f32(i & 2u) * 2.0 - 1.0, 0.0, 1.0);
}

fn texel(x: i32, y: i32, layer: i32) -> vec4<u32> {
  let px = clamp(x, 0, vi.fetch_width - 1);
  let py = clamp(y, 0, vi.fetch_height - 1);
  let w = fetched[u32((layer * vi.fetch_height + py) * vi.fetch_width + px)];
  return (vec4<u32>(w) >> vec4<u32>(0u, 8u, 16u, 24u)) & vec4<u32>(0xffu);
}

fn median(a: vec3<u32>, b: vec3<u32>, c: vec3<u32>) -> vec3<u32> {
  return max(min(a, b), min(max(a, b), c));
}

fn divot(x: i32, y: i32, layer: i32) -> vec3<u32> {
  if (vi.divot == 0u) { return texel(x, y, layer).rgb; }
  let l = texel(x, y, layer);
  let m = texel(x + 1, y, layer);
  let r = texel(x + 2, y, layer);
  if ((l.a & m.a & r.a) == 7u) { return m.rgb; }
  return median(l.rgb, m.rgb, r.rgb);
}

fn vi_lerp(a: vec3<u32>, b: vec3<u32>, l: u32) -> vec3<u32> {
  return (a + (((b - a) * l + 16u) >> vec3<u32>(5u))) & vec3<u32>(0xffu);
}

fn noise(x: u32, y: u32, z: u32) -> u32 {
  var s = vec3<u32>(x, y, z);
  s = ((s >> vec3<u32>(8u)) ^ s.yzx) * 1103515245u;
  s = ((s >> vec3<u32>(8u)) ^ s.yzx) * 1103515245u;
  s = ((s >> vec3<u32>(8u)) ^ s.yzx) * 1103515245u;
  return s.x >> 16u;
}

fn gamma(i: u32) -> u32 { return (state[vi.gamma_base + (i >> 2u)] >> ((i & 3u) * 8u)) & 0xffu; }

@fragment fn fragment(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> {
  var coord = vec2<i32>(pos.xy);
  let b = vi.info_base + u32(coord.y) * 8u;
  let h_start = i32(state[b]);
  let y_base = i32(state[b + 7u]);
  coord.y -= vi.v_start;
  if (coord.x < i32(state[b + 1u]) || coord.x >= i32(state[b + 2u])) { discard; }
  coord.x -= h_start;

  let x = coord.x * i32(state[b + 4u]) + i32(state[b + 3u]);
  let y = (coord.y - y_base) * i32(state[b + 6u]) + i32(state[b + 5u]);
  let bx = x >> 10u;
  let by = y >> 10u;
  var c = divot(bx, by, 0);

  var layer = 0;
  if (vi.fetch_bug != 0u && coord.y != 0 && by == ((y - vi.y_add) >> 10u) && by != ((y + vi.y_add) >> 10u)) { layer = 1; }

  if ((vi.status & META_SCALE) != 0u) {
    let xf = u32(x >> 5u) & 31u;
    let yf = u32(y >> 5u) & 31u;
    let c10 = divot(bx + 1, by, 0);
    let c01 = divot(bx, by + 1, layer);
    let c11 = divot(bx + 1, by + 1, layer);
    c = vi_lerp(vi_lerp(c, c01, yf), vi_lerp(c10, c11, yf), xf);
  }

  let dither = (vi.status & GAMMA_DITHER) != 0u;
  var n = 0u;
  if (dither) { n = noise(u32(coord.x), u32(coord.y), vi.frame_count); }
  if ((vi.status & GAMMA_ENABLE) != 0u) {
    if (dither) {
      c = (c << vec3<u32>(6u)) + vec3<u32>(n & 0x3fu, (n >> 6u) & 0x3fu, ((n >> 9u) & 0x38u) | (n & 7u)) + 256u;
    }
    c = vec3<u32>(gamma(c.r), gamma(c.g), gamma(c.b));
  } else if (dither) {
    c = min(c + ((vec3<u32>(n) >> vec3<u32>(0u, 1u, 2u)) & vec3<u32>(1u)), vec3<u32>(0xffu));
  }
  return vec4<f32>(vec3<f32>(c) / 255.0, 1.0);
}
