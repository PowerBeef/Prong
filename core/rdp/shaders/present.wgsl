// Puts the VI picture on the canvas: 0 smooth, 1 sharp (square pixels with soft edges), 2 scanlines.
struct Present { crop: vec4<f32>, size: vec4<f32>, filter_kind: u32, field: f32, pad: vec2<f32> }
@group(0) @binding(0) var<uniform> p: Present;
@group(0) @binding(1) var picture: texture_2d<f32>;
@group(0) @binding(2) var linear_sampler: sampler;
struct Out { @builtin(position) position: vec4<f32>, @location(0) uv: vec2<f32> }
@vertex fn vertex(@builtin(vertex_index) i: u32) -> Out {
  let q = vec2<f32>(f32((i << 1u) & 2u), f32(i & 2u));
  return Out(vec4<f32>(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0), q);
}
@fragment fn fragment(in: Out) -> @location(0) vec4<f32> {
  let source = p.size.xy; // the picture has 640 columns even when the game draws 320
  var at = p.crop.xy + in.uv * p.crop.zw + vec2<f32>(0.0, p.field);
  if (p.filter_kind != 0u) {
    // flat inside a source pixel, blended only across the width of one screen pixel
    let scale = max(vec2<f32>(1.0), p.pad); let middle = fract(at) - 0.5; let region = 0.5 - 0.5 / scale;
    at = floor(at) + (middle - clamp(middle, -region, region)) * scale + 0.5;
  }
  var c = textureSampleLevel(picture, linear_sampler, at / source, 0.0).rgb;
  if (p.filter_kind == 2u) {
    let line = 0.5 + 0.5 * cos((at.y - 0.5) * 6.2831853); let bright = dot(c, vec3<f32>(0.3, 0.6, 0.1));
    c = c * mix(0.62 + 0.25 * bright, 1.12, line);
  }
  return vec4<f32>(c, 1.0);
}
