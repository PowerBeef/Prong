// Tracks: a track is a list of pieces, six bytes each. At the start of a race they become rings, one every six units,
// and everything else (rolling, computer players, meshes, scenery) works with the rings.
#pragma once
enum { Step = 6, MaxRings = 760, MaxPieces = 96 };
typedef struct {
  V3 c;              // the middle of the surface
  Axes a;            // right, up, ahead
  f32 w, k;          // half of the width, and how much it is bent: 0 flat, PI / w a closed tube
  u8 layout, what;   // which parts of the width exist, and what is special
  u8 piece, surface;
} Ring;
enum { RailLeft = 1, RailRight = 2, Rails = 3, Magnet = 4, Boost = 8, Ramp = 16, Checkpoint = 32 }; // in what
enum { Normal, Ice, Rough };
enum { Whole, Hole, LeftHalf, RightHalf, Beam, Beams, Gap, ThinRight, ThinLeft, Layouts };
static const s8 strips[Layouts][4] = { // from, to, and a second part from, to; in sixteenths of the half width
    {-16, 16, 0, 0}, {-16, -6, 6, 16}, {-16, 1, 0, 0}, {-1, 16, 0, 0}, {-6, 6, 0, 0}, {-16, -5, 5, 16}, {0, 0, 0, 0}, {-16, 3, 10, 15}, {-15, -10, -3, 16}};

typedef struct {
  u8 rings;          // how long
  s8 turn;           // to the right, in steps of three degrees
  s8 slope;          // upwards, in degrees, at its end
  u8 shape;          // half width in the high digit, times 1 plus 3; bend in the low digit, times 22.5 degrees
  u8 what;           // flags
  u8 more;           // layout in the low digit, kind in the high one
} Piece;
enum {
  Plain_ = 0,
  Loop = 1 << 4,
  Twist = 2 << 4,
  IceP = 3 << 4,
  RoughP = 4 << 4,
  GemsP = 5 << 4,
  ItemsP = 6 << 4,
  PostsP = 7 << 4,
  SpinP = 8 << 4,
  SwingP = 9 << 4,
  StartP = 10 << 4,
  FinishP = 11 << 4,
  WallP = 12 << 4,
  DiscP = 13 << 4
};

static Ring rings[MaxRings];
static int ringCount, chunkCount;

// The state between two rings, so that the work can be spread over many fields.
static struct {
  int piece, step, done;
  f32 yaw, pitch, bank, w, k, lastPitch, lastBank, lastW, lastK, twist;
  V3 at;
} maker;

static void trackBegin(void) {
  maker = (typeof(maker)){.w = 8, .lastW = 8};
  ringCount = 0;
}
static inline f32 eased(f32 t) { return t * t * (3 - 2 * t); }
static Axes axesFrom(f32 yaw, f32 pitch, f32 bank) {
  f32 sy = sine(yaw), cy = cosine(yaw), sp = sine(pitch), cp = cosine(pitch), sb = sine(bank), cb = cosine(bank);
  V3 x = V(cy, 0, -sy), y = V(-sp * sy, cp, -sp * cy), z = V(cp * sy, sp, cp * cy);
  return (Axes){sub(times(x, cb), times(y, sb)), add(times(y, cb), times(x, sb)), z};
}
// Makes up to n more rings. Returns whether the track is complete.
static int trackMake(const Piece *list, int n) {
  while (n-- > 0 && !maker.done) {
    const Piece *p = list + maker.piece;
    if (!p->rings || ringCount >= MaxRings) {
      maker.done = 1;
      break;
    }
    int kind = p->more & 0xf0, j = maker.step;
    f32 len = p->rings, t = (j + 1) / len, e = eased(t);
    f32 edge = len > 7 ? 4 : len * 0.5f, grow = j + 0.5f < edge ? (j + 0.5f) / edge : j + 0.5f > len - edge ? (len - j - 0.5f) / edge : 1;
    f32 rate = p->turn * (3 * PI / 180) / (len - edge) * grow;                      // the turn swells and fades
    f32 w = (p->shape >> 4) + 3, k = (p->shape & 15) * (PI / 8) / w, bank = limit(rate * 3.4f, -0.6f, 0.6f);
    Ring *r = rings + ringCount++;
    if (!j) {
      maker.lastPitch = maker.pitch;
      maker.lastW = maker.w;
      maker.lastK = maker.k;
      maker.twist = 0;
    }
    f32 pitch = mix(maker.lastPitch, p->slope * (PI / 180), e);
    if (kind == Loop) pitch = maker.lastPitch + t * 2 * PI;
    if ((p->more & 15) == Gap) pitch = angle(sine(maker.lastPitch) * 44 - 46 * (j + 1) * Step / 44.0f, cosine(maker.lastPitch) * 44); // as a slow marble flies
    if (kind == Twist) maker.twist = e * 2 * PI;
    maker.yaw += rate;
    maker.pitch = pitch;
    maker.w = mix(maker.lastW, w, limit(t * 2, 0, 1));
    maker.k = mix(maker.lastK, k, limit(t * 1.5f, 0, 1));
    if (kind == DiscP) { // round, for the arena
      f32 far = len * 0.5f * Step, z = (j + 0.5f) * Step - far;
      maker.w = root(far * far - z * z);
    }
    r->a = axesFrom(maker.yaw, pitch, bank + maker.twist);
    V3 shift = V(0, 0, 0);
    if (kind == Loop) shift = times(r->a.x, (2 * w + 5) / len); // so that the way out passes the way in
    maker.at = add(more(maker.at, r->a.z, Step), shift);
    r->c = maker.at;
    r->w = maker.w;
    r->k = maker.k;
    r->layout = p->more & 15;
    r->what = p->what | (kind == Loop || kind == Twist ? Magnet : 0);
    r->surface = kind == IceP ? Ice : kind == RoughP ? Rough : Normal;
    r->piece = maker.piece;
    if (++maker.step >= p->rings) {
      if (kind == Loop) maker.pitch = maker.lastPitch;
      maker.step = 0;
      maker.piece++;
    }
  }
  return maker.done;
}

// A place near a track, seen from the ring before it.
typedef struct {
  V3 c; // the middle there
  Axes a;
  f32 w, k, f;
} Spot;
static Spot spotAt(int i, V3 p) {
  const Ring *a = rings + i, *b = a + 1;
  f32 da = dot(sub(p, a->c), a->a.z), db = -dot(sub(p, b->c), b->a.z), f = limit(da / (da + db + 1e-6f), 0, 1);
  Spot s = {between(a->c, b->c, f),
            {unit(between(a->a.x, b->a.x, f)), unit(between(a->a.y, b->a.y, f)), unit(between(a->a.z, b->a.z, f))},
            mix(a->w, b->w, f),
            mix(a->k, b->k, f),
            f};
  return s;
}
static int ringNear(int i, V3 p) { // follows a moving thing along the track
  while (i < ringCount - 2 && dot(sub(p, rings[i + 1].c), rings[i + 1].a.z) >= 0) i++;
  while (i > 0 && dot(sub(p, rings[i].c), rings[i].a.z) < 0) i--;
  return i;
}
// The point of the surface at the distance u from the middle, measured along the bend, and which way is up there.
static V3 surfaceAt(V3 c, const Axes *a, f32 k, f32 u, V3 *up) {
  f32 q = u * k;
  if (size(k) < 0.002f) {
    if (up) *up = a->y;
    return more(c, a->x, u);
  }
  f32 s = sine(q), o = cosine(q);
  if (up) *up = sub(times(a->y, o), times(a->x, s));
  return more(more(c, a->x, s / k), a->y, (1 - o) / k);
}
// Where a point is above the surface: along the bend, and how high. up gets the direction away from the surface.
static f32 heightOver(const Spot *s, V3 p, f32 *u, V3 *up) {
  V3 d = sub(p, s->c);
  f32 x = dot(d, s->a.x), y = dot(d, s->a.y);
  if (s->k < 0.002f) {
    *u = x;
    *up = s->a.y;
    return y;
  }
  f32 R = 1 / s->k, q = R - y, far = root(x * x + q * q);
  *u = angle(x, q) * R;
  *up = times(add(times(s->a.x, -x), times(s->a.y, q)), 1 / (far + 1e-6f));
  return R - far;
}
