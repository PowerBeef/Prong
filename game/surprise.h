// A new track every time, put together from short stretches that go well with each other.
#pragma once
static Piece surprise[64];
static void invent(u32 seed) {
  static const Piece start[] = {START, P(14, 0, -11, 9, 0, Rails, GemsP), {0}}, end[] = {P(14, 0, -11, 9, 0, Rails | Boost, 0), END}, boxes[] = {BOXES, {0}};
  static const Piece parts[][5] = {
      {P(18, 75, -8, 9, 0, Rails, 0)}, {P(20, 105, -8, 10, 2, Rails, GemsP)}, {P(20, 90, -7, 11, 2, Rails, IceP)}, {P(22, 120, -8, 13, 4, 0, GemsP), P(8, 0, -4, 9, 0, Rails, 0)},
      {P(12, 0, -9, 9, 0, Rails | Boost, 0), P(7, 0, 12, 8, 0, Rails | Ramp, 0), P(8, 0, 0, 8, 0, 0, Gap), P(14, 0, -10, 13, 0, Rails, 0)},
      {P(24, 0, -6, 17, 8, 0, GemsP), P(12, 0, -5, 10, 0, Rails, 0)}, {P(12, 0, -10, 9, 0, Rails | Boost, 0), LOOP, P(12, 0, -6, 9, 0, Rails, 0)},
      {P(24, 0, -4, 9, 0, 0, Twist), P(12, 0, -5, 10, 0, Rails, 0)}, {P(16, 0, -7, 10, 0, Rails, PostsP)}, {P(18, 0, -5, 9, 0, Rails, SpinP)}, {P(18, 0, -6, 10, 0, Rails, SwingP)},
      {P(14, 0, -7, 10, 0, Rails, WallP)}, {P(14, 0, -7, 10, 0, 0, Hole)}, {P(14, 0, -6, 10, 0, 0, Beams)}, {P(12, 0, -5, 9, 0, 0, Beam)}, {P(16, 60, -8, 9, 0, Rails, RoughP)},
      {P(12, 0, -6, 10, 0, 0, LeftHalf), P(12, 0, -6, 10, 0, 0, RightHalf)}, {P(20, -75, -8, 14, 4, 0, GemsP), P(8, 0, -4, 9, 0, Rails, 0)}};
  enum { Parts = sizeof parts / sizeof *parts };
  Piece *o = surprise;
  int way = 0, made = 0, before = -1;
  for (const Piece *p = start; p->rings; p++) *o++ = *p;
  for (int n = 1; made < 330; n++) {
    int k = (dice(&seed) >> 8) % Parts;
    if (k == before) k = (k + 1) % Parts;
    before = k;
    if (n & 1 && k > 3) k = (dice(&seed) >> 8) & 3; // every second one is a curve
    const Piece *p = n % 4 == 3 ? boxes : parts[k];
    for (int i = 0; i < 5 && p[i].rings; i++) {
      *o = p[i];
      if (o->turn) { // never back to where it came from
        if (way * o->turn > 0 || (!way && dice(&seed) & 256)) o->turn = -o->turn;
        way += o->turn;
      }
      made += o->rings;
      o++;
    }
  }
  for (const Piece *p = end; p->rings; p++) *o++ = *p;
  o->rings = 0;
}
