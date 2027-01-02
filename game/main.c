// Swirlwind: glass marbles racing through the sky. The game that comes with Prong.
#include "hw.h"
#include "maths.h"
#include "gfx.h"
void *memset(void *to, int v, unsigned long n) { // the compiler asks for these two
  u8 *p = to;
  for (; n && (u32)p & 3; n--) *p++ = v;
  for (u32 w = (v & 255) * 0x01010101u; n >= 4; n -= 4, p += 4) *(u32 *)p = w;
  while (n--) *p++ = v;
  return to;
}
void *memcpy(void *to, const void *from, unsigned long n) {
  u8 *p = to;
  const u8 *q = from;
  if (!(((u32)p | (u32)q) & 3))
    for (; n >= 4; n -= 4, p += 4, q += 4) *(u32 *)p = *(const u32 *)q;
  while (n--) *p++ = *q++;
  return to;
}
extern u32 vector[], vector_end[];
void idle(void);
static volatile u32 fields, seen; // all of them, and those that somebody sees
#ifdef DEBUG
static void say(const char *s, s32 n) { // to a debugger's port
  char t[64];
  int k = 0;
  while (*s) t[k++] = *s++;
  if (n < 0) t[k++] = '-', n = -n;
  char d[12];
  int m = 0;
  do d[m++] = '0' + n % 10, n /= 10;
  while (n);
  while (m) t[k++] = d[--m];
  t[k++] = '\n';
  for (int i = 0; i < k; i += 4) {
    IO(0x13ff0020 + i) =
        (u32)t[i] << 24 | (u32)(u8)(i + 1 < k ? t[i + 1] : 0) << 16 | (u32)(u8)(i + 2 < k ? t[i + 2] : 0) << 8 | (u8)(i + 3 < k ? t[i + 3] : 0);
    while (PIO(4) & 3);
  }
  IO(0x13ff0014) = k;
  while (PIO(4) & 3);
}
static void reveal(void) { // all that is still in the cache goes to memory, where the test tools look
  for (u32 a = 0x80000000; a < 0x80002000; a += 16) __asm__ volatile("cache 0x01,0(%0)" ::"r"(a));
}
#else
#define say(s, n)
#define reveal()
#endif

// What Prong leaves in the cartridge for the game: whose picture this is, when several play online, and for how many more
// fields it only works out again what it had guessed.
#define MAIL 0x10000ff0

// What runs rarely may be slow if that makes it smaller.
#define SMALL _Pragma("clang attribute push(__attribute__((minsize)), apply_to = function)")
#define FAST _Pragma("clang attribute pop")

#include "track.h"
#include "race.h"
#include "tracks.h"
#include "sound.h"
#include "songs.h"
#include "listen.h"
SMALL
#include "surprise.h"
#include "game.h"
#include "paint.h"
#include "world.h"
FAST
#include "models.h"
#include "ui.h"
#include "draw.h"
    SMALL
#include "menu.h"
        FAST

// ---- controllers ----
    static u8 wire[64] ALIGNED;
static u32 pads[4];
static int plugged;
static void askPads(void) { // the answer comes a little later
  u32 *p = UNCACHED(wire);
  for (int c = 0; c < 4; c++) p[c * 2] = 0xff010401, p[c * 2 + 1] = 0xffffffff;
  for (int i = 8; i < 16; i++) p[i] = 0;
  p[8] = 0xfe000000;
  p[15] = 1;
  SI(0) = PHYS(wire);
  SI(4) = 0x1fc007c0;
  while (SI(6) & 3);
  SI(0) = PHYS(wire);
  SI(1) = 0x1fc007c0;
}
static void hearPads(void) {
  while (SI(6) & 3);
  u32 *p = UNCACHED(wire);
  plugged = 0;
  for (int c = 0; c < 4; c++) {
    int there = !(p[c * 2] & 0xc000);
    plugged |= there << c;
    pads[c] = there ? p[c * 2 + 1] : 0;
  }
}

static u8 shaking, greeted[4]; // whose rumble pack runs, one bit for each controller, and how far each pack is made ready
static void shake(void) { // at most one controller is told something in a field
  for (int c = 0; c < 4; c++) {
    int want = shakes[c] > 0, bit = 1 << c, n = c;
    if (shakes[c]) shakes[c]--;
    if (!(plugged & bit)) greeted[c] = 0, shaking &= ~bit;
    if (!(plugged & bit) || want == (shaking >> c & 1)) continue;
    u32 words[16] = {0}, *p = UNCACHED(wire);
    u8 *t = (u8 *)words;
    if (!greeted[c])
      t[n] = 1, t[n + 1] = 3, n += 6; // is something plugged into it?
    else {
      int go = greeted[c] > 1;
      t[n++] = 35, t[n++] = 1, t[n++] = 3;
      t[n++] = go ? 0xc0 : 0x80, t[n++] = go ? 0x1b : 0x01; // an address and its checksum
      for (int i = 0; i < 32; i++) t[n++] = go ? want : 0x80;
      n++;
      if (go) shaking ^= bit;
    }
    if (greeted[c] < 2) greeted[c]++;
    t[n] = 0xfe, t[63] = 1;
    for (int i = 0; i < 16; i++) p[i] = words[i];
    SI(0) = PHYS(wire);
    SI(4) = 0x1fc007c0;
    while (SI(6) & 3);
    SI(0) = PHYS(wire);
    SI(1) = 0x1fc007c0;
    while (SI(6) & 3);
    return;
  }
}

// ---- what happens sixty times a second, whatever else the processor is doing ----
extern u32 context[];
static volatile u32 crash[2];
static volatile u32 spent[4]; // for the test tools: how long the game, the picture and the chips took
static volatile int running;
static u32 chipsFrom;
static int tune = -1;
static u32 sumOf(const void *p, u32 n) {
  const u32 *q = p;
  u32 a = 1, b = 0;
  for (; n >= 4; n -= 4) a += *q++, b = (b << 5 | b >> 27) + a;
  return a ^ b;
}
static void music(void) { // which song fits
  int want = game.screen < Route || game.screen == Standing ? Dawn
      : game.screen == Route                                ? 1 + game.world
      : game.screen == Results                              ? Result
      : race.phase == Counting && race.left > 160           ? -1
                                                            : 1 + game.world;
  if (game.screen == Loading || (game.screen == Route && game.made < 30)) want = -1;
  if (want != tune) play(want < 0 ? 0 : songs + want);
  tune = want;
  hurry = 1;
  if (game.screen == Drive && !game.arena)
    for (int i = 0; i < 4; i++)
      if (seats >> i & 1 && race.m[i].far > finish * 0.84f && !race.m[i].done) hurry = 1.09f; // the finish is near
  if (game.screen == Drive && game.arena && race.phase == Racing && race.clock > 1500) hurry = 1.09f;
}
void interrupt(u32 cause) {
  if (cause & 0x7c) { // never, unless there is a mistake
    crash[0] = cause;
    crash[1] = context[34];
    reveal();
    for (;;);
  }
  u32 why = MI_INTR & MI_MASK;
  if (why & IntSP) {
    SP_STATUS = 8;
    partDone();
  }
  if (why & IntDP) {
    MI_MODE = 0x800;
    pictureDone();
    spent[2] = ticks() - chipsFrom;
    spent[3]++;
  }
  if (why & IntVI) {
    VI(4) = 0;
    fields++;
    u32 t = ticks();
    while (PIO(4) & 3);
    u32 mail = IO(MAIL + 4);
    replay = mail & 255;
    seat = mail & 0x8000 ? mail >> 8 & 3 : -1;
    if (!replay) seen++, showPicture();
    askPads();
    hearPads();
    if (running) {
      game.there = plugged;
      gameStep(pads);
      seats = seat >= 0 ? 1 << seat : game.demo ? 1 : game.joined;
      listen(game.paused);
      shake();
      music();
      soundTick();
      u32 *note = (u32 *)0xa0000300; // for Prong: whether all devices still agree, and for its tests: what can be seen
      note[0] = sumOf(&race, sizeof race) ^ sumOf(&game, sizeof game);
      note[1] = fields;
      note[2] = race.phase << 16 | game.joined << 8 | game.screen;
    }
    startPart();
    spent[0] = ticks() - t;
    reveal();
  }
}
#define until(what)   \
  do {                \
    interrupts(0);    \
    while (!(what)) { \
      idle();         \
      interrupts(0);  \
    }                 \
    interrupts(1);    \
  } while (0)

SMALL
// ---- what is kept: best times ----
static struct {
  u32 mark;
  u16 best[Courses + 1];
  u8 cups[8];
  u32 sum;
} kept ALIGNED;
static void cartridge(int write, void *what, u32 bytes, u32 where) { // to or from the part of the cartridge that remembers
  store(what, bytes);
  PIO(9) = 5, PIO(10) = 12, PIO(11) = 13, PIO(12) = 2;
  interrupts(0);
  while (PIO(4) & 3);
  PIO(0) = PHYS(what);
  PIO(1) = 0x08000000 + where;
  PIO(write ? 2 : 3) = (bytes + 7 & ~7) - 1;
  while (PIO(4) & 3);
  interrupts(1);
  forget(what, bytes);
}
#define GHOSTS(course) (1024 + (course) * 3600)
static void remember(void) { // after a race
  int fresh = 0;
  for (int i = 0; i < 4; i++)
    if (seats >> i & 1 && shown.screen == Results && shown.course < Surprise && !shown.arena && scene.m[i].done) {
      u16 *b = best + shown.course;
      if (*b && *b <= scene.m[i].time) continue;
      *b = scene.m[i].time;
      fresh = 1;
    }
  if (scene.trial && shown.screen == Results && shown.course < Surprise && scene.m[0].done &&
      (runs[0].mark != 0x47480000u + shown.course || scene.m[0].time / 5 < runs[0].count)) {
    runs[0] = runs[1];
    runs[0].mark = 0x47480000u + shown.course;
    cartridge(1, runs, sizeof runs[0], GHOSTS(shown.course));
  }
  if (shown.screen == Standing && shown.mode == Tour)
    for (int i = 0; i < Racers; i++) { // how the tour ended for the best of those who play here
      u8 *c = cups + shown.cup * 4 + shown.level;
      if (shown.order[i] < 4 && seats >> shown.order[i] & 1 && (!*c || *c > i + 1)) *c = i + 1, fresh = 1;
    }
  if (!fresh) return;
  kept.mark = 0x5357524c;
  for (int i = 0; i < Courses; i++) kept.best[i] = best[i];
  for (int i = 0; i < 8; i++) kept.cups[i] = cups[i];
  kept.sum = sumOf(&kept, 4 + sizeof kept.best + sizeof kept.cups);
  cartridge(1, &kept, sizeof kept, 0);
}
static void recall(void) {
  cartridge(0, &kept, sizeof kept, 0);
  if (kept.mark != 0x5357524c || kept.sum != sumOf(&kept, 4 + sizeof kept.best + sizeof kept.cups)) return;
  for (int i = 0; i < Courses; i++) best[i] = kept.best[i];
  for (int i = 0; i < 8; i++) cups[i] = kept.cups[i];
}

static void waitingPicture(f32 done) { // while the sounds are being made
  int screen;
  until((screen = freeScreen()) >= 0);
  shown.clock = fields;
  beginPicture(screen);
  modes(CycleFill | NoDither, 0);
  colour(FillColour, 0x08510851);
  box(0, 0, WIDTH - 1, HEIGHT - 1);
  rdp(0x27000000, 0);
  writing();
  drawLogo(84);
  paper(0x30407080);
  box(90, 170, 230, 174);
  colour(PrimaryColour, 0x70d8ffff);
  box(90, 170, 90 + 140 * done, 174);
  endPicture();
}
int main(void) {
  IO(0x1fc007fc) = 8;
  u32 *v = (u32 *)0x80000180;
  for (u32 i = 0; i < vector_end - vector; i++) v[i] = vector[i];
  store(v, 128);
  for (u32 a = 0x80000180; a < 0x80000200; a += 32) __asm__ volatile("cache 0x10,0(%0)" ::"r"(a));
  startGraphics();
  forget(wire, sizeof wire);
  paintLetters("SWIRLND");
  MI_MASK = 0x996; // those of the signal processor, the video and the graphics chip
  interrupts(1);
  recall();
  for (int i = 0; i < Patches; i++) {
    if (!(i & 1)) waitingPicture(i * 0.9f / Patches);
    bake(i);
  }
  waitingPicture(0.9f);
  paintLetters(0);
  waitingPicture(0.95f);
  paintGlass();
  makeCaps();
  makeLists();
  makeTileList();
  startSound();
  game.seed = 20270101;
  game.level = 1;
#ifdef COURSE // for the test tools: straight into a race
#ifndef PLAYERS
#define PLAYERS 1
#endif
  game.joined = PLAYERS, game.mode = COURSE >= 20 ? Knock : Single, game.wanted = COURSE % 20, game.course = 99;
  for (int i = 0; i < 4; i++) game.cursor[i] = i;
  spread();
  enter(Loading);
#else
  enter(Title);
#endif
  game.curtain = -Curtain;
  until(fields >= 130); // the same moment on all devices that play together, however long their pictures took
  running = 1;
  int was = Title;
  for (;;) {
    static u32 last;
    int screen;
    until(fields != last && !replay && (screen = freeScreen()) >= 0);
    u32 t = ticks();
    interrupts(0);
    last = fields;
    shown = game;
    scene = race;
    interrupts(1);
    if (shown.screen != was && (shown.screen == Results || shown.screen == Standing)) remember();
    was = shown.screen;
    if (version != shown.version && shown.made > 1) {
      until(!inFlight); // nothing may still be drawn with the old one
      openWorld(shown.world);
      version = shown.version;
      for (int i = 0; i < 4; i++) eyes[i].ready = 0;
      if (shown.mode == Trial && shown.course < Surprise) cartridge(0, runs, sizeof runs[0], GHOSTS(shown.course));
      continue;
    }
    static u32 before;
    static int calm; // whether there was time for a picture in every field, or in every second one when the screen is split
    int late = seen - before;
    before = seen;
    written = 0;
    if ((late > (views > 1 ? 2 : 1) && late < 6) || written > OutBytes / 8 * 7)
      fine = limit(fine - 0.05f, 0.6f, 1), calm = 100;
    else if (calm)
      calm--;
    else
      fine = limit(fine + 0.004f, 0.6f, 1);
    watchEvents();
    beginPicture(screen);
    drawGame();
    endPicture();
    spent[1] = ticks() - t;
    chipsFrom = t;
  }
}
FAST
