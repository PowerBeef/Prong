// Numbers and vectors. Everything that decides the game uses these, so that every device gets the same results.
#pragma once
#define PI 3.14159265f
typedef struct {
  f32 x, y, z;
} V3;
typedef struct { // a place to stand: right, up, forward
  V3 x, y, z;
} Axes;
#define V(a, b, c) ((V3){a, b, c})

#ifdef HOST
static f32 root(f32 v) { return __builtin_sqrtf(v); }
#else
static inline f32 root(f32 v) {
  f32 r;
  __asm__("sqrt.s %0,%1" : "=f"(r) : "f"(v));
  return r;
}
#endif
static inline f32 size(f32 v) { return v < 0 ? -v : v; }
static inline f32 limit(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }
static inline f32 mix(f32 a, f32 b, f32 k) { return a + (b - a) * k; }
static f32 sine(f32 a) { // good to about 0.0001
  f32 t = a * (1 / (2 * PI));
  t -= (f32)(s32)t;
  if (t < 0) t += 1;
  f32 k = t > 0.5f ? t - 0.75f : 0.25f - t; // the quarter that rises, as a cosine around 0
  k = k * k;
  f32 c = 1 - k * (19.7392088f - k * (64.9393940f - k * (85.4568172f - k * 60.2446414f)));
  return t > 0.5f ? -c : c;
}
static inline f32 cosine(f32 a) { return sine(a + PI / 2); }
static f32 angle(f32 y, f32 x) { // of the point x, y
  f32 a = size(x), b = size(y), m = a > b ? a : b;
  if (m < 1e-9f) return 0;
  f32 q = (a < b ? a : b) / m, s = q * q, r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * q + q;
  if (b > a) r = PI / 2 - r;
  if (x < 0) r = PI - r;
  return y < 0 ? -r : r;
}
static inline V3 add(V3 a, V3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 sub(V3 a, V3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 times(V3 a, f32 k) { return V(a.x * k, a.y * k, a.z * k); }
static inline V3 more(V3 a, V3 b, f32 k) { return V(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static inline V3 between(V3 a, V3 b, f32 k) { return more(a, sub(b, a), k); }
static inline f32 dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline f32 length(V3 a) { return root(dot(a, a)); }
static inline V3 unit(V3 a) { return times(a, 1 / (length(a) + 1e-9f)); }
static V3 turned(V3 v, V3 axis, f32 a) { // around an axis of length 1
  f32 c = cosine(a), s = sine(a);
  return add(add(times(v, c), times(cross(axis, v), s)), times(axis, dot(axis, v) * (1 - c)));
}
static inline u32 dice(u32 *s) { // the next random number
  *s ^= *s << 13;
  *s ^= *s >> 17;
  return *s ^= *s << 5;
}
static inline f32 chance(u32 *s) { return (dice(s) >> 8) * (1 / 16777216.0f); } // 0 to 1
