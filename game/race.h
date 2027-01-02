// A race: eight marbles, what lies and moves on the track, and the computer's players. Nothing in here may depend on what
// is drawn: every device that takes part online works it out by itself, sixty times a second, from the same controllers.
#pragma once
enum { Racers = 8, MaxFeatures = 300, MaxThings = 12 };
#define DT (1 / 60.0f)
#define GRAVITY 46.0f

enum { Gem, Box, Post, Spinner, Swing, Pane, Pad }; // kinds of features
typedef struct {
  V3 p, up;
  f32 u, size, phase;
  s16 ring;
  u8 kind, piece;
} Feature;
static Feature features[MaxFeatures];
static s16 featureOf[MaxRings]; // the first feature at or after a ring
static int featureCount, finish;

enum { NoItem, Comet, Titan, Pulse, Bubble, Frost, Swap, Items };
enum { Rolling, Falling, Returning, Trapped, Out };
enum { KeyA = 0x8000, KeyB = 0x4000, KeyZ = 0x2000, KeyStart = 0x1000, KeyR = 0x10, KeyL = 0x20 };
typedef struct {
  V3 p, v, up, spin;     // place, speed, away from the surface, and the axis it turns around times the speed
  V3 ax, ay;             // how it is turned
  f32 r, u, h, far;      // size, place across the track, height over it, and how far it has come in rings
  f32 energy, lane, mood, top;
  s16 ring, safe;
  u16 time;              // at the finish
  u16 idle;              // fields without a hand on the controller
  u8 state, clock;       // what it is doing, and for how long still
  u8 ground, jump;       // fields since it touched the track, and since somebody wanted to jump
  u8 item, turning;      // what it holds, and how long the choice still turns
  u8 comet, titan, slip, push, wait; // how long these last, by 2 fields
  u8 rank, done, human, look;
  u8 boosting, rail, hurt, eager;
  s8 sx, sy;
  u16 keys, pressed;
} Marble;
enum { Shot = 1, Patch, Wave };
typedef struct {
  V3 p, v, up;
  f32 u;
  s16 ring, life;
  u8 kind, owner;
} Thing;

// What others want to know about: sounds and sparks. Written by the race, read by the sound and the pictures.
enum {
  NoEvent,
  Clink,
  Jumped,
  Landed,
  GotGem,
  GotBox,
  GotItem,
  Boosted,
  Padded,
  Hit,
  Shatter,
  Fell,
  Back,
  UsedComet,
  UsedTitan,
  UsedPulse,
  UsedBubble,
  UsedFrost,
  UsedSwap,
  Caught,
  Count,
  Go,
  Finished,
  Scrape,
  Select,
  Accept,
  Cancel
};
typedef struct {
  V3 p;
  f32 power;
  u8 kind, who;
  u16 number;
} Event;
enum { MaxEvents = 32 };

typedef struct {
  u32 seed, clock;       // clock counts the fields of this race
  Marble m[Racers];
  Thing things[MaxThings];
  u8 gone[MaxFeatures];  // until a feature is there again, by 2 fields
  Event events[MaxEvents];
  u16 eventCount;
  u8 phase, order[Racers], humans, level, doneCount, count, trial,
      arena; // count: how many marbles take part. trial: against the clock. arena: who stays on it wins
  s16 left;              // fields until something happens
} Race;
enum { Ready, Counting, Racing, Over };
static Race race;
static V3 arenaMiddle;

static void tell(int kind, int who, V3 p, f32 power) {
  Event *e = race.events + (race.eventCount % MaxEvents);
  *e = (Event){p, power, kind, who, ++race.eventCount};
}

// ---- what lies on the track ----
static Feature *feature(int kind, int ring, f32 u, f32 high) {
  if (featureCount >= MaxFeatures) return features;
  Feature *f = features + featureCount++;
  const Ring *r = rings + ring;
  V3 up;
  *f = (Feature){.p = surfaceAt(r->c, &r->a, r->k, u, &up), .u = u, .ring = ring, .kind = kind, .piece = r->piece};
  f->up = up;
  f->p = more(f->p, up, high);
  return f;
}
static void placeFeatures(const Piece *list) {
  featureCount = 0;
  arenaMiddle = between(rings[0].c, rings[ringCount - 1].c, 0.5f);
  finish = ringCount - 16;
  for (int i = 0; i < ringCount - 1; i++) {
    featureOf[i] = featureCount;
    const Ring *r = rings + i;
    const Piece *p = list + r->piece;
    int j = 0, kind = p->more & 0xf0, n = p->rings;
    while (i - j > 0 && rings[i - j - 1].piece == r->piece) j++;
    f32 w = r->w, side = r->piece & 1 ? 1 : -1, t = (f32)j / n;
    if (r->what & Boost && j == n / 2) {
      for (int k = -1; k <= 1; k++) feature(Pad, i, w > 9 ? k * w * 0.58f : k * 2.2f, 0.05f)->size = 2.1f;
    }
    if (kind == DiscP && j & 1 && j < 7)
      for (int k = -1; k < 2; k += 2) feature(Box, i, k * (j == 3 ? 12 : 5), 2.4f)->phase = j + k;
    if (kind == GemsP && !(j & 1)) feature(Gem, i, sine(t * 2 * PI) * w * 0.6f * side, 1.3f)->phase = i * 0.4f;
    if (kind == ItemsP && j == n / 2)
      for (int k = 0; k < 4; k++) feature(Box, i, (k - 1.5f) * w * 0.48f, 1.9f)->phase = k * 0.9f;
    if (kind == PostsP && j % 3 == 1)
      for (int k = 0; k < 2; k++) feature(Post, i, ((j / 3 & 1 ? 0.25f : 0.62f) * (k ? 1 : -1)) * w, 0)->size = 0.9f;
    if (kind == SpinP && j % 9 == 4) {
      Feature *f = feature(Spinner, i, 0, 0.8f);
      f->size = w * 0.86f;
      f->phase = side * (1.5f + (j > 9) * 0.3f);
    }
    if (kind == SwingP && j % 6 == 3) {
      Feature *f = feature(Swing, i, 0, 2.3f);
      f->size = 2.3f;
      f->phase = j * 0.5f;
    }
    if (kind == WallP && j % 7 == 3)
      for (int k = -1; k <= 1; k++)
        if (k != (j / 7 + r->piece) % 3 - 1) feature(Pane, i, k * w * 0.66f, 1.5f)->size = w * 0.32f;
  }
  for (int i = ringCount - 1; i < MaxRings; i++) featureOf[i] = featureCount;
}
static inline f32 swingAt(const Feature *f, u32 clock) { return sine(clock * 0.035f + f->phase) * rings[f->ring].w * 0.8f; }
static V3 swingPlace(const Feature *f, u32 clock) { // hangs from above: higher at the sides
  f32 u = swingAt(f, clock);
  const Ring *r = rings + f->ring;
  return more(more(f->p, r->a.x, u), r->a.y, u * u * 0.02f);
}
static inline f32 spinAngle(const Feature *f, u32 clock) { return clock * DT * f->phase; }

// ---- marbles ----
static const f32 Weight[] = {1, 1.25f, 0.85f, 1, 1.1f, 0.9f, 1.15f, 1};
static int inside(const Ring *r, f32 w, f32 u, f32 more) { // is there ground at this place?
  const s8 *s = strips[r->layout];
  f32 a = u / w * 16, e = more / w * 16;
  return (s[1] > s[0] && a > s[0] - e && a < s[1] + e) || (s[3] > s[2] && a > s[2] - e && a < s[3] + e);
}
static void turnMarble(Marble *m) {
  f32 speed = length(m->spin);
  if (speed < 0.01f) return;
  V3 axis = times(m->spin, 1 / speed);
  m->ax = unit(turned(m->ax, axis, speed * DT));
  m->ay = turned(m->ay, axis, speed * DT);
  m->ay = unit(sub(m->ay, times(m->ax, dot(m->ax, m->ay))));
}
static void setDown(Marble *m, int ring, f32 u, f32 high) { // puts a marble onto the track, not moving
  const Ring *r = rings + ring;
  V3 up;
  m->p = surfaceAt(r->c, &r->a, r->k, u, &up);
  m->p = more(more(m->p, up, high), r->a.z, 0.5f);
  m->up = up;
  m->v = V(0, 0, 0);
  m->ring = ring;
  m->u = u;
  m->h = high;
}
static void fling(Marble *m, V3 away, f32 power) { // hit by something strong
  if (m->comet || m->titan || m->state) return;
  m->v = add(times(m->v, 0.45f), add(times(away, power), times(m->up, power * 0.5f)));
  m->hurt = 25;
  m->ground = 10;
}
static int ahead(int who, int steps) { // who is that many places in front
  int k = race.m[who].rank - steps;
  return k >= 0 && k < race.count ? race.order[k] : -1;
}
static void use(int i) {
  Marble *m = race.m + i;
  const Ring *r = rings + m->ring;
  int kind = m->item, what = 0;
  m->item = NoItem;
  Thing *t = 0;
  for (int k = 0; k < MaxThings && !t; k++)
    if (!race.things[k].life) t = race.things + k;
  if (kind == Comet) m->comet = 90, what = UsedComet;
  if (kind == Titan) m->titan = 200, what = UsedTitan;
  if (kind == Pulse) {
    what = UsedPulse;
    for (int k = 0; k < race.count; k++)
      if (k != i && !race.m[k].done) {
        V3 d = sub(race.m[k].p, m->p);
        f32 l = length(d);
        if (l < 17) fling(race.m + k, times(d, 1 / (l + 0.1f)), 30 - l);
      }
    if (t) *t = (Thing){m->p, V(0, 0, 0), m->up, m->u, m->ring, 24, Wave, i};
  }
  if (kind == Bubble && t) {
    what = UsedBubble;
    *t = (Thing){more(m->p, r->a.z, 3), times(r->a.z, 0), m->up, m->u, m->ring, 300, Shot, i};
    t->v.x = limit(dot(m->v, r->a.z) + 26, 60, 110); // how fast it goes
  }
  if (kind == Frost && t) {
    what = UsedFrost;
    V3 up, p = surfaceAt(r->c, &r->a, r->k, m->u, &up);
    *t = (Thing){more(p, up, 0.1f), V(0, 0, 0), up, m->u, m->ring, 900, Patch, i};
  }
  if (kind == Swap) {
    what = UsedSwap;
    int k = ahead(i, 1);
    if (k >= 0 && !race.m[k].done && !race.m[k].state) {
      Marble *o = race.m + k;
      tell(UsedSwap, k, o->p, 1);
#define EXCHANGE(x)        \
  do {                     \
    typeof(m->x) q = m->x; \
    m->x = o->x;           \
    o->x = q;              \
  } while (0)
      EXCHANGE(p);
      EXCHANGE(v);
      EXCHANGE(up);
      EXCHANGE(ring);
      EXCHANGE(safe);
      EXCHANGE(u);
      EXCHANGE(far);
      EXCHANGE(ground);
#undef EXCHANGE
    }
  }
  tell(what, i, m->p, 1);
}
static void moveMarble(int i) {
  Marble *m = race.m + i;
  if (m->state == Out) return;
  f32 size_ = (m->titan ? 2.1f : 1) * (race.arena ? 1.7f : 1);
  m->r += (size_ - m->r) * 0.15f;
  if (!(race.clock & 1)) {
    if (m->comet) m->comet--;
    if (m->titan) m->titan--;
    if (m->slip) m->slip--;
  }
  if (m->push) m->push--;
  if (m->hurt) m->hurt--;
  if (m->ground < 99) m->ground++;
  if (m->jump < 99) m->jump++;
  if (m->pressed & KeyA) m->jump = 0;
  m->boosting = m->rail = 0;
  if (m->turning && !--m->turning) { // the choice has come to rest. Who is behind gets the better things
    static const u8 first[] = {Frost, Frost, Pulse, Bubble}, middle[] = {Bubble, Titan, Pulse, Swap, Frost, Bubble},
                    last[] = {Comet, Comet, Titan, Swap, Bubble};
    u32 q = dice(&race.seed) >> 8;
    static const u8 round[] = {Titan, Pulse, Frost, Pulse};
    m->item = race.trial ? Comet : race.arena ? round[q & 3] : m->rank < 2 ? first[q % 4] : m->rank < 5 ? middle[q % 6] : last[q % 5];
    tell(GotItem, i, m->p, 1);
  }
  if (m->pressed & KeyB && m->item && !m->state)
    use(i);
  else if (m->pressed & KeyB)
    m->eager = 1; // without anything to use, B is for speed
  if (!(m->keys & KeyB)) m->eager = 0;

  if (m->state == Returning) { // carried back in a bubble
    const Ring *r = rings + m->safe;
    V3 up, to = more(surfaceAt(r->c, &r->a, r->k, 0, &up), up, 1.2f + m->clock * 0.06f);
    m->p = between(m->p, to, 0.12f);
    m->v = V(0, 0, 0);
    m->up = up;
    m->ring = m->safe;
    m->u = 0;
    m->far = m->safe;
    if (!--m->clock) {
      m->state = Rolling;
      m->v = times(r->a.z, 24);
      m->ground = 99;
      tell(Back, i, m->p, 1);
    }
    return;
  }
  m->ring = ringNear(m->ring, m->p);
  const Ring *g = rings + m->ring;
  Spot s = spotAt(m->ring, m->p);
  V3 up;
  f32 u, h = heightOver(&s, m->p, &u, &up);
  int magnet = g->what & Magnet;
  V3 side = cross(up, s.a.z), pull = magnet ? times(up, -GRAVITY * 1.3f) : V(0, -GRAVITY, 0);
  m->u = u;
  m->h = h;
  m->far = m->ring + s.f;
  if (m->state == Trapped) { // in somebody's bubble: floats on, slowly
    m->v = add(times(m->v, 0.94f), times(s.a.z, 0.5f));
    m->v = more(m->v, up, (2.6f - h) * 0.5f);
    m->p = more(m->p, m->v, DT);
    turnMarble(m);
    if (!--m->clock) m->state = Rolling;
    return;
  }
  int touches = m->state == Rolling && h < m->r && h > -2.2f && inside(g, s.w, u, 0.35f) && (!race.arena || size(dot(sub(m->p, s.c), s.a.z)) < 1);
  f32 speed = dot(m->v, s.a.z), grip = g->surface == Ice || m->slip ? 0.12f : 1;
  V3 push = V(0, 0, 0);
  if (touches) {
    f32 into = dot(m->v, up);
    m->p = more(m->p, up, m->r - h);
    if (into < 0) {
      m->v = more(m->v, up, -into * (into < -12 && !magnet ? 1.28f : 1));
      if (into < -7) tell(Landed, i, m->p, -into);
    }
    m->ground = 0;
    m->up = up;
    if (g->layout == Whole && !(g->what & Ramp) && !magnet) m->safe = m->ring;
  } else if (magnet && m->state == Rolling && h < 6 && h > 0)
    m->up = up;
  // rails
  if (h < 2.1f && h > -1 && m->state == Rolling) {
    f32 over = size(u) - (s.w - m->r * 0.9f);
    if (over > 0 && g->what & (u > 0 ? RailRight : RailLeft)) {
      f32 way = u > 0 ? 1 : -1, across = dot(m->v, side) * way;
      m->p = more(m->p, side, -way * over);
      if (across > 0) {
        m->v = more(m->v, side, -way * across * 1.45f);
        if (across > 5) tell(Scrape, i, more(m->p, side, way * m->r), across);
      }
      m->rail = u > 0 ? 2 : 1;
    }
  }
  f32 sx = m->sx * (1 / 76.0f), sy = m->sy * (1 / 76.0f);
  sx = limit(sx, -1, 1);
  sy = limit(sy, -1, 1);
  if (race.arena) {
    V3 way = add(times(s.a.x, sx), times(s.a.z, sy)), out = sub(m->p, arenaMiddle);
    out.y = 0;
    push = m->ground < 2 ? more(times(way, 38), m->v, -0.8f) : times(way, 14);
    push = more(push, out, limit((race.clock - 1500) * 0.00045f, 0, 1.8f)); // after a while it gets hard to stay
    m->energy = limit(m->energy + DT * 0.25f, 0, 1);
    if (m->pressed & (KeyZ | KeyB) && m->energy > 0.3f && !m->push && (m->pressed & KeyZ || m->eager)) { // a dash
      if (size(sx) + size(sy) < 0.3f) way = m->v;
      m->v = more(m->v, unit(way), 23);
      m->energy -= 0.3f;
      m->push = 16;
      tell(Boosted, i, m->p, 1);
    }
    if (m->push) m->boosting = 1;
  } else if (m->ground < 2) {
    f32 across = dot(m->v, side);
    push = add(times(s.a.z, sy * (sy > 0 ? 25 : 34)), times(side, sx * 40 * (0.3f + 0.7f * grip)));
    push = more(push, side, -across * grip * (size(sx) > 0.2f ? 1.1f : 2.6f)); // it likes to go where the track goes
    if (g->surface == Rough) push = more(push, m->v, -0.5f);
  } else
    push = add(times(s.a.z, sy * 9), times(side, sx * 17));
  if (!race.arena && (m->keys & KeyZ || m->eager) && m->energy > 0 && !m->hurt) {
    if (!m->push) tell(Boosted, i, m->p, 1);
    m->push = 8;
    m->energy -= DT * 0.42f;
    m->boosting = 1;
    push = more(push, s.a.z, 44);
  }
  if (m->comet) {
    push = more(push, s.a.z, (92 - speed) * 2.5f);
    m->boosting = 2;
  }
  if (m->jump < 7 && m->ground < 7) {
    f32 rise = dot(m->v, m->up);
    m->v = more(m->v, m->up, 17.5f - (rise < 0 ? rise : rise * 0.5f));
    m->jump = 99;
    m->ground = 10;
    tell(Jumped, i, m->p, 1);
  }
  f32 fast = length(m->v), slow = fast * (m->ground < 2 ? 0.0128f : 0.006f) + (m->ground < 2 ? 0.05f : 0);
  m->v = more(m->v, add(push, pull), DT);
  m->v = times(m->v, 1 - limit(slow * DT, 0, 0.5f));
  m->p = more(m->p, m->v, DT);
  if (m->ground < 2) m->spin = times(cross(m->up, m->v), 1 / m->r);
  turnMarble(m);

  // over the edge
  if (m->state == Rolling && ((!magnet && m->p.y < s.c.y - 9) || (magnet && m->ground > 55 && m->ground < 99) || h < -9 || h > 40 || size(u) > s.w + 40)) {
    m->state = Falling;
    m->clock = 36;
    if (race.arena && race.phase == Racing) m->done = race.left--, m->time = race.clock;
    tell(Fell, i, m->p, 1);
  } else if (m->state == Falling && !--m->clock) {
    if (race.arena) {
      m->state = Out;
      return;
    }
    int k = m->ring > m->safe ? m->ring : m->safe;
    while (k < ringCount - 8 && (rings[k].layout != Whole || rings[k].what & (Ramp | Magnet))) k++;
    m->safe = k + (k > m->safe);
    m->state = Returning;
    m->clock = 60;
    m->p = more(m->p, V(0, 1, 0), 14);
  }
}
static void touchFeatures(int i) {
  Marble *m = race.m + i;
  if (m->state) return;
  int from = m->ring > 2 ? m->ring - 2 : 0;
  for (int k = featureOf[from]; k < featureOf[m->ring + 3 < MaxRings ? m->ring + 3 : MaxRings - 1]; k++) {
    Feature *f = features + k;
    if (race.gone[k]) continue;
    V3 d = sub(m->p, f->kind == Swing ? swingPlace(f, race.clock) : f->p);
    f32 l = length(d);
    if (f->kind == Gem && l < m->r + 1.3f) {
      m->energy = limit(m->energy + 0.09f, 0, 1);
      race.gone[k] = 110;
      tell(GotGem, i, f->p, 1);
    } else if (f->kind == Box && l < m->r + 1.5f) {
      race.gone[k] = 100;
      if (!m->item && !m->turning) m->turning = 50;
      tell(GotBox, i, f->p, 1);
    } else if (f->kind == Pad && m->ground < 3 && size(dot(d, rings[f->ring].a.z)) < 4 && size(m->u - f->u) < f->size + 0.6f) {
      V3 z = rings[f->ring].a.z;
      f32 v = dot(m->v, z);
      if (v < 78) m->v = more(m->v, z, (80 - v) * 0.22f);
      if (!m->push) tell(Padded, i, m->p, 1);
      m->push = 20;
    } else if (f->kind == Post) {
      f32 high = dot(d, f->up);
      V3 flat = sub(d, times(f->up, high));
      f32 far = length(flat);
      if (high < 3.4f && far < m->r + f->size) {
        V3 away = times(flat, 1 / (far + 1e-4f));
        m->p = more(m->p, away, m->r + f->size - far);
        f32 into = dot(m->v, away);
        if (into < 0) {
          m->v = more(m->v, away, -into * 1.5f + (m->titan ? 0 : 9));
          tell(Hit, i, f->p, -into);
        }
      }
    } else if (f->kind == Swing && l < m->r + f->size) {
      V3 away = times(d, 1 / (l + 1e-4f));
      m->p = more(m->p, away, m->r + f->size - l);
      f32 into = dot(m->v, away);
      if (into < 16) m->v = more(m->v, away, (16 - into) * (m->titan ? 0.4f : 1));
      tell(Hit, i, more(f->p, away, f->size), 20);
    } else if (f->kind == Spinner && size(dot(d, f->up)) < m->r + 0.3f) {
      f32 a = spinAngle(f, race.clock);
      const Ring *r = rings + f->ring;
      V3 along = add(times(r->a.x, cosine(a)), times(r->a.z, sine(a)));
      f32 t = limit(dot(d, along), -f->size, f->size);
      V3 off = sub(d, times(along, t));
      f32 far = length(off);
      if (far < m->r + 0.45f) {
        V3 away = times(off, 1 / (far + 1e-4f)), bar = times(sub(times(r->a.z, cosine(a)), times(r->a.x, sine(a))), t * f->phase);
        f32 into = dot(sub(m->v, bar), away);
        m->p = more(m->p, away, m->r + 0.45f - far);
        if (into < 0) {
          m->v = more(m->v, away, -into * (m->titan ? 1 : 1.6f));
          tell(Hit, i, more(f->p, along, t), -into);
        }
      }
    } else if (f->kind == Pane && size(m->u - f->u) < f->size + m->r * 0.5f && size(dot(d, rings[f->ring].a.z)) < 1.2f && dot(d, f->up) < 1.5f + m->r) {
      race.gone[k] = 120;
      if (!m->titan && !m->comet) m->v = times(m->v, 0.55f);
      tell(Shatter, i, f->p, f->size);
    }
  }
}
static void touchEachOther(void) {
  for (int i = 0; i < race.count; i++)
    for (int k = i + 1; k < race.count; k++) {
      Marble *a = race.m + i, *b = race.m + k;
      if (a->state > Falling || b->state > Falling || size(a->far - b->far) > 2) continue;
      V3 d = sub(b->p, a->p);
      f32 l = length(d), near = a->r + b->r;
      if (l >= near || l < 1e-3f) continue;
      f32 ma = Weight[a->look & 7] * a->r * a->r * a->r * (a->comet ? 4 : 1) * (a->push && race.arena ? 2 : 1),
          mb = Weight[b->look & 7] * b->r * b->r * b->r * (b->comet ? 4 : 1) * (b->push && race.arena ? 2 : 1), all = 1 / (ma + mb);
      V3 n = times(d, 1 / l);
      f32 into = dot(sub(a->v, b->v), n);
      a->p = more(a->p, n, -(near - l) * mb * all);
      b->p = more(b->p, n, (near - l) * ma * all);
      if (into > 0) {
        f32 j = into * 1.75f + (race.arena ? 6 : 2.5f);
        a->v = more(a->v, n, -j * mb * all);
        b->v = more(b->v, n, j * ma * all);
        if (into > 1.5f) tell(Clink, i, more(a->p, n, a->r), into);
        if (a->comet > b->comet || a->r > b->r + 0.4f) fling(b, n, 15);
        if (b->comet > a->comet || b->r > a->r + 0.4f) fling(a, times(n, -1), 15);
      }
    }
}
static void moveThings(void) {
  for (int k = 0; k < MaxThings; k++) {
    Thing *t = race.things + k;
    if (!t->life) continue;
    t->life--;
    if (t->kind == Shot) {
      t->ring = ringNear(t->ring, t->p);
      if (t->ring >= ringCount - 3) {
        t->life = 0;
        continue;
      }
      const Ring *r = rings + t->ring;
      int goal = ahead(t->owner, 1);
      f32 want = goal >= 0 && size(race.m[goal].far - t->ring) < 40 ? race.m[goal].u : 0;
      t->u = limit(t->u + limit(want - t->u, -0.22f, 0.22f), -r->w, r->w);
      Spot s = spotAt(t->ring, t->p);
      f32 along = dot(sub(t->p, s.c), s.a.z) + t->v.x * DT;
      V3 up, p = surfaceAt(s.c, &s.a, s.k, t->u, &up);
      t->p = more(more(p, up, 1.6f), s.a.z, along);
      t->up = up;
    }
    for (int i = 0; i < race.count; i++) {
      Marble *m = race.m + i;
      if (i == t->owner && (t->kind != Patch || t->life > 860)) continue;
      if (m->state || m->comet || m->titan) continue;
      f32 l = length(sub(m->p, t->p));
      if (t->kind == Shot && l < m->r + 2) {
        m->state = Trapped;
        m->clock = 110;
        t->life = 0;
        tell(Caught, i, m->p, 1);
        break;
      }
      if (t->kind == Patch && l < m->r + 3.4f && m->ground < 3 && !m->slip) {
        m->slip = 45;
        m->v = more(times(m->v, 0.7f), cross(t->up, rings[t->ring].a.z), (chance(&race.seed) - 0.5f) * 26);
        tell(Hit, i, m->p, 12);
      }
    }
  }
}

// ---- the computer's players ----
static f32 laneAt(const Ring *r, f32 lane) { // where on the track, when somebody prefers this lane: -1 to 1
  const s8 *s = strips[r->layout];
  f32 w = r->w / 16;
  if (s[3] > s[2] && lane * 16 > (s[1] + s[2]) * 0.5f) s += 2;
  return s[1] > s[0] ? mix(s[0], s[1], 0.5f + lane * 0.3f) * w : lane * r->w * 0.3f;
}
static void thinkArena(int i) { // stays away from the edge and pushes those who are near it
  Marble *m = race.m + i;
  const Marble *goal = 0;
  f32 best = 1e9f, skill = 0.35f + race.level * 0.16f + (i * 5 % 8) * 0.03f, edge = rings[3].w;
  V3 out = sub(m->p, arenaMiddle), way;
  for (int k = 0; k < Racers; k++) {
    const Marble *o = race.m + k;
    if (k == i || o->state) continue;
    V3 d = sub(o->p, m->p);
    f32 far = length(d) * (1.3f - m->mood * (k == (i + 3 & 7))) - length(sub(o->p, arenaMiddle)) * 0.6f;
    if (far < best) best = far, goal = o;
  }
  u32 keys = 0;
  f32 mine = length(out), fast = dot(m->v, out) / (mine + 1);
  way = times(out, -1);
  if (goal && mine + fast * 0.35f < edge * (0.5f + skill * 0.15f)) {
    V3 d = sub(goal->p, m->p);
    way = more(d, goal->v, 0.25f);
    f32 near = length(d), along = dot(unit(d), unit(sub(goal->p, arenaMiddle)));
    if (near < 9 && along > 0.1f && m->energy > 0.5f && chance(&race.seed) < 0.02f + skill * 0.06f) keys |= KeyZ;
    if (m->item && near < 11 && chance(&race.seed) < 0.02f + skill * 0.05f) keys |= KeyB;
  } else if (mine > edge * 0.8f && m->energy > 0.3f && fast > 6 && chance(&race.seed) < skill * 0.2f)
    keys |= KeyZ; // back, quickly
  way = times(unit(way), 50 + skill * 30);
  m->sx = limit(dot(way, rings[3].a.x), -76, 76);
  m->sy = limit(dot(way, rings[3].a.z), -76, 76);
  m->pressed = keys & ~m->keys;
  m->keys = keys;
}
static void think(int i) {
  Marble *m = race.m + i;
  if (race.arena) {
    thinkArena(i);
    return;
  }
  f32 speed = dot(m->v, rings[m->ring].a.z), skill = 0.35f + race.level * 0.16f + (i * 5 % 8) * 0.035f;
  int look = m->ring + 2 + (int)(speed * 0.05f), last = ringCount - 2;
  if (look > last) look = last;
  if (!((race.clock + i * 7) & 63)) m->lane = limit(m->lane + chance(&race.seed) * 1.2f - 0.6f, -0.9f, 0.9f);
  const Ring *r = rings + look;
  f32 want = laneAt(r, m->lane), push = 0.56f + race.level * 0.15f + (i * 5 % 8) * 0.03f;
  u32 keys = 0;
  for (int k = featureOf[m->ring]; k < featureOf[look + 2 < MaxRings ? look + 2 : MaxRings - 1]; k++) {
    const Feature *f = features + k;
    f32 off = m->u - f->u;
    if (race.gone[k]) continue;
    if ((f->kind == Gem || f->kind == Pad || (f->kind == Box && !m->item)) && size(f->u - want) < r->w * (0.35f + skill * 0.5f) && (i + k) % 3)
      want = mix(want, f->u, 0.8f);
    if (f->kind == Post && size(off) < 2.6f) want = f->u + (off > 0 ? 3.4f : -3.4f);
    f32 away = (f->ring - m->far) * Step;
    if (f->kind == Pane && size(off) < f->size + 1 && away > 0 && away < speed * 0.2f + 3 && chance(&race.seed) < skill * 0.3f) keys |= KeyA;
    if (f->kind == Spinner && away > -2 && away < speed * 0.22f + 2 && chance(&race.seed) < skill * 0.2f) keys |= KeyA;
    if (f->kind == Swing && away > 0 && away < 30) want = swingAt(f, race.clock) > 0 ? -r->w * 0.6f : r->w * 0.6f;
  }
  for (int k = 0; k < MaxThings; k++) {
    const Thing *t = race.things + k;
    if (t->life && t->kind == Patch && size(t->ring - m->far - 4) < 5 && size(m->u - t->u) < 4) want = t->u + (m->u > t->u ? 5 : -5);
  }
  f32 across = dot(m->v, cross(m->up, rings[m->ring].a.z));
  // those far behind the best human try harder, those far in front take it easy
  f32 best = -1;
  for (int k = 0; k < race.count; k++)
    if (race.m[k].human && race.m[k].far > best && !race.m[k].done) best = race.m[k].far;
  if (best >= 0) push += limit((best - m->far) * 0.012f, -0.2f - 0.1f * (3 - race.level), 0.1f + race.level * 0.08f);
  if (rings[look].layout != Whole && rings[look].layout != Gap && speed > 52 && race.level < 3) push = 0.3f;
  m->sx = limit((want - m->u) * 17 - across * 4.5f, -76, 76);
  m->sy = limit(push * 76, -76, 76);
  if (push > 1 && m->ground < 3) m->v = more(m->v, rings[m->ring].a.z, (push - 1) * 20 * DT);
  if (m->energy > 0.4f + m->mood * 0.5f) m->wait = 60;
  if (m->wait) {
    m->wait--;
    if (rings[look].layout == Whole && size(rings[look].a.x.y) < 0.35f) keys |= KeyZ;
  }
  if (m->item && !(dice(&race.seed) >> 8 & 127)) {
    int other = ahead(i, 1), good = 1;
    if (m->item == Bubble) good = other >= 0;
    if (m->item == Swap) good = other >= 0 && race.m[other].far - m->far > 4;
    if (good) keys |= KeyB;
  }
  m->pressed = keys & ~m->keys;
  m->keys = keys;
}

static void raceStart(u32 seed, int level, const u8 *looks, int humans, int trial, int arena) { // humans: one bit for each that is played by somebody
  __builtin_memset(&race, 0, sizeof race);
  race.seed = seed | 1;
  race.level = level;
  race.humans = humans;
  race.left = 190;
  race.trial = trial;
  race.arena = arena;
  race.count = trial ? 1 : Racers;
  for (int i = 0; i < Racers; i++) {
    Marble *m = race.m + i;
    m->r = 1;
    m->look = looks[i];
    m->human = humans >> i & 1;
    m->ax = V(1, 0, 0);
    m->ay = V(0, 1, 0);
    m->energy = 0.3f;
    m->ground = 99;
    m->jump = 99;
    m->mood = chance(&race.seed);
    m->lane = chance(&race.seed) * 1.6f - 0.8f;
    race.order[i] = i;
    m->rank = i;
    int place = m->human ? 7 - i : i < 4 ? i : 7 - i; // humans start behind
    setDown(m, 4 - (place >> 2) * 1, ((place & 3) - 1.5f) * 3.1f, 1);
    m->safe = m->ring;
    if (!arena) continue;
    m->r = 1.7f;
    m->energy = 0.6f;
    m->p = more(more(arenaMiddle, rings[3].a.x, sine(i * PI / 4) * 14), rings[3].a.z, -cosine(i * PI / 4) * 14);
    m->p.y += m->r;
    m->ring = ringNear(3, m->p);
  }
  if (arena)
    for (int i = 0; i < 6; i++) race.gone[i] = 100 + i * 50 % 150;
}
static void rankThem(void) {
  for (int i = 1; i < race.count; i++) { // who has finished keeps the place
    int k = i, who = race.order[i];
    f32 far = race.m[who].far + (race.m[who].done ? 5000 - race.m[who].done * 10 : 0);
    while (k > 0) {
      const Marble *o = race.m + race.order[k - 1];
      if (o->far + (o->done ? 5000 - o->done * 10 : 0) >= far) break;
      race.order[k] = race.order[k - 1];
      k--;
    }
    race.order[k] = who;
  }
  for (int i = 0; i < race.count; i++) race.m[race.order[i]].rank = i;
}
static void raceStep(const u32 *pads) { // pads: of the first four marbles, as the controllers give them
  for (int i = 0; i < race.count; i++) {
    Marble *m = race.m + i;
#ifdef AUTO
    if (0) {
#else
    if (m->human) m->idle = pads[i] ? 0 : m->idle < 9999 ? m->idle + 1 : 9999;
    if (m->human && !m->done && m->idle < 480) { // for those who have gone away the computer goes on
#endif
      u16 keys = pads[i] >> 16;
      if (keys & (KeyR | KeyL | 15)) keys |= KeyZ;
      m->pressed = keys & ~m->keys;
      m->keys = keys;
      m->sx = (s8)(pads[i] >> 8);
      m->sy = (s8)pads[i];
      if (keys & 0x200) m->sx = -76;
      if (keys & 0x100) m->sx = 76;
      if (keys & 0x800) m->sy = 76;
      if (keys & 0x400) m->sy = -76;
    } else
      think(i);
    if (race.phase < Racing) { // who pushes the boost just before the start gets away faster
      if (m->pressed & (KeyZ | KeyB)) m->wait = race.left < 14 ? 1 : 2;
      m->sx = m->sy = 0;
      m->pressed = 0;
    }
  }
  race.clock++;
  if (race.phase < Racing) {
    race.phase = Counting;
    if (race.left == 150 || race.left == 100 || race.left == 50) tell(Count, 0, V(0, 0, 0), race.left / 50);
    if (!--race.left) {
      race.phase = Racing;
      race.clock = 0;
      race.left = Racers;
      for (int i = 0; i < race.count; i++) {
        Marble *m = race.m + i;
        if (m->human && m->wait == 1 && !race.arena) m->energy += 0.15f, m->v = times(rings[m->ring].a.z, 26), tell(Padded, i, m->p, 1);
        m->wait = 0;
      }
      tell(Go, 0, V(0, 0, 0), 1);
    }
  }
  if (race.clock & 1)
    for (int k = 0; k < featureCount; k++)
      if (race.gone[k]) race.gone[k]--;
  for (int i = 0; i < race.count; i++) {
    Marble *m = race.m + i;
    if (race.phase >= Racing)
      moveMarble(i);
    else if (!race.arena)
      setDown(m, m->ring, m->u, 1);
    if (race.phase >= Racing) touchFeatures(i);
    if (!race.arena && !m->done && m->far >= finish && race.phase == Racing) {
      m->done = ++race.doneCount;
      m->time = race.clock;
      tell(Finished, i, m->p, m->done);
    }
    if (!race.arena && m->done && m->ring >= ringCount - 5) m->v = times(m->v, 0.9f);
    if (race.arena && !m->done) m->far = 6000; // all that are still in share the first place
    if (race.arena && race.phase == Racing && race.left < 2 && !m->done) { // the last one
      m->done = 1;
      m->time = race.clock;
      race.phase = Over;
      tell(Finished, i, m->p, 1);
    }
  }
  if (race.phase >= Racing) {
    touchEachOther();
    moveThings();
  }
  rankThem();
}
