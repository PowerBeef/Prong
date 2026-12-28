// Bumper Stars: the demo cartridge that ships with Prong. Original code, no third-party library.
#include "n64.h"
#include "font.h"
#define W 320
#define H 240
#define PI 3.14159265f
typedef struct { f32 x, y, z; } V3;
extern u32 exception_entry[], exception_end[]; void idle_wait(void); volatile u32 vblanks;
static u16 fb[3][W * H + 512] __attribute__((aligned(1024))); static u16 zb[W * H + 512] __attribute__((aligned(1024)));
static u64 list[2][16384] __attribute__((aligned(16))); static u64 *dl; static int listNo;
static u16 checker[32 * 32] __attribute__((aligned(16))), starTex[32 * 32] __attribute__((aligned(16)));
static s16 audio[3][1024] __attribute__((aligned(16))); static u8 pif[64] __attribute__((aligned(16)));

// ---- maths ----
static f32 fsin(f32 a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; f32 b = 1.27323954f * a - 0.405284735f * a * (a < 0 ? -a : a); return 0.225f * (b * (b < 0 ? -b : b) - b) + b; }
static f32 fcos(f32 a) { return fsin(a + PI / 2); }
static f32 fsqrt(f32 v) { f32 r; __asm__("sqrt.s %0,%1" : "=f"(r) : "f"(v)); return r; }
static f32 fabsf_(f32 v) { return v < 0 ? -v : v; }
static u32 seed = 0x2545f491; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static f32 frnd(void) { return (rnd() & 0xffff) / 65536.0f; }
static f32 clampf(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }

// ---- RDP commands ----
static inline void cmd(u32 hi, u32 lo) { *dl++ = (u64)hi << 32 | lo; }
static void combine(int a, int b, int c, int d, int Aa, int Ab, int Ac, int Ad) { cmd(0x3c000000 | a << 20 | c << 15 | Aa << 12 | Ac << 9 | a << 5 | c, (u32)b << 28 | b << 24 | Aa << 21 | Ac << 18 | d << 15 | Ab << 12 | Ad << 9 | d << 6 | Ab << 3 | Ad); }
static void modes(u32 hi, u32 lo) { cmd(0xe7000000 & 0x3fffffff, 0); cmd(0x2f000000 | hi, lo); }
#define ONE_CYCLE (0u << 20)
#define FILL_CYCLE (3u << 20)
static void color(int op, u32 c) { cmd((u32)op << 24, c); }
typedef struct { f32 x, y, z, w, s, t, r, g, b; } P;
static s32 fix(f32 v) { return (s32)(clampf(v, -32767, 32767) * 65536.0f); } // the console stops at a number that doesn't fit
static void put4(const f32 *v, const f32 *v2) { // integer halves of two groups of four, then their fractions
  s32 a[8]; for (int i = 0; i < 4; i++) a[i] = fix(v[i]), a[4 + i] = fix(v2[i]);
  u32 *o = (u32 *)dl; for (int g = 0; g < 2; g++) { s32 *q = a + g * 4; o[g * 2] = (q[0] & 0xffff0000) | (u32)q[1] >> 16; o[g * 2 + 1] = (q[2] & 0xffff0000) | (u32)q[3] >> 16; o[4 + g * 2] = q[0] << 16 | (q[1] & 0xffff); o[5 + g * 2] = q[2] << 16 | (q[3] & 0xffff); } dl += 4;
}
static void triangle(const P *a, const P *b, const P *c, int textured, int depth) {
  const P *t; if (a->y > b->y) t = a, a = b, b = t; if (b->y > c->y) t = b, b = c, c = t; if (a->y > b->y) t = a, a = b, b = t;
  f32 hx = c->x - a->x, hy = c->y - a->y, mx = b->x - a->x, my = b->y - a->y, lx = c->x - b->x, ly = c->y - b->y, nz = hx * my - hy * mx; if (fabsf_(nz) < 0.1f || dl > list[listNo] + 16200) return;
  f32 k = -1.0f / nz, ih = hy > 0.01f ? hx / hy : 0, im = my > 0.01f ? mx / my : 0, il = ly > 0.01f ? lx / ly : 0; s32 yh = (s32)(a->y * 4), ym = (s32)(b->y * 4), yl = (s32)(c->y * 4); f32 top = (f32)(s32)a->y, fy = top - a->y, cy = (ym + 1) * 0.25f - b->y;
  cmd((u32)(0x0c | (textured ? 2 : 0) | (depth ? 1 : 0)) << 24 | (nz < 0) << 23 | (yl & 0x3fff), (ym & 0x3fff) << 16 | (yh & 0x3fff));
  cmd(fix(b->x + cy * il), fix(il)); cmd(fix(a->x + fy * ih), fix(ih)); cmd(fix(a->x + fy * im), fix(im));
  #define GRAD(f, i, v0) { f32 m = b->f v0 - a->f v0, h = c->f v0 - a->f v0; dx[i] = (hy * m - my * h) * k; dy[i] = (mx * h - hx * m) * k; de[i] = dy[i] + dx[i] * ih; at[i] = a->f v0 + fy * de[i]; }
  f32 dx[4], dy[4], de[4], at[4]; GRAD(r, 0,) GRAD(g, 1,) GRAD(b, 2,) at[3] = 255; dx[3] = dy[3] = de[3] = 0; put4(at, dx); put4(de, dy);
  if (textured) { f32 big = a->w > b->w ? a->w : b->w; if (c->w > big) big = c->w; f32 q = 32700.0f / big; P n[3] = {*a, *b, *c}; for (int i = 0; i < 3; i++) { n[i].w *= q; f32 r = n[i].w / 32768.0f; n[i].s *= r; n[i].t *= r; } a = &n[0]; b = &n[1]; c = &n[2]; GRAD(s, 0,) GRAD(t, 1,) GRAD(w, 2,) at[3] = dx[3] = dy[3] = de[3] = 0; put4(at, dx); put4(de, dy); }
  if (depth) { GRAD(z, 0,) cmd(fix(at[0]), fix(dx[0])); cmd(fix(de[0]), fix(dy[0])); }
}
static void rect(int x0, int y0, int x1, int y1) { cmd(0x36000000 | (x1 * 4) << 12 | y1 * 4, (x0 * 4) << 12 | y0 * 4); }

// ---- camera and meshes ----
static V3 eye = {0, 190, 230}, right, up, forward; static f32 zoom = 290; static V3 light = {0.45f, 0.8f, 0.4f};
static V3 sub(V3 a, V3 b) { return (V3){a.x - b.x, a.y - b.y, a.z - b.z}; } static f32 dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return (V3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; } static V3 norm(V3 a) { f32 l = 1.0f / fsqrt(dot(a, a) + 1e-9f); return (V3){a.x * l, a.y * l, a.z * l}; }
static void look(V3 from, V3 to) { eye = from; forward = norm(sub(to, from)); right = norm(cross(forward, (V3){0, 1, 0})); up = cross(right, forward); }
static int project(V3 v, P *p) { V3 d = sub(v, eye); f32 z = dot(d, forward); if (z < 12) return 0; f32 i = zoom / z; p->x = W / 2 + dot(d, right) * i; p->y = H / 2 - dot(d, up) * i; p->w = 1.0f / z; p->z = 32000.0f - 32000.0f * 12.0f / z; return p->x > -300 && p->x < 620 && p->y > -300 && p->y < 540; }
static void shade(P *p, V3 n, f32 r, f32 g, f32 b) { f32 l = 0.42f + 0.62f * clampf(dot(n, light), 0, 1); p->r = clampf(r * l, 0, 255); p->g = clampf(g * l, 0, 255); p->b = clampf(b * l, 0, 255); }
static void tri(const P *a, const P *b, const P *c, int tex) { if ((b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x) > 0) triangle(a, b, c, tex, 1); }
// a body turned on a lathe: rings of (radius, height)
static void lathe(V3 at, f32 turn, f32 squash, const f32 (*ring)[2], int rings, int sides, f32 r, f32 g, f32 b, f32 tiltx, f32 tiltz) {
  static P p[8][26]; static int ok[8][26];
  for (int i = 0; i < rings; i++) { f32 slope0 = ring[i][1], slope1 = ring[i][0]; int j = i + 1 < rings ? i + 1 : i, k = i ? i - 1 : 0; f32 dr = ring[j][0] - ring[k][0], dh = ring[j][1] - ring[k][1], l = 1.0f / fsqrt(dr * dr + dh * dh + 1e-6f);
    for (int s = 0; s <= sides; s++) { f32 a = turn + s * 2 * PI / sides, cx = fcos(a), cz = fsin(a), y = slope0 * squash, x = cx * slope1, z = cz * slope1; V3 v = {at.x + x + y * tiltx, at.y + y - x * tiltx - z * tiltz, at.z + z + y * tiltz}; ok[i][s] = project(v, &p[i][s]); shade(&p[i][s], (V3){cx * dh * l, -dr * l, cz * dh * l}, r, g, b); } }
  for (int i = 0; i + 1 < rings; i++) for (int s = 0; s < sides; s++) if (ok[i][s] && ok[i + 1][s] && ok[i][s + 1] && ok[i + 1][s + 1]) { tri(&p[i][s], &p[i][s + 1], &p[i + 1][s], 0); tri(&p[i][s + 1], &p[i + 1][s + 1], &p[i + 1][s], 0); }
}
static void star(V3 at, f32 turn, f32 size) {
  P f[2][11]; int ok = 1; f32 c = fcos(turn), s = fsin(turn);
  for (int k = 0; k < 2; k++) for (int i = 0; i < 11; i++) { f32 a = i * PI / 5 + PI / 2, r = i == 10 ? 0 : (i & 1 ? 0.45f : 1.0f) * size, x = fcos(a) * r, y = fsin(a) * r, z = (k ? 1 : -1) * (i == 10 ? 0.42f : 0.12f) * size; ok &= project((V3){at.x + x * c - z * s, at.y + y, at.z + x * s + z * c}, &f[k][i]); V3 n = norm((V3){(x * 0.5f) * c - (k ? 1 : -1) * size * s, y * 0.5f, x * 0.5f * s + (k ? 1 : -1) * size * c}); shade(&f[k][i], n, 330, 250, 60); }
  if (!ok) return; for (int i = 0; i < 10; i++) { int j = (i + 1) % 10; tri(&f[1][10], &f[1][j], &f[1][i], 0); tri(&f[0][10], &f[0][i], &f[0][j], 0); tri(&f[1][i], &f[1][j], &f[0][i], 0); tri(&f[1][j], &f[0][j], &f[0][i], 0); }
}

// ---- text ----
static void textMode(void) { modes(ONE_CYCLE | 1 << 13 | 3 << 10 | 3 << 6 | 3 << 4, 0x00504240); combine(8, 8, 16, 3, 1, 7, 3, 7); }
static int textWidth(const char *s, f32 k) { int w = 0; for (; *s; s++) for (int i = 0; glyphs[i]; i++) if (glyphs[i] == *s) w += glyph_w[i] * k; return w; }
static void print(int x, int y, const char *s, u32 rgba, f32 k) {
  for (int pass = 0; pass < 2; pass++) { int at = x + (pass ? 0 : 1); color(0x3a, pass ? rgba : 0x000000a0);
    for (const char *q = s; *q; q++) for (int i = 0; glyphs[i]; i++) if (glyphs[i] == *q) {
      if (*q != ' ') { cmd(0x3d000000 | 4 << 21 | 2 << 19 | 15, PHYS(font_i4[i])); cmd(0x35000000 | 4 << 21 | 2 << 19, 7 << 24); cmd(0x33000000, 7 << 24 | 127 << 12 | 0x400); cmd(0x35000000 | 4 << 21 | 0 << 19 | 2 << 9, 0); cmd(0x32000000, (31 * 4) << 12 | 15 * 4);
        int w = glyph_w[i] * k, h = 16 * k, step = (int)(1024 / k), yy = y + (pass ? 0 : 1); if (at >= 0 && at + w < W) { cmd(0x24000000 | ((at + w) * 4) << 12 | (yy + h) * 4, (at * 4) << 12 | yy * 4); cmd(0, step << 16 | step); } }
      at += glyph_w[i] * k; break; } }
}
static void centre(int y, const char *s, u32 c, f32 k) { print((W - textWidth(s, k)) / 2, y, s, c, k); }

// ---- sound: four small voices ----
static struct { u32 phase, step; s32 volume, fall; int kind; } voice[6]; static u32 noise = 1; static int beat, beatClock;
static const u16 pitch[] = {0, 131, 147, 165, 175, 196, 220, 247, 262, 294, 330, 349, 392, 440, 494, 523, 587, 659, 698, 784, 880};
static void note(int v, int hz, int volume, int fall, int kind) { voice[v].step = (u32)((f32)hz * (4294967296.0f / 22050)); voice[v].volume = volume << 8; voice[v].fall = fall; voice[v].kind = kind; }
static const u8 lead[64] = {12,0,15,0,17,15,0,12,13,0,15,0,17,0,20,0, 19,0,17,0,15,0,17,15,13,0,0,12,10,0,0,0, 12,0,15,0,17,15,0,12,13,0,15,0,17,0,20,0, 19,0,20,0,17,0,15,0,17,0,0,0,0,0,0,0}, bass[8] = {5, 5, 6, 6, 4, 4, 1, 3};
static int ticker;
static void mix(s16 *out, int n) {
  beatClock += n; if (beatClock >= 2480) { beatClock -= 2480; int q = lead[beat & 63]; if (q) note(0, pitch[q], 26, 5, 0); if (!(beat & 1)) note(1, pitch[bass[beat >> 3 & 7]] / 2, 40, 7, 1); else note(2, pitch[bass[beat >> 3 & 7] + 4 + (beat & 2)], 11, 4, 0); if ((beat & 3) == 2) note(3, 9000, 13, 22, 2); beat++; }
  for (int i = 0; i < n; i++) { s32 s = 0; for (int v = 0; v < 6; v++) { if (voice[v].volume <= 0) continue; voice[v].phase += voice[v].step; s32 p = (s32)voice[v].phase >> 16, a = voice[v].volume >> 8, w; if (voice[v].kind == 0) w = p > 0 ? 9000 : -9000; else if (voice[v].kind == 1) w = (p < 0 ? -p : p) - 16384; else { if (voice[v].phase < voice[v].step) noise = noise * 1103515245 + 12345; w = (s16)(noise >> 16) >> 1; } s += w * a >> 6; if (!(i & 7)) voice[v].volume -= voice[v].fall * 4; } if (s > 32000) s = 32000; if (s < -32000) s = -32000; out[i * 2] = out[i * 2 + 1] = s; }
}

// ---- controllers ----
static u32 pads[4]; static int plugged[4];
static void askPads(void) { SI(0) = PHYS(pif); SI(1) = 0x1fc007c0; }
static void initPads(void) { u8 *p = UNCACHED(pif); for (int i = 0; i < 64; i++) p[i] = 0; for (int c = 0; c < 4; c++) { u8 *q = p + c * 8; q[0] = 0xff; q[1] = 1; q[2] = 4; q[3] = 1; q[4] = q[5] = q[6] = q[7] = 0xff; } p[32] = 0xfe; p[63] = 1; dcache_inv(pif, 64); SI(0) = PHYS(pif); SI(4) = 0x1fc007c0; while (SI(6) & 3) ; askPads(); }
static void readPads(void) { while (SI(6) & 3) ; u8 *p = UNCACHED(pif); for (int c = 0; c < 4; c++) { u8 *q = p + c * 8; plugged[c] = !(q[2] & 0xc0); pads[c] = plugged[c] ? (u32)q[4] << 24 | q[5] << 16 | q[6] << 8 | q[7] : 0; } askPads(); }

// ---- the game ----
#define ARENA 150.0f
static struct Bumper { V3 p, v; f32 face, squash, bump; int stars, dash, out, human, hit; } who[4]; static struct { V3 p; int on, age; } gem[5]; static struct { V3 p, v; int life; u32 c; } spark[40];
static const u8 tint[4][3] = {{70, 130, 255}, {255, 80, 80}, {70, 205, 100}, {255, 190, 40}}; static const u32 ink[4] = {0x7fb0ffff, 0xff8f8fff, 0x86f0a0ff, 0xffd35cff};
static int phase, clock, winner; static f32 turnview;
static void burst(V3 p, u32 c, int n) { for (int i = 0; i < 40 && n; i++) if (spark[i].life <= 0) { spark[i].p = p; spark[i].v = (V3){frnd() * 5 - 2.5f, 2 + frnd() * 3, frnd() * 5 - 2.5f}; spark[i].life = 24 + (rnd() & 15); spark[i].c = c; n--; } }
static void place(int i) { f32 a = i * PI / 2 + PI / 4; who[i].p = (V3){fcos(a) * 90, 60, fsin(a) * 90}; who[i].v = (V3){0, 0, 0}; who[i].face = a + PI; who[i].out = 0; who[i].dash = 0; who[i].hit = -1; }
static void begin(void) { for (int i = 0; i < 4; i++) { place(i); who[i].stars = 0; } for (int i = 0; i < 5; i++) gem[i].on = 0; phase = 1; clock = 0; }
static void step(void) {
  clock++; if (phase == 0) { turnview += 0.004f; for (int i = 0; i < 4; i++) if (pads[i] & 0x90000000) { for (int k = 0; k < 4; k++) who[k].human = plugged[k]; note(4, 660, 60, 6, 0); begin(); return; } } if (phase == 2 && clock > 420) { phase = 0; clock = 0; }
  int live = phase == 1 && clock > 150;
  for (int i = 0; i < 4; i++) { struct Bumper *b = &who[i]; f32 ax = 0, az = 0; int dash = 0; if (phase == 1 && plugged[i] && !b->human && (pads[i] & 0xffff0000)) b->human = 1;
    if (b->out) { if (--b->out == 0) place(i); continue; }
    if (live && b->human && plugged[i]) { ax = clampf((s8)(pads[i] >> 8) / 70.0f, -1, 1); az = -clampf((s8)pads[i] / 70.0f, -1, 1); if (pads[i] & 0x08000000) az = -1; if (pads[i] & 0x04000000) az = 1; if (pads[i] & 0x02000000) ax = -1; if (pads[i] & 0x01000000) ax = 1; dash = (pads[i] & 0xc0000000) != 0; }
    else if (live || phase == 0) { V3 to = {0, 0, 0}; f32 best = 1e9f; for (int g = 0; g < 5; g++) if (gem[g].on) { V3 d = sub(gem[g].p, b->p); f32 l = d.x * d.x + d.z * d.z; if (l < best) best = l, to = d; } if (best > 9000) for (int k = 0; k < 4; k++) if (k != i && !who[k].out) { V3 d = sub(who[k].p, b->p); f32 l = d.x * d.x + d.z * d.z; if (l < best * 0.7f) best = l, to = d; }
      f32 edge = fsqrt(b->p.x * b->p.x + b->p.z * b->p.z); if (edge > ARENA * 0.74f) { to.x -= b->p.x * 2.4f; to.z -= b->p.z * 2.4f; } f32 l = fsqrt(to.x * to.x + to.z * to.z) + 1; ax = to.x / l * 0.8f; az = to.z / l * 0.8f; dash = edge < ARENA * 0.5f && (rnd() & 127) == 0; }
    if (b->dash > 0) b->dash--; if (dash && !b->dash && b->p.y < 1) { b->dash = 50; f32 l = fsqrt(ax * ax + az * az); f32 dx = l > 0.2f ? ax / l : fcos(b->face), dz = l > 0.2f ? az / l : fsin(b->face); b->v.x += dx * 4.6f; b->v.z += dz * 4.6f; b->squash = 0.6f; note(4, 330 + i * 60, 45, 9, 2); }
    b->v.x += ax * 0.2f; b->v.z += az * 0.2f; if (ax * ax + az * az > 0.05f) { f32 s = fcos(b->face) * az - fsin(b->face) * ax, c = fcos(b->face) * ax + fsin(b->face) * az; b->face += clampf(c < 0 ? (s < 0 ? -1 : 1) : s, -1, 1) * 0.16f; }
    f32 far = fsqrt(b->p.x * b->p.x + b->p.z * b->p.z); int ground = far < ARENA + 4 && b->p.y <= 0 && b->p.y > -8; f32 drag = ground ? 0.955f : 0.99f; b->v.x *= drag; b->v.z *= drag; b->v.y -= 0.35f; b->p.x += b->v.x; b->p.y += b->v.y; b->p.z += b->v.z; if (ground && b->v.y < 0) { if (b->v.y < -2) b->squash = 0.65f; b->p.y = 0; b->v.y = 0; } b->squash += (1 - b->squash) * 0.18f;
    if (b->p.y < -170) { burst((V3){b->p.x * 0.8f, -30, b->p.z * 0.8f}, ink[i], 12); note(5, 90, 90, 6, 1); b->out = 70; if (phase == 1) { if (b->stars) b->stars--; if (b->hit >= 0) who[b->hit].stars++; } }
    for (int g = 0; g < 5; g++) if (gem[g].on && fabsf_(gem[g].p.x - b->p.x) < 17 && fabsf_(gem[g].p.z - b->p.z) < 17 && b->p.y > -10 && b->p.y < 30) { gem[g].on = 0; burst(gem[g].p, 0xffe060ff, 8); note(4, 880, 60, 7, 0); if (phase == 1) b->stars++; }
  }
  for (int i = 0; i < 4; i++) for (int k = i + 1; k < 4; k++) if (!who[i].out && !who[k].out) { V3 d = sub(who[k].p, who[i].p); f32 l = fsqrt(dot(d, d)); if (l < 30 && l > 0.1f) { f32 nx = d.x / l, nz = d.z / l, push = (30 - l) * 0.5f, rel = (who[i].v.x - who[k].v.x) * nx + (who[i].v.z - who[k].v.z) * nz; who[i].p.x -= nx * push; who[i].p.z -= nz * push; who[k].p.x += nx * push; who[k].p.z += nz * push; if (rel > 0) { f32 j = rel * 1.05f + 0.7f; who[i].v.x -= nx * j; who[i].v.z -= nz * j; who[k].v.x += nx * j; who[k].v.z += nz * j; who[i].hit = k; who[k].hit = i; if (rel > 1.2f) { note(5, 160, 80, 12, 1); burst((V3){who[i].p.x + nx * 15, 14, who[i].p.z + nz * 15}, 0xffffffff, 5); who[i].squash = who[k].squash = 0.75f; } } } }
  if ((live || phase == 0) && (clock & 63) == 0) for (int g = 0; g < 5; g++) if (!gem[g].on) { f32 a = frnd() * 2 * PI, r = fsqrt(frnd()) * ARENA * 0.8f; gem[g].p = (V3){fcos(a) * r, 14, fsin(a) * r}; gem[g].on = 1; gem[g].age = 0; break; }
  for (int g = 0; g < 5; g++) gem[g].age++; for (int i = 0; i < 40; i++) if (spark[i].life > 0) { spark[i].life--; spark[i].v.y -= 0.25f; spark[i].p.x += spark[i].v.x; spark[i].p.y += spark[i].v.y; spark[i].p.z += spark[i].v.z; }
  if (phase == 1) for (int i = 0; i < 4; i++) if (who[i].stars >= 7) { phase = 2; clock = 0; winner = i; note(4, 1040, 80, 3, 0); }
}
static const f32 body[7][2] = {{11, 0}, {16, 3}, {17, 9}, {15, 16}, {10, 22}, {5, 25}, {0, 26}}, eyeball[4][2] = {{0, -3}, {3, -1.4f}, {3, 1.4f}, {0, 3}}, under[4][2] = {{0, -60}, {60, -38}, {120, -20}, {ARENA, -8}};
static void draw(u16 *target) {
  dl = list[listNo]; cmd(0x2d000000, (W * 4) << 12 | H * 4);
  modes(FILL_CYCLE, 0); cmd(0x3f000000 | 2 << 19 | (W - 1), PHYS(zb)); color(0x37, 0xfffcfffc); rect(0, 0, W - 1, H - 1); cmd(0x27000000, 0); cmd(0x3f000000 | 2 << 19 | (W - 1), PHYS(target)); cmd(0x3e000000, PHYS(zb));
  // sky
  modes(ONE_CYCLE | 0 << 6 | 3 << 4, 0x00504240 & ~0x40); combine(8, 8, 16, 4, 7, 7, 7, 6); { static const f32 sky[3][3] = {{22, 18, 70}, {8, 2, 20}, {212, 90, 62}}; P c[3]; for (int i = 0; i < 3; i++) { f32 x = i == 1 ? 2.2f : 0, y = i == 2 ? 2.2f : 0; c[i] = (P){x * W, y * H, 0, 1, 0, 0, sky[0][0] + sky[1][0] * x + sky[2][0] * y, sky[0][1] + sky[1][1] * x + sky[2][1] * y, sky[0][2] + sky[1][2] * x + sky[2][2] * y}; } triangle(&c[0], &c[1], &c[2], 0, 0); }
  u32 keepSeed = seed; seed = 77; cmd(0x27000000, 0); modes(FILL_CYCLE, 0); color(0x37, 0xbdefbdef); for (int i = 0; i < 46; i++) { int x = rnd() % W, y = rnd() % 130; if ((rnd() & 255) + (vblanks >> 2 & 63) > 60) rect(x, y, x, y); } seed = keepSeed; cmd(0x27000000, 0);
  if (phase == 0) look((V3){fsin(turnview) * 290, 170, fcos(turnview) * 290}, (V3){0, -5, 0}); else { V3 m = {0, 0, 0}; int n = 0; for (int i = 0; i < 4; i++) if (!who[i].out) m.x += who[i].p.x, m.z += who[i].p.z, n++; if (n) m.x /= n, m.z /= n; static V3 at; at.x += (m.x * 0.25f - at.x) * 0.05f; at.z += (m.z * 0.25f - at.z) * 0.05f; look((V3){at.x, 235, at.z + 262}, (V3){at.x, -8, at.z + 6}); }
  // arena: textured top, solid rim
  modes(ONE_CYCLE | 1 << 19 | 1 << 13 | 3 << 10 | 0 << 6 | 3 << 4, 0x00552078); combine(1, 8, 4, 7, 7, 7, 7, 6); cmd(0x3d000000 | 2 << 19 | 31, PHYS(checker)); cmd(0x35000000 | 2 << 19, 7 << 24); cmd(0x33000000, 7 << 24 | 1023 << 12 | 0x100); cmd(0x35000000 | 2 << 19 | 8 << 9, 5 << 14 | 5 << 4); cmd(0x32000000, (31 * 4) << 12 | 31 * 4);
  P r0[4][25]; int ok[4][25]; static const f32 rad[4] = {0, 55, 108, ARENA}; for (int i = 0; i < 4; i++) for (int s = 0; s <= 24; s++) { f32 a = s * PI / 12, x = fcos(a) * rad[i], z = fsin(a) * rad[i]; ok[i][s] = project((V3){x, 0, z}, &r0[i][s]); P *p = &r0[i][s]; p->s = x * 32 * 0.55f; p->t = z * 32 * 0.55f; f32 l = 0.8f + 0.2f * (1 - rad[i] / ARENA) + 0.12f * fcos(a - 0.7f); p->r = clampf(235 * l, 0, 255); p->g = clampf(225 * l, 0, 255); p->b = clampf(245 * l, 0, 255); }
  for (int i = 0; i < 3; i++) for (int s = 0; s < 24; s++) if (ok[i][s] && ok[i + 1][s] && ok[i][s + 1] && ok[i + 1][s + 1]) { if (i) tri(&r0[i][s], &r0[i + 1][s], &r0[i][s + 1], 1); tri(&r0[i][s + 1], &r0[i + 1][s], &r0[i + 1][s + 1], 1); }
  cmd(0x27000000, 0); modes(ONE_CYCLE | 0 << 6 | 3 << 4, 0x00552078); combine(8, 8, 16, 4, 7, 7, 7, 6); static const f32 rim[4][2] = {{ARENA - 6, -14}, {ARENA + 5, -9}, {ARENA + 5, -1}, {ARENA - 1, 1}}; lathe((V3){0, 0, 0}, 0, 1, rim, 4, 24, 255, 120, 90, 0, 0); lathe((V3){0, -6, 0}, 0, 1, under, 4, 12, 120, 80, 170, 0, 0);
  for (int g = 0; g < 5; g++) if (gem[g].on) { f32 s = clampf(gem[g].age / 14.0f, 0, 1); star((V3){gem[g].p.x, gem[g].p.y + fsin(gem[g].age * 0.08f) * 3, gem[g].p.z}, gem[g].age * 0.05f, 10 * s + 0.5f); }
  for (int i = 0; i < 4; i++) { struct Bumper *b = &who[i]; if (b->out) continue; f32 fx = fcos(b->face), fz = fsin(b->face), tx = clampf(b->v.x * 0.05f, -0.4f, 0.4f), tz = clampf(b->v.z * 0.05f, -0.4f, 0.4f); lathe(b->p, b->face, b->squash, body, 7, 12, tint[i][0], tint[i][1], tint[i][2], tx, tz); for (int k = -1; k < 2; k += 2) { f32 y = 17 * b->squash, d = 12.5f; V3 e = {b->p.x + fx * d - fz * k * 5.5f + y * tx, b->p.y + y, b->p.z + fz * d + fx * k * 5.5f + y * tz}; lathe(e, 0, 1.5f, eyeball, 4, 6, 330, 330, 330, 0, 0); e.x += fx * 2.4f; e.z += fz * 2.4f; e.y += 0.4f; static const f32 pupil[3][2] = {{0, -2}, {1.7f, 0}, {0, 2}}; lathe(e, 0, 1.4f, pupil, 3, 5, 20, 20, 40, 0, 0); } if (phase == 1 && b->stars) star((V3){b->p.x, b->p.y + 33 * b->squash, b->p.z}, vblanks * 0.04f, 4); }
  cmd(0x27000000, 0); modes(FILL_CYCLE, 0); for (int i = 0; i < 40; i++) if (spark[i].life > 0) { P p; if (project(spark[i].p, &p) && p.x > 2 && p.x < W - 3 && p.y > 2 && p.y < H - 3) { u32 q = spark[i].c, h = (q >> 27) << 11 | (q >> 19 & 31) << 6 | (q >> 11 & 31) << 1 | 1; color(0x37, h << 16 | h); rect(p.x, p.y, p.x + 1, p.y + 1); cmd(0x27000000, 0); } }
  textMode();
  if (phase == 0) { centre(30, "BUMPER STARS", 0xffe070ff, 1.5f); if (vblanks & 32) centre(188, "PRESS START", 0xffffffff, 1); centre(210, "ONE TO FOUR PLAYERS", 0xffd0c0ff, 0.75f); }
  else { char t[] = "P1  0"; static const int px[4] = {14, 0, 14, 0}; for (int i = 0; i < 4; i++) { t[0] = who[i].human ? 'P' : 'B'; t[1] = '1' + i; t[2] = ' '; t[3] = '0' + who[i].stars; t[4] = 0; print(i & 1 ? W - 16 - textWidth(t, 1) : 14, i & 2 ? 212 : 12, t, ink[i], 1); }
    if (phase == 1 && clock < 150) { char n[2] = {'3' - clock / 50, 0}; centre(84, n, 0xffffffff, 3); centre(150, "FIRST TO 7 STARS", 0xffe070ff, 0.9f); } else if (phase == 1 && clock < 200) centre(90, "GO!", 0xffe070ff, 2.4f); if (phase == 2) { char m[] = "PLAYER 1 WINS!"; m[7] = '1' + winner; centre(84, m, ink[winner], 1.4f); } }
  cmd(0x29000000, 0); u32 n = (u32)((u8 *)dl - (u8 *)list[listNo]); dcache_wb(list[listNo], n); while (DPC_STATUS & 0x600) ; DPC_STATUS = 0x15; DPC_START = PHYS(list[listNo]); DPC_END = PHYS(list[listNo]) + n; listNo ^= 1;
}
int main(void) {
  IO(0x1fc007fc) = 8; // tell the boot chip that the game is running
  u32 *v = (u32 *)0x80000180; for (u32 i = 0; i < exception_end - exception_entry; i++) v[i] = exception_entry[i]; dcache_wb(v, 256); for (u32 a = 0x80000180; a < 0x80000280; a += 32) __asm__ volatile("cache 0x10,0(%0)" :: "r"(a));
  for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) { int q = (x >> 4 ^ y >> 4) & 1, e = !(x & 15) || !(y & 15); int r = q ? 27 : 20, g = q ? 26 : 18, b = q ? 31 : 29; if (e) r -= 5, g -= 5, b -= 4; checker[y * 32 + x] = r << 11 | g << 6 | b << 1 | 1; } dcache_wb(checker, sizeof checker);
  for (int i = 0; i < W * H; i++) fb[0][i] = 1; dcache_wb(fb, sizeof fb); dcache_wb((void *)font_i4, sizeof font_i4);
  VI(1) = PHYS(fb[0]); VI(2) = W; VI(3) = 2; VI(5) = 0x03e52239; VI(6) = 0x20d; VI(7) = 0xc15; VI(8) = 0x0c150c15; VI(9) = 0x006c02ec; VI(10) = 0x002501ff; VI(11) = 0x000e0204; VI(12) = 0x200; VI(13) = 0x400; VI(0) = 0x13016 | 0x40 * 0;
  AI(4) = 48681818 / 22050 - 1; AI(5) = 15; AI(2) = 1; light = norm(light); for (int i = 0; i < 4; i++) place(i); initPads(); int show = 0, sound = 0; u32 last = 0;
  MI_MASK = 0x595 & ~0; MI_MASK = 1 << 7; __asm__ volatile("mfc0 $8,$12\n ori $8,$8,0x401\n mtc0 $8,$12\n nop" ::: "$8");
  for (;;) {
    while (!(AI(3) & 0x80000000)) { int n = 368; mix(audio[sound], n); dcache_wb(audio[sound], n * 4); AI(0) = PHYS(audio[sound]); AI(1) = n * 4; sound = (sound + 1) % 3; }
    readPads(); u32 now = vblanks; int steps = now - last; last = now; if (steps > 4) steps = 4; if (!steps) steps = 1; while (steps--) step();
    show = (show + 1) % 3; draw(fb[show]); while (DPC_STATUS & 0x100 || DPC_STATUS & 0x40) ; if (vblanks == now) idle_wait(); VI(1) = PHYS(fb[show]);
  }
}
