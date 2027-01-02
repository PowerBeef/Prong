// Drawing: lists of commands for swirl.rsp, and what the graphics chip should do with the triangles.
#pragma once
#include "swirl.h"
#define WIDTH 320
#define HEIGHT 240
typedef struct { // a corner of a triangle
  s16 x, y, z, pad, s, t;
  u8 r, g, b, a;
} Corner;

enum { ListBytes = 128 << 10, OutBytes = 680 << 10 };
static u32 lists[2][ListBytes / 4] ALIGNED, *at, *group, *spare, *spareTo; // commands from the front, matrices and corners from the back
static u8 out[2][OutBytes] ALIGNED;
static int listNow; // two pictures can be on their way at the same time, each with its own memory

static inline void put(u32 a, u32 b) {
  at[0] = a;
  at[1] = b;
  at += 2;
}
static void rdp(u32 a, u32 b) { // a command for the graphics chip. Those that follow each other share one header
  if (group && group + 2 + (*group & 255) * 2 == at && (*group & 255) < 255)
    ++*group;
  else {
    group = at;
    put(0x01000001, 0);
  }
  put(a, b);
}
static void *room(u32 bytes) { // memory that lasts until the picture is drawn
  spare -= (bytes + 15 & ~15) / 4;
  return spare;
}
#define set(what, value) put(0x06000000 | RSP_##what, value)
static void load(u32 to, const void *from, u32 bytes) { put(0x02000000 | (bytes - 1) << 12 | to, PHYS(from)); }
static void corners(const Corner *c, int n, int to) { put(0x03000000 | (n + 1 & ~1) << 8 | to, PHYS(c)); } // up to 64, always an even number
static void triangles(const u8 *list, int n) { put(0x04000000 | n, PHYS(list)); }                         // up to 42 at a time
static void pair(int a, int b, int c, int d, int e, int f) { put(0x05000000 | a * 3 << 16 | b * 3 << 8 | c * 3, d * 3 << 16 | e * 3 << 8 | f * 3); }
static inline void call(const u32 *list) { put(0x07000000, PHYS(list)); } // a list that stays the same and ends with 08
static inline void quad(int a, int b, int c, int d) { pair(a, b, c, b, d, c); } // a b above c d

// ---- the graphics chip ----
enum { // colour inputs
  COMBINED,
  TEXEL0,
  TEXEL1,
  PRIMARY,
  SHADE,
  ENVIRONMENT,
  ONE,
  NOISE,
  ZERO = 31,
  TEXEL0_ALPHA = 8,
  TEXEL1_ALPHA,
  PRIMARY_ALPHA,
  SHADE_ALPHA,
  ENVIRONMENT_ALPHA,
  LOD
};
// (a - b) * c + d, for colour and for alpha, in the first and the second step
#define STEP(a, b, c, d, e, f, g, h) a, b, c, d, e, f, g, h
static void combine2(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 i, u32 j, u32 k, u32 l, u32 m, u32 n, u32 o, u32 p) {
  rdp(0x3c000000 | (a & 15) << 20 | (c & 31) << 15 | (e & 7) << 12 | (g & 7) << 9 | (i & 15) << 5 | (k & 31),
      (b & 15) << 28 | (j & 15) << 24 | (m & 7) << 21 | (o & 7) << 18 | (d & 7) << 15 | (f & 7) << 12 | (h & 7) << 9 | (l & 7) << 6 | (n & 7) << 3 | (p & 7));
}
#define combine1(...) combine2(__VA_ARGS__, __VA_ARGS__)
enum {
  Cycle1 = 0,
  Cycle2 = 1 << 20,
  CycleFill = 3 << 20,
  Perspective = 1 << 19,
  Mipmaps = 1 << 16,
  Smooth = 1 << 13,
  Plain = 3 << 10,
  NoDither = 0xf0,
  Solid = 0x00552078,
  SolidNoDepth = 0x00552048,
  Fogged = (int)0xc8112078,
  Glass = 0x005049d8,
  GlassNoDepth = 0x005041c8,
  FoggedGlass = (int)0xc81049d8,
  Decal = 0x00552d58,
  GlassDecal = 0x00504dd8,
  FoggedDecal = (int)0xc8104dd8,
  FlatGlass = 0x00504340
};
static void modes(u32 high, u32 low) {
  rdp(0x27000000, 0);
  rdp(0x2f000000 | Plain | high, low);
}
static void colour(int which, u32 rgba) { rdp(which << 24, rgba); }
enum { FillColour = 0x37, FogColour, BlendColour, PrimaryColour, EnvironmentColour };
static void box(int x0, int y0, int x1, int y1) { rdp(0x36000000 | (x1 * 4) << 12 | y1 * 4, (x0 * 4) << 12 | y0 * 4); } // both corners are in it
static void window(int x0, int y0, int x1, int y1) { rdp(0x2d000000 | (x0 * 4) << 12 | y0 * 4, (x1 * 4) << 12 | y1 * 4); }
enum { Shaded = 4, Textured = 2, Deep = 1 };
static void style(int bits, int cull) {
  set(Triangle, (8 | bits) << 24);
  set(Cull, cull);
}

// ---- cameras ----
typedef struct {
  V3 eye;
  Axes to;
  f32 zoom;            // 1 / tan of half the height
  f32 near, far;
  int x, y, w, h;      // where on the screen
  f32 fogStart, fogEnd;
} Camera;
static Camera camera;
static const Camera *const cam = &camera;
enum { Near = 16 };    // steps per unit of length in the signal processor

static void view(const Camera *c) {
  camera = *c;
  s16 *v = room(112);
  int mx = (c->x * 2 + c->w) * 2, my = (c->y * 2 + c->h) * 2;
  f32 norm = 20 / (c->far * Near), a = c->fogStart * norm * Near, b = c->fogEnd * norm * Near, f = 32767 / (b - a);
  s16 half[5][4] = {{c->w * 2, -c->h * 2, 0x7fff, (s16)limit(f, 0, 32767)},
                    {mx, my, 0, (s16)limit(-a * f, -32768, 0)},
                    {c->x * 4, c->y * 4, -32768, (s16)(c->near * Near)},
                    {(c->x + c->w) * 4, (c->y + c->h) * 4, 0x7fff, 0x7fff},
                    {7900, 7900, 0x7fff, 0x7fff}};
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 8; k++) v[i * 8 + k] = half[i][k & 3];
  load(RSP_View, v, 80);
  set(Norm, (u32)(norm * 65536) << 16);
  window(c->x, c->y, c->x + c->w, c->y + c->h);
}
// Where a model stands: its axes and its place in the world, and how long one step of its numbers is.
static void matrixInto(s16 *m, const Axes *a, V3 place, f32 step) {
  const Camera *c = cam;
  f32 fy = c->zoom * Near, fx = fy * c->h / c->w, deep = c->far / (c->far - c->near);
  V3 d = sub(place, c->eye), right = times(c->to.x, fx), up = times(c->to.y, fy), ahead = times(c->to.z, Near);
  for (int i = 0; i < 4; i++) {
    V3 v = i < 3 ? times((&a->x)[i], step) : d;
    f32 w = dot(v, ahead), n[4] = {dot(v, right), dot(v, up), (i < 3 ? w : w - c->near * Near) * deep, w};
    for (int k = 0; k < 4; k++) {
      s32 q = (s32)(limit(n[k], -32767, 32767) * 65536.0f);
      m[i * 4 + k] = q >> 16;
      m[i * 4 + k + 16] = q;
    }
  }
}
static void matrix(const Axes *a, V3 place, f32 step) {
  s16 *m = room(64);
  matrixInto(m, a, place, step);
  load(RSP_Matrix, m, 64);
}
static const Axes world = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
static void aim(Camera *c, V3 eye, V3 to, V3 up) {
  c->eye = eye;
  c->to.z = unit(sub(to, eye));
  c->to.x = unit(cross(up, c->to.z));
  c->to.y = cross(c->to.z, c->to.x);
}

// ---- pictures on triangles ----
enum { RGBA16 = 0 << 21 | 2 << 19, IA16 = 3 << 21 | 2 << 19, IA8 = 3 << 21 | 1 << 19, I8 = 4 << 21 | 1 << 19, I4 = 4 << 21 | 0 << 19, IA4 = 3 << 21 | 0 << 19 };
static inline int bitsOf(u32 format) { return 4 << (format >> 19 & 3); }
enum { Repeat = 0, Mirror = 1, Clamp = 2 };
static int tmem; // where the next one goes, in 64 bit words
// Loads a picture of 2^sw by 2^sh dots and describes it as a tile.
static void picture(int tile, const void *pixels, u32 format, int sw, int sh, int edge, int shift) {
  int w = 1 << sw, h = 1 << sh, line = w * bitsOf(format) / 64, words = w * h * bitsOf(format) / 16;
  if (!line) line = 1;
  rdp(0x3d000000 | RGBA16, PHYS(pixels));
  rdp(0x35000000 | RGBA16 | tmem, 7 << 24);
  rdp(0x33000000, 7 << 24 | (words - 1) << 12 | (2048 + line - 1) / line);
  rdp(0x35000000 | format | line << 9 | tmem, tile << 24 | (edge << 18 | sh << 14 | shift << 10 | edge << 8 | sw << 4 | shift));
  rdp(0x32000000, tile << 24 | (w * 4 - 4) << 12 | (h * 4 - 4));
  tmem += line * h;
}

// ---- pictures on the screen ----
enum { Screens = 4 }; // one is seen, one waits for that, and two are being drawn
static u16 screens[Screens][WIDTH * HEIGHT] __attribute__((aligned(64))), depths[WIDTH * HEIGHT] __attribute__((aligned(64)));
enum { Free, Drawing, Waiting, Shown };
static volatile u8 screenState[Screens];
static volatile int inFlight; // pictures that are not finished yet

// A picture goes to the signal processor in parts, so that it can begin while the rest is still being written down.
enum { MaxParts_ = 32 };
static struct {
  u32 *list;
  u8 *to;      // where the graphics chip's commands go. 0: behind those of the part before
} queue[MaxParts_];
static u32 *partFrom;
static volatile u32 partsReady, partsDone;
static volatile int partBusy;
static volatile int replay; // online, when something is worked out again: nothing of it will be seen
#ifdef DEBUG
static volatile u32 chipTime, chipFrom, filled,
    left_ =
        ListBytes; // for the test tools: how long the signal processor has worked, the most that it has written for one picture, and what was left of the list's memory
#endif
static volatile u32 written; // the most that the signal processor has made for a picture lately, in bytes
static u8 flying[4]; // the screens of the pictures on their way, in order
static volatile u32 flightFrom, flightTo;

static u32 *volatile soundWaits; // a list for the sound goes first, whatever is being drawn
static void startPart(void) { // with interrupts off
  if (partBusy || (!soundWaits && (partsDone == partsReady || replay))) return;
  if (soundWaits) {
    SP_DMEM(RSP_Task) = PHYS(soundWaits);
    soundWaits = 0;
    partBusy = 2;
    SP_PC = RSP_Hear & 0xfff;
    SP_STATUS = 0x12d;
    return;
  }
  int n = partsDone % MaxParts_;
  SP_DMEM(RSP_Task) = PHYS(queue[n].list);
  if (queue[n].to) SP_DMEM(RSP_Task + 4) = PHYS(queue[n].to);
  partBusy = 1;
#ifdef DEBUG
  chipFrom = ticks();
#endif
  DPC_STATUS = 0x15;
  SP_PC = 0;
  SP_STATUS = 0x12d; // go, and say so at the end
}
static void partDone(void) { // the signal processor says that it has come to the end of a list
  if (!partBusy) return;
  if (partBusy == 1) {
    u32 n = (SP_DMEM(RSP_Task + 4) - PHYS(out[0])) % OutBytes;
    if (n > written) written = n;
    partsDone++;
#ifdef DEBUG
    chipTime += ticks() - chipFrom;
    if (n > filled) filled = n;
#endif
  }
  partBusy = 0;
  startPart();
}
static void pictureDone(void) { // the graphics chip says that a picture is complete
  if (flightFrom == flightTo) return;
  for (int i = 0; i < Screens; i++)
    if (screenState[i] == Waiting) screenState[i] = Free; // there is a newer one
  screenState[flying[flightFrom++ & 3]] = Waiting;
  inFlight--;
}
static void showPicture(void) { // between two pictures of the television
  for (int i = 0; i < Screens; i++)
    if (screenState[i] == Waiting) {
      for (int k = 0; k < Screens; k++)
        if (screenState[k] == Shown) screenState[k] = Free;
      screenState[i] = Shown;
      VI(1) = PHYS(screens[i]);
      return;
    }
}
static int freeScreen(void) {
  if (inFlight > 1) return -1;
  for (int i = 0; i < Screens; i++)
    if (screenState[i] == Free) return i;
  return -1;
}
static int firstPart;
static void handOver(int last) {
  if (last) rdp(0x29000000, 0);
  put(0, 0);
  store(partFrom, (u8 *)at - (u8 *)partFrom);
  store(spare, (u8 *)spareTo - (u8 *)spare);
  spareTo = spare;
  interrupts(0);
  int n = partsReady++ % MaxParts_;
  queue[n].list = partFrom;
  queue[n].to = firstPart ? out[listNow] : 0;
  firstPart = 0;
  startPart();
  interrupts(1);
  partFrom = at;
  group = 0;
}
static void beginPicture(int screen) {
  listNow ^= 1;
  at = partFrom = lists[listNow];
  spare = spareTo = lists[listNow] + ListBytes / 4;
  group = 0;
  firstPart = 1;
  interrupts(0);
  screenState[screen] = Drawing;
  flying[flightTo++ & 3] = screen;
  inFlight++;
  interrupts(1);
  set(Full, PHYS(out[listNow]) + OutBytes - 8192);
  window(0, 0, WIDTH, HEIGHT);
  modes(CycleFill | NoDither, 0);
  rdp(0x3f000000 | RGBA16 | (WIDTH - 1), PHYS(depths));
  colour(FillColour, 0xfffcfffc);
  box(0, 0, WIDTH - 1, HEIGHT - 1);
  rdp(0x27000000, 0);
  rdp(0x3f000000 | RGBA16 | (WIDTH - 1), PHYS(screens[screen]));
  rdp(0x3e000000, PHYS(depths));
}
static void endPicture(void) {
  handOver(1);
#ifdef DEBUG
  u32 n = (u8 *)spare - (u8 *)at;
  if (n < left_ || n > ListBytes) left_ = n;
#endif
}
static void startGraphics(void) {
  const u32 *from[2] = {rspData, rspText};
  const u32 bytes[2] = {sizeof rspData, sizeof rspText};
  for (int i = 0; i < 2; i++) {
    store(from[i], bytes[i]);
    IO(0x04040000) = i * 0x1000;
    IO(0x04040004) = PHYS(from[i]);
    IO(0x04040008) = (bytes[i] + 7 & ~7) - 1;
    while (IO(0x04040018));
  }
  static const u32 video[] = {0x13016, 0, WIDTH, 2, 0, 0x03e52239, 0x20d, 0xc15, 0x0c150c15, 0x006c02ec, 0x002501ff, 0x000e0204, 0x200, 0x400};
  for (int i = 1; i < 14; i++)
    if (i != 4) VI(i) = i == 1 ? PHYS(screens[0]) : video[i];
  VI(0) = video[0];
  screenState[0] = Shown;
}
