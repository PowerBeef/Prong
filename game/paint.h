// Pictures: everything is calculated when the game starts or a track is opened.
#pragma once
static inline u16 ink(f32 r, f32 g, f32 b) { // 0 to 255
  return (u32)limit(r, 0, 255) >> 3 << 11 | (u32)limit(g, 0, 255) >> 3 << 6 | (u32)limit(b, 0, 255) >> 3 << 1 | 1;
}
static u32 scramble(u32 x, u32 y) {
  u32 h = x * 374761393u + y * 668265263u;
  h = (h ^ h >> 13) * 1274126177u;
  return h ^ h >> 16;
}
static f32 noiseAt(f32 x, f32 y, int wrap, u32 seed) { // smooth, 0 to 1, repeats after wrap steps
  s32 i = (s32)(x + 64) - 64, k = (s32)(y + 64) - 64;
  f32 a = eased(x - i), b = eased(y - k), v[4];
  for (int n = 0; n < 4; n++) v[n] = (scramble((u32)(i + (n & 1)) % wrap + seed * 57, (u32)(k + (n >> 1)) % wrap) & 0xffff) * (1 / 65535.0f);
  return mix(mix(v[0], v[1], a), mix(v[2], v[3], a), b);
}
static f32 cloudy(f32 x, f32 y, int wrap, u32 seed) { // several sizes of it
  f32 v = 0, k = 0.5f;
  for (int n = 0; n < 4; n++, x *= 2, y *= 2, wrap *= 2, k *= 0.5f) v += noiseAt(x, y, wrap, seed + n) * k;
  return v;
}
static f32 cracks(f32 x, f32 y, int wrap, u32 seed) { // how much nearer the nearest of many points is than the next: 0 on the lines between them
  f32 one = 9, two = 9;
  int i = x, k = y;
  for (int n = 0; n < 9; n++) {
    int a = i + n % 3 - 1, b = k + n / 3 - 1;
    u32 h = scramble((u32)(a + wrap) % wrap + seed, (u32)(b + wrap) % wrap);
    f32 dx = a + (h & 255) * (1 / 255.0f) - x, dy = b + (h >> 8 & 255) * (1 / 255.0f) - y, d = root(dx * dx + dy * dy);
    if (d < one)
      two = one, one = d;
    else if (d < two)
      two = d;
  }
  return two - one;
}
// Pictures of 32 by 32 dots followed by their smaller copies, for things that go far away.
enum { Mips = 1024 + 256 + 64 + 16 };
static void shrink(u16 *t) {
  for (int n = 32; n > 4; n >>= 1) {
    u16 *to = t + n * n;
    for (int y = 0; y < n / 2; y++)
      for (int x = 0; x < n / 2; x++) {
        const u16 *q = t + y * 2 * n + x * 2;
        u32 r = 2, g = 2, b = 2;
        for (int k = 0; k < 4; k++) {
          u16 c = q[(k & 1) + (k >> 1) * n];
          r += c >> 11;
          g += c >> 6 & 31;
          b += c >> 1 & 31;
        }
        to[y * n / 2 + x] = r >> 2 << 11 | g >> 2 << 6 | b >> 2 << 1 | 1;
      }
    t = to;
  }
}
static void mipPicture(const u16 *t) { // tiles 0 to 3
  for (int n = 0; n < 4; n++) {
    picture(n, t, RGBA16, 5 - n, 5 - n, Repeat, n);
    t += 1 << (10 - 2 * n);
  }
}

static u16 glassPictures[8][1024] ALIGNED, roadPicture[Mips] ALIGNED;
static u16 shinePicture[32 * 32] ALIGNED; // what glass reflects: brightness and how much of it
static u8 blobPicture[32 * 32] ALIGNED;   // a soft round spot
static u8 cloudPicture[32 * 64] ALIGNED;  // brightness and how much of it
static u8 arrowPicture[32 * 32] ALIGNED;  // arrows that show the way

static const u8 glassColours[8][3][3] = { // two colours of the swirl, and the glass
    {{255, 255, 255}, {40, 120, 255}, {20, 60, 200}},  {{255, 220, 90}, {255, 70, 50}, {190, 20, 30}},    {{240, 255, 150}, {60, 210, 90}, {10, 120, 60}},
    {{255, 255, 200}, {255, 180, 30}, {220, 110, 10}}, {{255, 210, 255}, {210, 90, 255}, {110, 30, 190}}, {{190, 255, 255}, {40, 210, 220}, {10, 120, 150}},
    {{255, 200, 220}, {255, 90, 160}, {200, 30, 110}}, {{255, 255, 255}, {120, 130, 150}, {40, 45, 60}}};
static void paintGlass(void) {
  for (int n = 0; n < 8; n++)
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) {
        f32 u = (x - 15.5f) / 15, v = (y - 15.5f) / 15, r = root(u * u + v * v), a = angle(v, u), k;
        const u8(*c)[3] = glassColours[n];
        f32 swirl = a + r * (n & 1 ? 2.6f : -2.2f);
        if (n == 0 || n == 5)
          k = sine(swirl * 2) * 2.5f + 0.4f;                                     // two blades
        else if (n == 1)
          k = (0.62f + 0.3f * cosine(a * 5)) * 2.4f - r * 3.2f;                       // a star
        else if (n == 2)
          k = sine(swirl * 3) * 3;                                                    // three blades
        else if (n == 3)
          k = sine(u * 9 + sine(v * 4) * 1.2f) * 3;                                   // stripes
        else if (n == 4)
          k = 3 - size(r - 0.55f) * 14;                                               // a ring
        else if (n == 6)
          k = (0.5f + 0.22f * size(sine(a * 2.5f + 0.8f))) * 5 - r * 5;               // a flower
        else
          k = (cloudy(u * 2 + 4, v * 2 + 4, 8, 9) - 0.48f) * 14 + sine(swirl * 2);                // smoke
        k = limit(k * 0.5f + 0.5f, 0, 1);
        f32 deep = limit(1.25f - r * 0.5f, 0, 1.2f);
        f32 o[3];
        for (int i = 0; i < 3; i++) o[i] = (k > 0.5f ? mix(c[1][i], c[0][i], k * 2 - 1) : mix(c[2][i], c[1][i], k * 2)) * deep;
        glassPictures[n][y * 32 + x] = ink(o[0], o[1], o[2]);
      }
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 32; x++) {
      f32 u = (x - 15.5f) / 15.5f, v = (y - 15.5f) / 15.5f, r = root(u * u + v * v), z = root(limit(1 - r * r, 0, 1));
      f32 wu = (u + 0.37f - v * 0.12f) * 4.4f, wv = (v + 0.45f) * 5,
          window = limit(2.2f - (wu * wu * wu * wu + wv * wv * wv * wv) * 1.5f, 0, 1); // the sky through a window
      f32 rim = limit((r - 0.72f) * 3.2f, 0, 1), low = limit(v * 1.6f - 0.5f, 0, 1) * limit(1.5f - r * 1.1f, 0, 1);
      f32 spark = limit(1.3f - root((u + 0.3f) * (u + 0.3f) + (v + 0.3f) * (v + 0.3f)) * 2.2f, 0, 1);
      f32 a = limit(window * 0.95f + rim * 0.5f + low * 0.3f + spark * spark * 0.4f, 0, 1) * (r < 1.03f);
      f32 i = limit(0.75f + window + low * 0.3f - (v > 0 ? rim * 0.35f : 0), 0, 1);
      shinePicture[y * 32 + x] = (u32)(i * 255) << 8 | (u32)(a * 255);
      f32 b = limit(1 - root(u * u + v * v), 0, 1);
      blobPicture[y * 32 + x] = eased(b) * 255;
      f32 q = ((y + (int)(size(x - 15.5f) * 0.8f)) & 31) / 32.0f;
      arrowPicture[y * 32 + x] = limit(1.2f - size(q - 0.5f) * 6, 0, 1) * limit((15.5f - size(x - 15.5f)) * 0.5f, 0, 1) * 255;
    }
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 64; x++) {
      f32 u = (x - 31.5f) / 31, v = (y - 19) / 17.0f, k = 0;
      static const f32 puffs[6][3] = {{-0.55f, 0.25f, 0.42f}, {-0.2f, -0.1f, 0.6f}, {0.22f, -0.3f, 0.66f},
                                      {0.6f, 0.2f, 0.4f},     {0, 0.3f, 0.5f},      {0.38f, 0.2f, 0.45f}};
      for (int i = 0; i < 6; i++) { // a heap of balls
        f32 dx = (u - puffs[i][0]) * 1.25f, dy = v - puffs[i][1], d = 1 - root(dx * dx + dy * dy) / puffs[i][2];
        if (d > k) k = d;
      }
      f32 n = cloudy(x * 0.14f, y * 0.14f, 16, 21),
          a = limit((k * 1.5f + (n - 0.5f) * 0.9f) * 3.2f, 0, 1) * limit((31 - y) * 0.25f, 0, 1) * limit(y * 0.5f, 0, 1),
          i = limit(0.98f - v * 0.32f + (n - 0.5f) * 0.7f, 0.45f, 1);
      cloudPicture[y * 64 + x] = (u32)(i * 15.9f) << 4 | (u32)(a * 15.9f);
    }
  store(cloudPicture, sizeof cloudPicture);
  store(glassPictures, sizeof glassPictures);
  store(shinePicture, sizeof shinePicture);
  store(blobPicture, sizeof blobPicture);
  store(arrowPicture, sizeof arrowPicture);
}
