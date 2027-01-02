// Letters, signs and bars. A letter is a few strokes between points of a grid, five wide and seven high, one character for
// each point, row by row from '0' on. At the start they become pictures with round ends, a gradient and a dark edge.
#pragma once
static const char *const strokes[] = {"AN2R EG", "BN039>B? BHMQN", "C9315IOQM", "DN02>HPN", "E40NR ?B", "F40N ?B", "G9315IOQMCA", "H0N 4R ?C", "I2P", "J4MQOI",
                                      "K0N 4@R", "L0NR", "MN0A4R", "NN0R4", "O139MQOI51", "PN039>B?", "Q139MQOI51 LR", "RN039>B? AR", "S9315:@BHMQOI", "T04 2P",
                                      "U0IOQM4", "V0P4", "W0O<Q4", "X0R 4N", "Y0A4 AP", "Z04NR", "0139MQOI51", "162P", "25139>NR", "35139>BA BHMQOI", "4Q3DH",
                                      "540:=CMQOI", "69315IOQMHB?", "704O", "8139>B@:51 @DIOQMHB", "9C@:5139MQOI", "!2F PP", "?5139>AF PP", ".PP", ",PO",
                                      ":<< KK", "'27", "-@B", "+<F @B", "/4N", ">6BJ", "<8@L", "*;G =E",
    // signs for what a marble can hold, from 'a' on
                                      "a3;A=<O", "b139MQOI51 ;= EG", "c139MQOI51 AA", "d139MQOI51 67", "e2P ?C 6L 8J", "f:>8 DHL:> DJ", 0};
enum { Glyphs = 54 };
static u8 letters[Glyphs][32 * 32] ALIGNED;
static u8 letterOf[128], letterLeft[Glyphs], letterWide[Glyphs];

static void paintLetter(int n) {
  const char *s = strokes[n] + 1;
  letterOf[(int)strokes[n][0]] = n + 1;
  int from = 4, to = 0;
  for (const char *q = s; *q; q++)
    if (*q != ' ') {
      int x = (*q - '0') % 5;
      if (x < from) from = x;
      if (x > to) to = x;
    }
  letterLeft[n] = from * 5;
  letterWide[n] = (to - from) * 5 + 9;
  static f32 far[32 * 32];
  for (int i = 0; i < 1024; i++) far[i] = 99;
  for (const char *q = s; q[1]; q++) {
    const char *e = q + 1;
    if (*q == ' ' || *e == ' ') continue;
    f32 ax = (*q - '0') % 5 * 5 + 6, ay = (*q - '0') / 5 * 3.6f + 5, dx = (*e - '0') % 5 * 5 + 6 - ax, dy = (*e - '0') / 5 * 3.6f + 5 - ay,
        l = 1 / (dx * dx + dy * dy + 0.001f);
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) {
        f32 px = x - ax, py = y - ay, t = limit((px * dx + py * dy) * l, 0, 1);
        px -= dx * t;
        py -= dy * t;
        f32 d = px * px + py * py;
        if (d < far[y * 32 + x]) far[y * 32 + x] = d;
      }
  }
  for (int i = 0; i < 1024; i++) {
    f32 d = root(far[i]), y = i >> 5, in = limit(2.9f - d, 0, 1), all = limit(5.1f - d, 0, 1);
    f32 bright = in * (y < 16 ? 1 : 0.94f - (y - 16) * 0.022f);
    letters[n][i] = (u32)(bright * 15) << 4 | (u32)(all * 15);
  }
  store(letters[n], sizeof letters[n]);
}
static void paintLetters(const char *these) { // 0: all that are still missing
  for (int n = 0; strokes[n]; n++) {
    int wanted = !these && !letterOf[(int)strokes[n][0]];
    for (const char *q = these; q && *q; q++)
      if (*q == strokes[n][0]) wanted = 1;
    if (wanted) paintLetter(n);
  }
}
static void writing(void) { // what the chips have to do before text
  modes(Cycle1 | Smooth | NoDither, FlatGlass);
  combine1(STEP(PRIMARY, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 7, PRIMARY, 7));
  colour(EnvironmentColour, 0x141530ff);
}
static f32 widthOf(const char *s, f32 k) {
  f32 w = 0;
  for (; *s; s++) w += (*s == ' ' ? 10 : letterWide[letterOf[(int)*s] - 1]) * k;
  return w;
}
static void stamp(const void *pixels, u32 format, int sw, int sh, f32 x, f32 y, f32 w, f32 h) { // a picture on the screen, stretched
  if (x + w <= 0 || y + h <= 0 || x >= WIDTH || y >= HEIGHT) return;
  tmem = 0;
  picture(0, pixels, format, sw, sh, Clamp, 0);
  int x0 = x * 4, y0 = y * 4, x1 = (x + w) * 4, y1 = (y + h) * 4, s = 0, t = 0;
  int ds = (1 << (sw + 10)) / w, dt = (1 << (sh + 10)) / h;
  if (x0 < 0) s = -x0 * ds >> 7, x0 = 0;
  if (y0 < 0) t = -y0 * dt >> 7, y0 = 0;
  rdp(0x24000000 | x1 << 12 | y1, x0 << 12 | y0);
  rdp(s << 16 | t, ds << 16 | dt);
  rdp(0x27000000, 0);
}
static f32 print(f32 x, f32 y, const char *s, u32 rgba, f32 k) { // k: 1 is 32 dots high. Returns where it ends
  colour(PrimaryColour, rgba);
  for (; *s; s++) {
    if (*s == ' ') {
      x += 10 * k;
      continue;
    }
    int n = letterOf[(int)*s] - 1;
    if (n < 0) continue;
    stamp(letters[n], IA8, 5, 5, x - (letterLeft[n] + 1.5f) * k, y, 32 * k, 32 * k);
    x += letterWide[n] * k;
  }
  return x;
}
static void centred(f32 x, f32 y, const char *s, u32 rgba, f32 k) { print(x - widthOf(s, k) / 2, y, s, rgba, k); }
static void printClock(f32 right, f32 y, const char *s, u32 rgba, f32 k) { // ends at right, and every figure takes the same room
  f32 w = 0;
  for (const char *q = s; *q; q++) w += *q > '9' || *q < '0' ? 11 * k : 27 * k;
  right -= w;
  for (char c[2] = {0}; *s; s++) {
    f32 room_ = *s > '9' || *s < '0' ? 11 * k : 27 * k;
    c[0] = *s;
    centred(right + room_ / 2, y, c, rgba, k);
    right += room_;
  }
}
static char *digits(char *o, u32 v, int least) { // writes a number, with zeros in front
  char d[12];
  int n = 0;
  do d[n++] = '0' + v % 10, v /= 10;
  while (v || n < least);
  while (n) *o++ = d[--n];
  *o = 0;
  return o;
}
static char *timeText(char *o, u32 steps) { // minutes, seconds and hundredths from sixtieths
  char *s = o;
  s = digits(s, steps / 3600, 1);
  *s++ = ':';
  s = digits(s, steps / 60 % 60, 2);
  *s++ = '.';
  digits(s, steps % 60 * 5 / 3, 2);
  return o;
}
static void paper(u32 rgba) { // plain areas that let through what is behind
  modes(Cycle1 | NoDither, FlatGlass);
  combine1(STEP(ZERO, ZERO, ZERO, PRIMARY, 7, 7, 7, PRIMARY));
  colour(PrimaryColour, rgba);
}
