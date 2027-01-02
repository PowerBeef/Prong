// What a track looks like: its meshes, the sky, the scenery. All of it is made from the rings when a track is opened.
#pragma once
typedef struct {
  u8 sky[6][3];         // straight up, high, low, at the horizon, below it, straight down
  u8 light[3], dark[3]; // of the sun, and of the shadows
  s8 sun[3];            // where it is
  u8 road[2][3], rail[2][3], under[3], cloud[3];
  u8 more;              // what else there is, see below
  s8 drift[3];          // what floats in the air, and how it moves
  u8 speck[3], speckSize;
} Theme;
enum { Sun = 1, Stars = 2, Aurora = 4, Glow = 8, Clouds = 16, Planet = 32, Rays = 64 }; // Glow: the rails shine by themselves
static const Theme themes[] = {
 // one for each track, in the same order
    {{{28, 96, 220}, {70, 150, 245}, {150, 210, 255}, {225, 240, 255}, {170, 215, 245}, {90, 150, 220}},
     {255, 250, 225},
     {120, 140, 190},
     {50, 90, -40},
     {{112, 214, 92}, {78, 184, 76}},
     {{255, 255, 255}, {250, 90, 80}},
     {176, 120, 84},
     {255, 255, 255},
     Sun | Clouds,
     {3, 1, 2},
     {255, 250, 200},
     3},
    {{{60, 40, 110}, {150, 70, 130}, {250, 140, 90}, {255, 205, 130}, {210, 120, 80}, {120, 60, 60}},
     {255, 214, 165},
     {176, 134, 150},
     {-60, 56, 70},
     {{232, 165, 98}, {206, 134, 78}},
     {{250, 240, 220}, {200, 70, 50}},
     {140, 74, 52},
     {255, 190, 150},
     Sun | Clouds,
     {16, 1, 4},
     {255, 220, 160},
     3},
    {{{6, 10, 40}, {14, 30, 80}, {30, 80, 130}, {96, 176, 196}, {40, 90, 130}, {15, 30, 70}},
     {205, 228, 255},
     {100, 120, 180},
     {40, 80, 30},
     {{228, 242, 255}, {186, 214, 244}},
     {{120, 220, 255}, {60, 110, 220}},
     {90, 120, 170},
     {150, 190, 220},
     Stars | Aurora,
     {4, -12, 2},
     {255, 255, 255},
     5},
    {{{8, 4, 28}, {30, 10, 70}, {90, 20, 120}, {255, 80, 160}, {60, 15, 90}, {10, 4, 30}},
     {240, 215, 255},
     {150, 130, 210},
     {20, 90, 40},
     {{40, 34, 84}, {28, 24, 64}},
     {{60, 240, 255}, {255, 60, 200}},
     {50, 24, 96},
     {200, 90, 200},
     Stars | Glow | Sun,
     {0, 3, 0},
     {90, 230, 255},
     2},
    {{{130, 226, 244}, {44, 166, 214}, {20, 116, 176}, {14, 88, 146}, {8, 52, 104}, {4, 26, 64}},
     {235, 255, 235},
     {110, 140, 165},
     {10, 100, 10},
     {{244, 220, 164}, {218, 192, 140}},
     {{255, 130, 150}, {255, 240, 210}},
     {120, 110, 120},
     {120, 200, 220},
     Rays,
     {1, 9, 1},
     {200, 245, 255},
     4},
    {{{20, 8, 12}, {50, 14, 16}, {120, 34, 20}, {235, 100, 30}, {255, 140, 40}, {255, 80, 20}},
     {255, 200, 150},
     {130, 74, 70},
     {-40, 70, 30},
     {{100, 90, 98}, {80, 70, 78}},
     {{255, 170, 40}, {84, 70, 80}},
     {90, 36, 28},
     {90, 40, 40},
     Clouds,
     {2, 14, 2},
     {255, 150, 40},
     4},
    {{{4, 2, 20}, {10, 6, 40}, {24, 12, 70}, {56, 30, 120}, {20, 10, 60}, {4, 2, 20}},
     {255, 255, 255},
     {150, 140, 205},
     {60, 60, -50},
     {{255, 255, 255}, {225, 225, 255}},
     {{255, 255, 180}, {255, 255, 255}},
     {120, 90, 200},
     {140, 100, 220},
     Stars | Glow | Planet,
     {0, 0, 0},
     {255, 255, 200},
     2},
    {{{22, 34, 74}, {44, 84, 120}, {136, 136, 130}, {255, 196, 120}, {130, 92, 96}, {40, 34, 64}},
     {255, 236, 200},
     {130, 110, 110},
     {40, 80, 50},
     {{184, 132, 78}, {160, 112, 64}},
     {{236, 196, 92}, {156, 108, 52}},
     {96, 68, 52},
     {220, 190, 160},
     Clouds | Rays,
     {2, 2, 1},
     {255, 230, 170},
     2},
};
static const Theme *theme = themes;

enum { RoadRow = 8, EdgeRow = 20, ChunkRings = 8 };
enum { MaxRows = MaxRings + 120 };
static Corner road[MaxRows][RoadRow] ALIGNED, edge[MaxRows][EdgeRow] ALIGNED;
static struct {
  s16 ring;
  u8 joined, parts;  // whether it is connected to the next row; 0 nothing, 1 whole, 2 two strips
} rows[MaxRows];
static int rowCount, rowOf[MaxRings];
static struct {
  V3 c;
  f32 size;
} chunks[MaxRings / ChunkRings + 1];
#define SCALE 64.0f

static V3 sun;
static void shine(Corner *c, const u8 *rgb, V3 n, f32 k) { // the light of the sun on it
  f32 l = limit(dot(n, sun), 0, 1), up = n.y * 0.25f + 0.75f;
  for (int i = 0; i < 3; i++) (&c->r)[i] = limit(rgb[i] * k * (theme->dark[i] * up + theme->light[i] * l * 0.75f) * (1 / 255.0f), 0, 255);
  c->a = 255;
}
static void setPlace(Corner *c, V3 p, V3 from, f32 scale) {
  p = times(sub(p, from), scale);
  c->x = (s16)p.x;
  c->y = (s16)p.y;
  c->z = (s16)p.z;
}
static u8 roadList[2][48] ALIGNED, roadSplit[2][48] ALIGNED, roadFar[2][32] ALIGNED, edgeList[2][96] ALIGNED, edgeFar[2][48] ALIGNED;
static u8 *band(u8 *o, int a, int b) { // two triangles between the places a, a + 1 of one row and b, b + 1 of the other
  o[0] = a * 3, o[1] = b * 3, o[2] = a * 3 + 3, o[3] = a * 3 + 3, o[4] = b * 3, o[5] = b * 3 + 3;
  return o + 6;
}
static void makeLists(void) {
  for (int q = 0; q < 2; q++) {
    int a = q ? RoadRow : 0, b = q ? 0 : RoadRow;
    u8 *o = roadList[q];
    for (int i = 0; i < 7; i++) o = band(o, a + i, b + i);
    o = roadSplit[q];
    for (int i = 0; i < 7; i++)
      if (i != 3) o = band(o, a + i, b + i);
    o = roadFar[q];
    static const u8 few[] = {0, 2, 5, 7};
    for (int i = 0; i < 3; i++, o += 6)
      o[0] = (a + few[i]) * 3, o[1] = (b + few[i]) * 3, o[2] = (a + few[i + 1]) * 3, o[3] = o[2], o[4] = o[1], o[5] = (b + few[i + 1]) * 3;
    a = q ? EdgeRow : 0, b = q ? 0 : EdgeRow;
    o = edgeList[q];
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 4; k++) o = k < 3 ? band(o, a + i * 4 + k, b + i * 4 + k) : o; // the edges: 72 numbers for four of them
    o = edgeFar[q];
    for (int i = 0; i < 4; i++) o = band(o, a + i * 4 + 1, b + i * 4 + 1); // their tops alone
  }
  store(roadList, sizeof roadList);
  store(roadSplit, sizeof roadSplit);
  store(roadFar, sizeof roadFar);
  store(edgeList, sizeof edgeList);
  store(edgeFar, sizeof edgeFar);
}
// One row across the track for a ring, with the parts that the track has on one side of it.
static void makeRow(int i, int layout, int what, int joined) {
  const Ring *r = rings + i;
  const s8 *s = strips[layout];
  V3 from = rings[i / ChunkRings * ChunkRings].c, up;
  int n = rowCount++, two = s[3] > s[2], t = joined ? i & 15 : (i - 1 & 15) + 1; // the pattern begins anew every 16 rings
  rows[n].ring = i;
  rows[n].joined = joined;
  rows[n].parts = s[1] <= s[0] ? 0 : two ? 2 : 1;
  if (!rows[n].parts) return;
  f32 w = r->w / 16;
  static const u8 white[3] = {255, 255, 255};
  for (int k = 0; k < RoadRow; k++) {
    f32 u = two ? mix(s[k & 4 ? 2 : 0], s[k & 4 ? 3 : 1], (k & 3) / 3.0f) : mix(s[0], s[1], k / 7.0f);
    Corner *c = &road[n][k];
    setPlace(c, surfaceAt(r->c, &r->a, r->k, u * w, &up), from, SCALE);
    f32 close = (two ? (k & 3) == 0 || (k & 3) == 3 : k == 0 || k == 7) ? 0.72f : 1; // a little darker next to the rails
    shine(c, white, up, close);
    if (theme->more & Glow)
      for (int j = 0; j < 3; j++) (&c->r)[j] = ((&c->r)[j] + 510 * close) * (1 / 3.0f);
    c->s = (s16)(u * w * 220);
    c->t = t * 1024;
  }
  // the edges, from the inside over the top to the outside and down
  for (int e = 0; e < (two ? 4 : 2); e++) {
    f32 way = e & 1 ? 1 : -1, u = s[e] * w;
    int rail = !two && what & (e ? RailRight : RailLeft);
    f32 high = rail ? 1.25f : 0.14f, in = rail ? 0.5f : 0.45f, deep = r->k > 0.03f ? -0.3f : -1.5f;
    f32 profile[4][2] = {{in + 0.25f, 0}, {in, high}, {0, high}, {0.1f, deep}};
    const u8 *tint = theme->rail[(i >> 1) & 1];
    for (int k = 0; k < 4; k++) {
      Corner *c = &edge[n][e * 4 + k];
      V3 p = surfaceAt(r->c, &r->a, r->k, u - way * profile[k][0], &up), side = times(cross(up, r->a.z), way);
      setPlace(c, more(p, up, profile[k][1]), from, SCALE);
      V3 normal = k == 0 ? unit(more(up, side, -1)) : k == 1 ? unit(more(up, side, -0.6f)) : k == 2 ? unit(more(up, side, 0.5f)) : more(side, up, -0.5f);
      shine(c, k == 3 ? theme->under : tint, normal, k == 0 ? 0.7f : 1.05f);
      if (theme->more & Glow && k < 3)
        for (int j = 0; j < 3; j++) (&c->r)[j] = tint[j];
      c->s = k * 256;
      c->t = t * 512;
    }
  }
}
static void makeTrackMesh(void) {
  rowCount = 0;
  for (int i = 0; i < ringCount; i++) {
    int last = i == ringCount - 1, now = last ? Gap : rings[i].layout, before = i ? rings[i - 1].layout : now;
    int what = rings[i].what, was = i ? rings[i - 1].what : what;
    rowOf[i] = rowCount;
    if (i && (now != before || (what ^ was) & Rails || !(i & 15))) makeRow(i, before, was, 0);
    if (!last) makeRow(i, now, what, 1);
  }
  store(road, sizeof road);
  store(edge, sizeof edge);
  for (int c = 0; c * ChunkRings < ringCount; c++) {
    int a = c * ChunkRings, b = a + ChunkRings < ringCount ? a + ChunkRings : ringCount - 1;
    V3 m = rings[a + b >> 1].c;
    f32 far = 0;
    for (int i = a; i <= b; i++) {
      f32 d = length(sub(rings[i].c, m)) + rings[i].w;
      if (d > far) far = d;
    }
    chunks[c].c = m;
    chunks[c].size = far;
  }
  chunkCount = (ringCount + ChunkRings - 1) / ChunkRings;
}
static void paintRoad(void) {
  const u8(*c)[3] = theme->road;
  int kind = theme - themes;
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 32; x++) {
      int q = (x >> 4 ^ y >> 4) & 1, line = !(x & 15) || !(y & 15), mx = x & 15, my = y & 15;
      f32 rough = cloudy(x * 0.25f, y * 0.25f, 8, 3 + kind), n = rough * 0.5f + 0.72f, o[3], glow = 0;
      static const u8 lit[3][3] = {{60, 220, 255}, {190, 255, 250}, {255, 130, 20}};
      const u8 *g = lit[0];
      if (kind == 0 || kind == 2) n -= line * 0.12f;
      if (kind == 1) q = 0, n = 0.86f + 0.14f * sine((y + 3 * sine(x * PI / 8)) * PI / 4) + (rough - 0.5f) * 0.3f;  // sand, blown by the wind
      if (kind == 2)
        n = 0.82f + rough * 0.2f + (scramble(x, y) % 61 < 2) * 0.3f - limit(0.1f - cracks(x * 0.125f, y * 0.125f, 4, 5), 0, 0.1f) * 2.2f; // ice and snow
      if (kind == 3) glow = line ? 1 : mx == 1 || my == 1 || mx == 15 || my == 15 ? 0.35f : 0;                      // lines of light
      if (kind == 4)
        g = lit[1], glow = limit(0.2f - cracks(x * 0.125f, y * 0.125f, 4, 9), 0, 0.2f) * 3.2f, n = 0.8f + rough * 0.3f;      // light that fell through water
      if (kind == 5)
        q = (y >> 4 & 1) ^ 1, n = 0.55f + rough * 0.7f, g = lit[2], glow = limit(0.13f - cracks(x * 0.125f, y * 0.125f, 4, 21), 0, 0.1f) * 10; // rock over fire
      if (kind == 7) q = (x + (y >> 4) * 8 >> 3) & 1, n = 0.78f + rough * 0.25f + 0.1f * sine(y * 2.2f + 6 * rough) - (!(x & 7) || !my) * 0.25f; // planks
      for (int i = 0; i < 3; i++) {
        f32 v = c[q][i];
        if (kind == 6) v = (0.66f + 0.34f * sine((y / 32.0f + i / 3.0f) * 2 * PI)) * (line ? 290 : 235); // all colours, one after the other
        o[i] = mix(v * n, g[i], limit(glow, 0, 1));
      }
      roadPicture[y * 32 + x] = ink(o[0], o[1], o[2]);
    }
  shrink(roadPicture);
  store(roadPicture, sizeof roadPicture);
}

// ---- the sky: a dome around the camera ----
enum { SkySides = 15, SkyRings = 9 }; // small enough that what is seen in part never reaches behind the camera
static Corner dome[SkyRings][SkySides + 1] ALIGNED;
static u8 domeList[2][SkySides * 6 + 6] ALIGNED;
static void makeSky(void) {
  static const s8 high[SkyRings] = {90, 50, 26, 11, 0, -13, -32, -56, -90};
  static const f32 from[SkyRings] = {0, 0.8f, 1.5f, 2, 3, 4, 4.4f, 4.8f, 4.999f}; // which of the six colours
  for (int i = 0; i < SkyRings; i++)
    for (int k = 0; k <= SkySides; k++) {
      f32 a = k * 2 * PI / SkySides, h = high[i] * (PI / 180), c = cosine(h);
      int n = from[i];
      u8 q[3];
      for (int j = 0; j < 3; j++) q[j] = mix(theme->sky[n][j], theme->sky[n + 1 < 6 ? n + 1 : 5][j], from[i] - n);
      dome[i][k] = (Corner){(s16)(sine(a) * c * 2000), (s16)(sine(h) * 2000), (s16)(cosine(a) * c * 2000), 0, 0, 0, q[0], q[1], q[2], 255};
    }
  for (int q = 0; q < 2; q++) {
    u8 *o = domeList[q];
    for (int k = 0; k < SkySides; k++) o = band(o, (q ? 16 : 0) + k, (q ? 0 : 16) + k);
  }
  store(dome, sizeof dome);
  store(domeList, sizeof domeList);
}
static void makeModels(void);
static void decorate(void);
static void makeTrackLists(void);
static void openWorld(int which) {
  theme = themes + which;
  sun = unit(V(theme->sun[0], theme->sun[1], theme->sun[2]));
  makeModels();
  decorate();
  paintRoad();
  makeTrackMesh();
  makeTrackLists();
  makeSky();
}
