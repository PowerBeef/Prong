// A picture of the race, as one player sees it.
#pragma once
static Race scene; // the race as it was when this picture was begun

typedef struct {
  V3 ahead, up, at;
  f32 dist, high, zoom, shake;
  int ready;
} Eye;
static Eye eyes[4];
static int viewNow, views; // which of the views on this picture, and how many there are
static f32 fine = 1; // gets smaller when there is no time for all pictures: then things become simpler closer by

// ---- marbles: the half that faces the camera ----
enum { CapCorners = 42, FarCap = 20 };
static V3 capAt[CapCorners], farCapAt[FarCap];
static u8 capList[2][96] ALIGNED, farCapList[90] ALIGNED;
static int capTriangles;
static u8 *fan(u8 *o, int a, int n, int b, int m) { // between a ring of n corners from a on and one of m corners, n or 2n, from b on
  for (int i = 0; i < m; i++) {
    int k = m == n ? i : i >> 1, next = (i + 1) % m, far = m == n ? next : (i + 1 >> 1) % n;
    o[0] = (a + k % n) * 3, o[1] = (b + next) * 3, o[2] = (b + i) * 3, o += 3;
    if (far != k % n) o[0] = (a + k % n) * 3, o[1] = (a + far) * 3, o[2] = (b + next) * 3, o += 3;
  }
  return o;
}
static void makeCaps(void) {
  capAt[0] = farCapAt[0] = V(0, 0, 1);
  for (int i = 0, n = 1; i < 3; i++) {
    int count = i == 0 ? 8 : 16;
    f32 a = (i == 0 ? 32 : i == 1 ? 62 : 90) * (PI / 180);
    for (int k = 0; k < count; k++, n++)
      capAt[n] = V(cosine(k * 2 * PI / count + 0.17f) * sine(a), sine(k * 2 * PI / count + 0.17f) * sine(a),
                   cosine(a)); // turned a little, since a seam that is exactly upright shows
  }
  for (int i = 0, n = 1; i < 2; i++)
    for (int k = 0; k < 8; k++, n++) {
      f32 a = (i ? 90 : 48) * (PI / 180), q = k * PI / 4 + 0.17f;
      farCapAt[n] = V(cosine(q) * sine(a), sine(q) * sine(a), cosine(a));
    }
  u8 *o = capList[0];
  for (int k = 0; k < 8; k++) o[0] = 0, o[1] = (1 + (k + 1) % 8) * 3, o[2] = (1 + k) * 3, o += 3;
  o = fan(o, 1, 8, 9, 16);
  o = capList[1];
  o = fan(o, 9, 16, 25, 16);
  o = farCapList;
  for (int k = 0; k < 8; k++) o[0] = 0, o[1] = (1 + (k + 1) % 8) * 3, o[2] = (1 + k) * 3, o += 3;
  o = fan(o, 1, 8, 9, 8);
  store(capList, sizeof capList);
  store(farCapList, sizeof farCapList);
}
static void facing(Axes *a, V3 p) { // turned towards the camera
  a->z = unit(sub(cam->eye, p));
  a->x = unit(cross(a->z, cam->to.y));
  a->x = times(a->x, 1);
  a->y = cross(a->x, a->z);
  if (dot(a->y, cam->to.y) < 0) a->y = times(a->y, -1);
}
static int seenMarble(const Marble *m, f32 *depth) {
  *depth = dot(sub(m->p, cam->eye), cam->to.z);
  return *depth >= cam->near + m->r && *depth <= cam->far * 0.6f && m->state != Out;
}
static void drawMarbles(void) {
  modes(Cycle2 | Perspective | Smooth, Fogged);
  combine2(STEP(TEXEL0, ZERO, SHADE, 7, 7, 7, 7, 6), STEP(ZERO, ZERO, ZERO, COMBINED, 7, 7, 7, 6));
  for (int i = 0; i < scene.count; i++) {
    const Marble *m = scene.m + i;
    f32 depth;
    if (!seenMarble(m, &depth)) continue;
    int close = depth < (views > 2 ? 9 : 17) * fine * m->r;
    Axes a;
    facing(&a, m->p);
    matrix(&a, m->p, m->r / 1024);
    tmem = 0;
    picture(0, glassPictures[m->look & 7], RGBA16, 5, 5, Clamp, 0);
    V3 sx = V(dot(a.x, m->ax), dot(a.y, m->ax), dot(a.z, m->ax)), sy = V(dot(a.x, m->ay), dot(a.y, m->ay), dot(a.z, m->ay)),
       l = V(dot(a.x, sun), dot(a.y, sun), dot(a.z, sun));
    int n = close ? 41 : 17;
    const V3 *at = close ? capAt : farCapAt;
    Corner *c = room(sizeof(Corner) * 42);
    for (int k = 0; k < n; k++) {
      V3 q = at[k];
      f32 b = dot(q, l), lit = b > 0 ? 0.62f + b * 0.38f : 0.62f + b * b * 0.5f;
      c[k] = (Corner){(s16)(q.x * 1024), (s16)(q.y * 1024), (s16)(q.z * 1024), 0, (s16)((15.5f + dot(q, sx) * 15) * 32), (s16)((15.5f + dot(q, sy) * 15) * 32)};
      c[k].r = c[k].g = c[k].b = limit(lit, 0, 1) * 255;
    }
    corners(c, n, 0);
    if (close)
      triangles(capList[0], 32), triangles(capList[1], 32);
    else
      triangles(farCapList, 24);
  }
}
static void square(V3 p, V3 a, V3 b, u32 rgba);
static void tilesOut(void);
static void eyeMatrix(void);
static void drawShine(void) { // what the glass reflects, on a square just before each marble
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  combine1(STEP(TEXEL0, ZERO, SHADE, 7, TEXEL0, 7, SHADE, 7));
  tmem = 0;
  picture(0, shinePicture, IA16, 5, 5, Clamp, 0);
  set(Fog, 0);
  eyeMatrix();
  for (int i = 0; i < scene.count; i++) {
    const Marble *m = scene.m + i;
    f32 depth;
    if (!seenMarble(m, &depth) || depth > 32 * m->r) continue;
    Axes a;
    facing(&a, m->p);
    f32 far = length(sub(m->p, cam->eye)), k = m->r * 1.035f * (far - m->r) / far;
    square(more(m->p, a.z, m->r * 1.02f), times(a.x, k), times(a.y, k), 0xffffffff);
  }
  tilesOut();
}

// ---- the track ----
static int visible(V3 c, f32 size_) { // whether a ball may be seen
  V3 d = sub(c, cam->eye);
  f32 z = dot(d, cam->to.z), x = size(dot(d, cam->to.x)), y = size(dot(d, cam->to.y)), wide = 1 / cam->zoom, aspect = (f32)cam->w / cam->h;
  return z > -size_ && z < cam->far + size_ && x < z * wide * aspect + size_ * 1.7f && y < z * wide + size_ * 1.5f;
}
static void eyeMatrix(void) { matrix(&world, cam->eye, 1 / 32.0f); } // for things that are placed anew in every picture
// The signal processor leaves out every triangle that reaches behind the camera. This cuts those of the nearest rows and
// draws what is left of them.
static Corner *cut;
static int cutCount;
static void cutOut(void) {
  static u8 list[63] ALIGNED;
  if (!list[1]) {
    for (int i = 0; i < 63; i++) list[i] = i * 3;
    store(list, sizeof list);
  }
  if (cutCount) {
    corners(cut, cutCount, 0);
    triangles(list, cutCount / 3);
  }
  cut = 0;
  cutCount = 0;
}
static const u8 *roadLists(int parts, int simple, int slot, int *count) {
  *count = parts == 2 ? 12 : simple ? 6 : 14;
  return parts == 2 ? roadSplit[slot] : simple ? roadFar[slot] : roadList[slot];
}
typedef struct {
  Corner c;
  f32 v[3];    // right, up and ahead of the camera
} Loose;
static f32 insideOf(const Loose *c, int plane, f32 wide) { // above 0 on the right side of a plane: in front, and not too far off the screen
  f32 z = c->v[2];
  return plane == 0 ? z - cam->near - 0.08f : z * wide + (plane & 1 ? 1 : -1) * c->v[plane > 2];
}
static void cutRows(int edges, int here) {
  f32 wide = 1850 / (cam->zoom * cam->h * 0.5f), near = cam->near + 0.08f;
  int ready = 0, size_ = edges ? EdgeRow : RoadRow;
  for (int n = rowOf[here > 1 ? here - 1 : 0], end = rowOf[here + 4 < ringCount ? here + 4 : ringCount - 1]; n < end; n++) {
    int parts = rows[n].parts;
    if (!parts || !rows[n].joined || rows[n + 1].parts != parts) continue;
    f32 least = 1e9f, most = -1e9f;
    for (int k = 0; k < 2; k++) { // most rows are wholly in front or behind
      const Ring *r = rings + rows[n + k].ring;
      f32 z = dot(sub(r->c, cam->eye), cam->to.z), e = r->w * (size(dot(r->a.x, cam->to.z)) + (r->k > 0.01f ? size(dot(r->a.y, cam->to.z)) : 0)) + 1.5f;
      if (z - e < least) least = z - e;
      if (z + e > most) most = z + e;
    }
    if (most < near || least > near + 1.5f) continue;
    const Corner *q[2] = {edges ? edge[n] : road[n], edges ? edge[n + 1] : road[n + 1]};
    int count = edges ? (parts == 2 ? 16 : 8) : RoadRow, any_ = 0, all_ = 511;
    static Loose p[40];
    u16 bad[40]; // behind the camera, far off the screen on one of four sides, or just off it
    for (int k = 0; k < 2; k++) {
      V3 from = sub(rings[rows[n + k].ring / ChunkRings * ChunkRings].c, cam->eye);
      for (int i = 0; i < count; i++) {
        V3 v = more(from, V(q[k][i].x, q[k][i].y, q[k][i].z), 1 / SCALE);
        f32 *o = p[k * size_ + i].v, z = dot(v, cam->to.z), x = dot(v, cam->to.x), y = dot(v, cam->to.y), far = z * wide;
        o[0] = x;
        o[1] = y;
        o[2] = z;
        f32 h = z / cam->zoom * 1.05f, w = h * cam->w / cam->h;
        int b = (z < near) | (x < -far) << 1 | (x > far) << 2 | (y < -far) << 3 | (y > far) << 4 | (x < -w) << 5 | (x > w) << 6 | (y < -h) << 7 | (y > h) << 8;
        bad[k * size_ + i] = b;
        any_ |= b;
        all_ &= b;
      }
    }
    if (!(any_ & 31) || all_) continue;
    for (int k = 0; k < 2; k++)
      for (int i = 0; i < count; i++) {
        Loose *o = p + k * size_ + i;
        o->c = q[k][i];
        setPlace(&o->c, add(add(times(cam->to.x, o->v[0]), times(cam->to.y, o->v[1])), times(cam->to.z, o->v[2])), V(0, 0, 0), 32);
      }
    if (!ready) eyeMatrix();
    ready = 1;
    int all, flat = rings[rows[n].ring].k < 0.01f;
    const u8 *list = edges ? edgeList[0] : roadLists(parts, flat, 0, &all);
    if (edges) all = parts == 2 ? 24 : 12;
    for (int i = 0; i < all; i++, list += 3) {
      int a = list[0] / 3, b = list[1] / 3, c = list[2] / 3, any = (bad[a] | bad[b] | bad[c]) & 31;
      if (!any || bad[a] & bad[b] & bad[c]) continue;
      static Loose way[2][8];
      way[0][0] = p[a], way[0][1] = p[b], way[0][2] = p[c];
      int m = 3, side = 0;
      for (int plane = 0; plane < 5 && m; plane++) {
        if (!(any >> plane & 1)) continue;
        const Loose *in = way[side];
        Loose *out_ = way[side ^= 1];
        int made = 0;
        for (int k = 0; k < m; k++) {
          const Loose *x = in + k, *y = in + (k + 1) % m;
          f32 dx = insideOf(x, plane, wide), dy = insideOf(y, plane, wide);
          if (dx >= 0) out_[made++] = *x;
          if ((dx < 0) == (dy < 0)) continue;
          f32 f = dx / (dx - dy);
          Loose *o = out_ + made++;
          *o = *x;
          o->c.x += (s16)((y->c.x - x->c.x) * f);
          o->c.y += (s16)((y->c.y - x->c.y) * f);
          o->c.z += (s16)((y->c.z - x->c.z) * f);
          o->c.s += (s16)((y->c.s - x->c.s) * f);
          o->c.t += (s16)((s16)(y->c.t - x->c.t) * f);
          for (int j = 0; j < 3; j++) (&o->c.r)[j] += (s32)(((&y->c.r)[j] - (&x->c.r)[j]) * f), o->v[j] += (y->v[j] - x->v[j]) * f;
        }
        m = made;
      }
      for (int k = 1; k + 1 < m; k++) {
        if (cutCount > 60) cutOut();
        if (!cut) cut = room(sizeof(Corner) * 64);
        cut[cutCount++] = way[side][0].c;
        cut[cutCount++] = way[side][k].c;
        cut[cutCount++] = way[side][k + 1].c;
      }
    }
  }
  cutOut();
}
// Each stretch of 8 rings has its lists of commands ready, for three distances and for the road and its edges. They only
// need to know where the camera is: two matrices, for the stretch itself and for the row that it shares with the next one.
enum { MaxChunks = MaxRings / ChunkRings + 2, ListWords = 22000 };
static s16 chunkMatrices[2][4][MaxChunks][32] ALIGNED; // for two pictures at the same time, with up to four views each
static u32 trackLists[ListWords] ALIGNED;
static const u32 *trackList[2][3][MaxChunks];
static u8 matrixReady[MaxChunks];
static f32 detail;   // 1: everything, less with several views
static void fromBase(int chunk) { put(0x02000000 | 63 << 12 | RSP_Matrix, 0x80000000 | chunk * 64); }
static void makeTrackLists(void) {
  u32 *keep = at;
  at = trackLists;
  group = 0;
  for (int edges = 0; edges < 2; edges++)
    for (int lod = 0; lod < 3; lod++)
      for (int c = 0; c < chunkCount; c++) {
        int size_ = edges ? EdgeRow : RoadRow, from = c * ChunkRings, to = from + ChunkRings, slot = 0, open = 0, own = c, step = 1 << lod;
        if (to > ringCount - 1) to = ringCount - 1;
        trackList[edges][lod][c] = at;
        fromBase(c);
        for (int n = rowOf[from], end = rowOf[to];;) {
          int parts = rows[n].parts, ring = rows[n].ring;
          if (ring / ChunkRings != own) own = ring / ChunkRings, fromBase(own);
          if (parts) {
            corners(edges ? edge[n] : road[n], edges ? (parts == 2 ? 16 : 8) : RoadRow, slot * size_);
            if (open && edges && lod == 2)
              triangles(edgeFar[!slot], parts == 2 ? 8 : 4);
            else if (open && edges)
              triangles(edgeList[!slot], parts == 2 ? 24 : 12);
            else if (open) {
              int all;
              const u8 *list = roadLists(parts, lod || rings[open - 1].k < 0.01f, !slot, &all);
              triangles(list, all);
            }
            slot = !slot;
          }
          open = parts && rows[n].joined ? ring + 1 : 0;
          if (n >= end) break;
          if (step > 1 && open) { // farther away some rows are left out, but never where something changes
            int k = n + 1, left = step - 1;
            while (left-- > 0 && k < end && rows[k].joined && rows[k].parts == parts && rows[k].ring & (step - 1)) k++;
            n = k;
          } else
            n++;
        }
        put(0x08000000, 0);
      }
  store(trackLists, (u8 *)at - (u8 *)trackLists);
  at = keep;
}
// How far the commands for this view may go in kilobytes, all views together have one buffer. What does not fit is left out, and
// that must not be the marbles, which come last.
static void keep(int free) { set(Full, PHYS(out[listNow]) + (OutBytes - (16 << 10)) / views * (viewNow + 1) - (free << 10)); }
static void drawRows(int edges, int here) {
  int first = here / ChunkRings;
  for (int i = 0; i < chunkCount; i++) { // from the camera on, and then what lies behind
    int c = (first + i) % chunkCount;
    if (!visible(chunks[c].c, chunks[c].size)) continue;
    f32 far = length(sub(chunks[c].c, cam->eye)) - chunks[c].size;
    if (far > cam->far || (edges && far > 330 * detail)) continue;
    for (int k = c; k < c + 2 && k * ChunkRings < ringCount; k++)
      if (!matrixReady[k]) {
        s16 *m = chunkMatrices[listNow][viewNow][k];
        matrixInto(m, &world, rings[k * ChunkRings].c, 1 / SCALE);
        store(m, 64);
        matrixReady[k] = 1;
      }
    call(trackList[edges][far > 150 * detail * fine ? 2 : far > 10 + 32 * detail * fine ? 1 : 0][c]);
  }
}
static void drawTrack(int here) {
  for (int i = 0; i < MaxChunks; i++) matrixReady[i] = 0;
  set(Base, PHYS(chunkMatrices[listNow][viewNow]));
  modes(Cycle2 | Perspective | Smooth | Mipmaps, Fogged);
  combine2(STEP(TEXEL1, TEXEL0, LOD, TEXEL0, 7, 7, 7, 6), STEP(COMBINED, ZERO, SHADE, 7, 7, 7, 7, 6));
  tmem = 0;
  mipPicture(roadPicture);
  set(Triangle, (8 | Shaded | Textured | Deep) << 24 | 3 << 19);
  drawRows(0, here);
  keep(90);
  cutRows(0, here);
  modes(Cycle2, Fogged);
  combine2(STEP(ZERO, ZERO, ZERO, SHADE, 7, 7, 7, 6), STEP(ZERO, ZERO, ZERO, COMBINED, 7, 7, 7, 6));
  style(Shaded | Deep, 2);
  drawRows(1, here);
  cutRows(1, here);
  keep(0);
}
static void drawSky(void) {
  u32 k = theme->sky[4][0] >> 3 << 11 | theme->sky[4][1] >> 3 << 6 | theme->sky[4][2] >> 3 << 1 | 1;
  modes(CycleFill | NoDither, 0);
  colour(FillColour, k << 16 | k);
  box(cam->x, cam->y, cam->x + cam->w - 1, cam->y + cam->h - 1);
  modes(Cycle1, SolidNoDepth & ~0x48);
  combine1(STEP(ZERO, ZERO, ZERO, SHADE, 7, 7, 7, 6));
  style(Shaded, 2);
  set(Fog, 0);
  matrix(&world, cam->eye, 0.1f);
  for (int i = 0; i < SkyRings; i++) {
    corners(dome[i], 16, i & 1 ? 16 : 0);
    if (i) triangles(domeList[!(i & 1)], SkySides * 2);
  }
}

// ---- following a marble ----
static void follow(Eye *e, int who) {
  const Marble *m = scene.m + who;
  Spot s = spotAt(m->ring, m->p);
  int magnet = rings[m->ring].what & Magnet;
  V3 up = magnet ? m->up : unit(between(V(0, 1, 0), m->up, limit(0.3f + s.k * 8, 0, s.k * s.w > 2 ? 1 : 0.85f))); // in a bend it leans with the marble
  f32 speed = length(m->v), k = e->ready ? 0.11f : 1;
  e->ahead = unit(between(e->ahead, s.a.z, k));
  e->up = unit(between(e->up, up, k));
  f32 zoom = 1.5f - limit((speed - 40) * 0.006f, 0, 0.3f), dist = 8.5f + (m->r - 1) * 5;
  e->zoom += (zoom - e->zoom) * (e->ready ? 0.07f : 1);
  e->dist += (dist - e->dist) * (e->ready ? 0.07f : 1);
  V3 at = m->p;
  f32 low = s.c.y - 1;
  int lost = !magnet && (m->state == Falling || (m->state == Rolling && m->h < -1.5f));
  if (lost && at.y < low) at.y = low; // it looks after those who fall, and is there when they come back
  e->at = e->ready ? between(e->at, at, lost ? 0.15f : m->state ? 0.25f : 0.8f) : at;
  if (m->hurt && !(m->hurt & 1)) e->at.y += 0.02f * m->hurt; // it trembles
  e->ready = 1;
}

// ---- soft spots and sparks: squares that face the camera ----
static Corner *tiles;  // the corners of up to 16 squares on their way
static int tileCount;
static u8 tileList[96] ALIGNED;
static void makeTileList(void) {
  for (int i = 0; i < 16; i++) {
    static const u8 q[6] = {0, 2, 1, 1, 2, 3};
    for (int k = 0; k < 6; k++) tileList[i * 6 + k] = (i * 4 + q[k]) * 3;
  }
  store(tileList, sizeof tileList);
}
static void tilesOut(void) {
  if (tileCount) {
    corners(tiles, tileCount * 4, 0);
    triangles(tileList, tileCount * 2);
  }
  tiles = 0;
  tileCount = 0;
}
// A square around p with the half axes a and b, seen from the camera; the matrix has to be eyeMatrix().
static void square(V3 p, V3 a, V3 b, u32 rgba) {
  if (spare - at < 1500) return; // never, but the lists must not run into each other
  V3 d = sub(p, cam->eye);
  f32 z = dot(d, cam->to.z);
  if (z < cam->near || z > 900) return;
  if (tileCount == 16) tilesOut();
  if (!tiles) tiles = room(sizeof(Corner) * 64);
  Corner *c = tiles + tileCount++ * 4;
  for (int i = 0; i < 4; i++) {
    setPlace(c + i, add(add(d, i & 1 ? a : times(a, -1)), i & 2 ? times(b, -1) : b), V(0, 0, 0), 32);
    c[i].s = i & 1 ? 1008 : 16;
    c[i].t = i & 2 ? 1008 : 16;
    *(u32 *)&c[i].r = rgba;
  }
}
static inline u32 withAlpha(const u8 *rgb, f32 a) { return rgb[0] << 24 | rgb[1] << 16 | rgb[2] << 8 | (u32)limit(a, 0, 255); }

static void drawShadows(void) {
  modes(Cycle1 | Perspective | Smooth, GlassDecal);
  combine1(STEP(ZERO, ZERO, ZERO, SHADE, TEXEL0, 7, SHADE, 7));
  tmem = 0;
  picture(0, blobPicture, I8, 5, 5, Clamp, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  static struct {
    V3 p, up, side, ahead;
  } under[Racers]; // the same in every view
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < scene.count; i++) { // under each marble a shadow, and the light that falls through the glass
      const Marble *m = scene.m + i;
      const Ring *r = rings + m->ring;
      if (m->h < -1 || m->h > 14 || m->state == Out || !inside(r, r->w, m->u, 1)) continue;
      if (!viewNow && !pass) {
        Spot s = spotAt(m->ring, m->p);
        under[i].p = surfaceAt(s.c, &s.a, s.k, m->u, &under[i].up);
        under[i].p = more(more(under[i].p, s.a.z, dot(sub(m->p, s.c), s.a.z)), under[i].up, 0.05f);
        under[i].side = cross(under[i].up, s.a.z);
        under[i].ahead = s.a.z;
      }
      V3 p = under[i].p, d = sub(p, cam->eye);
      if (dot(d, d) > 130 * 130 * detail) continue;
      f32 high = m->h - m->r, k = m->r * (1.5f + high * 0.06f), a = 1 - high / 13;
      if (pass) p = more(p, sub(sun, times(under[i].up, dot(sun, under[i].up))), -m->r * 0.75f), k *= 0.62f;
      square(p, times(under[i].side, k), times(under[i].ahead, k), pass ? withAlpha(glassColours[m->look & 7][1], 190 * a) : (u32)(150 * a) | 0x10143000);
    }
  tilesOut();
}

// ---- what lies on the track ----
static void drawPads(int from, int to) {
  modes(Cycle1 | Perspective | Smooth, GlassDecal);
  combine1(STEP(ZERO, ZERO, ZERO, SHADE, TEXEL0, 7, SHADE, 7));
  tmem = 0;
  picture(0, arrowPicture, I8, 5, 5, Repeat, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int k = featureOf[from]; k < featureOf[to]; k++) {
    const Feature *f = features + k;
    if (f->kind != Pad) continue;
    const Ring *r = rings + f->ring;
    V3 side = cross(f->up, r->a.z);
    square(more(f->p, f->up, 0.04f), times(side, 2.3f), times(r->a.z, 3.6f), 0xfff060ff);
    if (tiles)
      for (int i = 0; i < 4; i++) tiles[(tileCount - 1) * 4 + i].t = (i & 2 ? 1536 : 0) + (scene.clock * 52 & 1023);
  }
  tilesOut();
}
static void drawFeatures(int from, int to) {
  modes(Cycle2, Fogged);
  combine2(STEP(ZERO, ZERO, ZERO, SHADE, 7, 7, 7, 6), STEP(ZERO, ZERO, ZERO, COMBINED, 7, 7, 7, 6));
  style(Shaded | Deep, 2);
  set(Fog, 0xffffffff);
  for (int k = featureOf[from]; k < featureOf[to]; k++) {
    const Feature *f = features + k;
    const Ring *r = rings + f->ring;
    if (scene.gone[k] || !visible(f->p, f->kind == Swing ? 20 : f->kind == Spinner ? 11 : 4)) continue;
    f32 far = length(sub(f->p, cam->eye)), t = scene.clock * DT;
    if (f->kind == Gem && far < 260) {
      f32 q = t * 3 + f->phase;
      Axes a = {add(times(r->a.x, cosine(q)), times(r->a.z, sine(q))), f->up, sub(times(r->a.z, cosine(q)), times(r->a.x, sine(q)))};
      drawModel(models + ModelGem + (far > 45), &a, more(f->p, f->up, sine(t * 4 + f->phase) * 0.15f), 0.85f);
    } else if (f->kind == Post && far < 240)
      drawModel(models + ModelPost + (far > 50), &r->a, f->p, 1);
    else if (f->kind == Spinner) {
      f32 q = spinAngle(f, scene.clock);
      V3 along = add(times(r->a.x, cosine(q)), times(r->a.z, sine(q)));
      Axes a = {times(along, f->size), f->up, cross(along, f->up)};
      drawModel(models + ModelSpinner, &a, f->p, 1);
      drawModel(models + ModelPost, &r->a, more(f->p, f->up, -0.8f), 0.9f);
    } else if (f->kind == Swing && far < 300) { // a heavy ball on a rod
      V3 p = swingPlace(f, scene.clock), top = more(f->p, r->a.y, 25), d = sub(top, p);
      f32 l = length(d);
      V3 y = times(d, 1 / l), x = cross(y, r->a.z);
      Axes a = {x, y, r->a.z}, rod = {times(y, l * 0.5f), times(x, 0.35f), times(r->a.z, 0.35f)};
      drawModel(models + ModelBall, &a, p, f->size);
      drawModel(models + ModelSpinner, &rod, more(p, d, 0.5f), 1);
    }
  }
  static const int gates[2] = {7, 0};
  for (int i = 0; i < 2 && !scene.arena; i++) { // over the start and the finish
    int k = i ? finish : gates[0];
    if (k < from || k > to) continue;
    Axes a = {times(rings[k].a.x, rings[k].w + 1.6f), times(rings[k].a.y, rings[k].w + 1.6f), times(rings[k].a.z, rings[k].w)};
    drawModel(models + ModelArch, &a, rings[k].c, 1);
  }
}
static void drawBoxes(int from, int to) { // question marks in glass, and panes
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int pass = 0; pass < 2; pass++) {
    tmem = 0;
    if (pass)
      picture(0, shinePicture, IA16, 5, 5, Clamp, 0), combine1(STEP(TEXEL0, ZERO, SHADE, 7, TEXEL0, 7, SHADE, SHADE));
    else
      picture(0, letters[letterOf['?'] - 1], IA8, 5, 5, Clamp, 0), combine1(STEP(SHADE, ZERO, TEXEL0, 7, TEXEL0, 7, SHADE, 7));
    for (int k = featureOf[to] - 1; k >= featureOf[from]; k--) {
      const Feature *f = features + k;
      const Ring *r = rings + f->ring;
      if (scene.gone[k] || length(sub(f->p, cam->eye)) > 240) continue;
      if (f->kind == Box) {
        f32 b = 1 + 0.06f * sine(scene.clock * 0.1f + f->phase);
        static const u8 tint[4][3] = {{120, 220, 255}, {255, 190, 90}, {255, 130, 200}, {150, 255, 150}};
        square(f->p, times(cam->to.x, (pass ? 1.75f : 1.15f) * b), times(cam->to.y, (pass ? 1.75f : 1.15f) * b),
               withAlpha(tint[(k + f->ring) & 3], pass ? 130 : 255));
      } else if (f->kind == Pane && pass)
        square(f->p, times(r->a.x, f->size), times(f->up, 1.5f), 0xc8f0ffa0);
    }
    tilesOut();
  }
}

static Marble ghost; // one's own best race
static int ghostSeen;
static void drawBubbles(void) {
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  combine1(STEP(TEXEL0, ZERO, SHADE, 7, TEXEL0, 7, SHADE, 7));
  tmem = 0;
  picture(0, shinePicture, IA16, 5, 5, Clamp, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int i = 0; i < scene.count; i++) { // around those who are caught, or carried back
    const Marble *m = scene.m + i;
    f32 k = m->r * (1.9f + 0.08f * sine(scene.clock * 0.2f + i));
    if (m->state == Returning || m->state == Trapped) square(m->p, times(cam->to.x, k), times(cam->to.y, k), m->state == Trapped ? 0x90d8ffff : 0xffffffff);
  }
  for (int i = 0; i < MaxThings; i++) {
    const Thing *t = scene.things + i;
    f32 k = 1.8f + 0.12f * sine(scene.clock * 0.3f);
    if (t->life && t->kind == Shot) square(t->p, times(cam->to.x, k), times(cam->to.y, k), 0x90d8ffff);
  }
  if (ghostSeen && length(sub(ghost.p, cam->eye)) > 5) square(ghost.p, times(cam->to.x, 1.05f), times(cam->to.y, 1.05f), 0xc0e0ffff);
  tilesOut();
}

// ---- sparks. They belong to this screen alone, the race knows nothing of them ----
typedef struct {
  V3 p, v;
  f32 life, fade, size, fall;
  u32 rgb;
} Spark;
enum { Sparks = 192 };
static Spark sparks[Sparks];
static int sparkNext;
static u32 sparkSeed = 99;
static u16 eventsSeen;
static void burst(V3 p, V3 v, int n, f32 speed, f32 size_, f32 life, f32 fall, u32 rgb) {
  while (n--) {
    Spark *s = sparks + sparkNext++ % Sparks;
    V3 d = V(chance(&sparkSeed) - 0.5f, chance(&sparkSeed) - 0.5f, chance(&sparkSeed) - 0.5f);
    *s = (Spark){p, more(v, d, speed * 2), 1, 1 / (life * (0.6f + chance(&sparkSeed) * 0.8f)), size_ * (0.6f + chance(&sparkSeed) * 0.8f), fall, rgb};
  }
}
static u32 tintOf(const u8 *c) { return c[0] << 24 | c[1] << 16 | c[2] << 8; }
static void watchEvents(void) {
  if ((u16)(scene.eventCount - eventsSeen) > MaxEvents) eventsSeen = scene.eventCount; // another race, or too many at once
  for (; eventsSeen != scene.eventCount; eventsSeen++) {
    const Event *e = scene.events + eventsSeen % MaxEvents;
    const Marble *m = scene.m + (e->who & 7);
    u32 tint = tintOf(glassColours[m->look & 7][1]);
    V3 v = times(m->v, 0.5f);
    switch (e->kind) {
      case Clink: burst(e->p, v, 3 + e->power * 0.3f, 7, 0.35f, 18, 20, 0xffffff00); break;
      case Scrape: burst(e->p, v, 4, 6, 0.3f, 16, 30, 0xffe08000); break;
      case GotGem: burst(e->p, v, 6, 6, 0.4f, 20, 10, 0xffe04000); break;
      case GotBox: burst(e->p, v, 14, 11, 0.5f, 28, 20, 0xa0e8ff00); break;
      case Hit: burst(e->p, v, 8, 10, 0.5f, 20, 20, 0xffd0d000); break;
      case Shatter: burst(e->p, m->v, 26, 13, 0.55f, 40, 44, 0xd8f4ff00); break;
      case Landed: burst(more(m->p, m->up, -m->r), v, limit(e->power * 0.5f, 3, 12), 7, 0.5f, 20, 4, 0xffffff00); break;
      case Back: burst(e->p, V(0, 0, 0), 18, 9, 0.5f, 26, 6, 0xd0f4ff00); break;
      case UsedPulse: burst(e->p, V(0, 0, 0), 30, 24, 0.7f, 22, 0, 0xffa0ff00); break;
      case UsedSwap: burst(e->p, V(0, 0, 0), 24, 12, 0.6f, 26, 0, 0xa0ffa000); break;
      case UsedTitan: burst(e->p, v, 20, 12, 0.8f, 26, 4, tint); break;
      case Caught: burst(e->p, v, 12, 8, 0.5f, 24, 4, 0xb0e0ff00); break;
      case Finished: burst(more(e->p, m->up, 3), v, 40, 16, 0.6f, 60, 22, tint); break;
    }
  }
  for (int i = 0; i < scene.count; i++) { // fire behind those who are fast
    const Marble *m = scene.m + i;
    if (m->boosting && !m->state)
      burst(more(m->p, unit(m->v), -m->r), times(m->v, 0.6f), 2, 3, m->boosting > 1 ? 1.1f : 0.75f, 16, -6, m->boosting > 1 ? 0xff903000 : 0x70d0ff00);
  }
}
static void drawSparks(int advance) {
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  combine1(STEP(ONE, SHADE, TEXEL0, SHADE, TEXEL0, 7, SHADE, 7)); // white in the middle
  tmem = 0;
  picture(0, blobPicture, I8, 5, 5, Clamp, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int i = 0; i < Sparks; i++) {
    Spark *s = sparks + i;
    if (s->life <= 0) continue;
    f32 k = s->size * (0.4f + s->life * 0.6f);
    square(s->p, times(cam->to.x, k), times(cam->to.y, k), s->rgb | (u32)(limit(s->life * 1.6f, 0, 1) * 255));
    if (!advance) continue;
    s->life -= s->fade;
    s->v.y -= s->fall * DT;
    s->p = more(s->p, s->v, DT);
  }
  // power-ups on their way
  for (int i = 0; i < MaxThings; i++) {
    const Thing *t = scene.things + i;
    if (!t->life) continue;
    if (t->kind == Patch)
      square(t->p, times(cross(t->up, rings[t->ring].a.z), 3.6f), times(rings[t->ring].a.z, 3.6f), 0x90e0ff00 | (u32)limit(t->life * 3, 0, 220));
    if (t->kind == Wave) {
      f32 k = 3 + (24 - t->life) * 0.8f;
      const Axes *a = &rings[t->ring].a;
      square(t->p, times(a->x, k), times(a->z, k), 0xff80ff00 | t->life * 9);
    }
  }
  tilesOut();
}

// ---- the numbers on top ----
static const u32 itemInk[Items] = {0, 0xffa030ff, 0xff70a0ff, 0xf090ffff, 0x70d0ffff, 0xb0f0ffff, 0x90ff90ff};
static void drawCount(int x, int y, int w, int h, f32 k) { // three, two, one
  char t[2] = {0};
  if (scene.phase == Counting) {
    f32 q = (scene.left % 50) / 50.0f;
    t[0] = '1' + scene.left / 50;
    if (scene.left > 0 && scene.left <= 150) centred(x + w / 2, y + h * 0.3f - 20 * q, t, 0xffe048ff, (1.6f + q * 1.2f) * k);
  } else if (scene.phase == Racing && scene.clock < 50)
    centred(x + w / 2, y + h * 0.28f, "GO!", 0x90ff90ff, (2 + scene.clock * 0.02f) * k);
}
static void drawPanel(int who, int x, int y, int w, int h) {
  const Marble *m = scene.m + who;
  static const char *const th[] = {"ST", "ND", "RD", "TH", "TH", "TH", "TH", "TH"};
  static const u32 medal[8] = {0xffe048ff, 0xe8f0ffff, 0xffb070ff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};
  f32 k = h > 150 ? 1 : 0.62f;
  char t[16];
  int place = m->done ? m->done - 1 : m->rank;
  // how far everybody is
  paper(0x10143088);
  f32 bx = x + w - 13 * k, by = y + h * 0.24f, bh = h * 0.5f;
  box(bx - 1, by, bx + 1, by + bh);
  for (int i = scene.count - 1; i >= 0; i--) {
    const Marble *o = scene.m + scene.order[i];
    f32 q = by + bh * (1 - limit(o->far / finish, 0, 1));
    colour(PrimaryColour, 0x101430ff);
    f32 s = scene.order[i] == who ? 4 : 3;
    box(bx - s, q - s, bx + s, q + s);
    colour(PrimaryColour, withAlpha(glassColours[o->look & 7][1], 255));
    box(bx - s + 1, q - s + 1, bx + s - 1, q + s - 1);
  }
  if (scene.phase < Racing) { // nothing to tell yet
    writing();
    drawCount(x, y, w, h, k);
    return;
  }
  // the energy
  f32 ex = x + 12 * k, ey = y + h - 15 * k, ew = 84 * k;
  colour(PrimaryColour, 0x101430b0);
  box(ex - 2, ey - 2, ex + ew + 1, ey + 6 * k);
  colour(PrimaryColour, m->energy > 0.3f ? 0x60d8ffff : 0xff9050ff);
  if (m->energy > 0.02f) box(ex, ey, ex + (ew - 1) * m->energy, ey + 6 * k - 2);
  writing();
  t[0] = '1' + place, t[1] = 0;
  if (!scene.trial) {
    f32 e = print(x + 10 * k, y + h - 64 * k, t, medal[place], 1.45f * k);
    print(e + 2, y + h - 58 * k, th[place], medal[place], 0.62f * k);
  }
  timeText(t, m->done ? m->time : scene.phase >= Racing ? scene.clock : 0);
  printClock(x + w - 10 * k, y + 8 * k, t, 0xffffffff, 0.55f * k);
  int item = m->item;
  if (m->turning) item = 1 + (scene.clock >> 2) % 6;
  if (item) {
    f32 pulse = m->turning ? 1 : 1.25f + 0.08f * sine(scene.clock * 0.15f);
    t[0] = 'a' + item - 1, t[1] = 0;
    centred(x + 30 * k, y + 8 * k, t, itemInk[item], pulse * k);
  }
  drawCount(x, y, w, h, k);
  if (m->done) centred(x + w / 2, y + h * 0.3f, "FINISH!", medal[place], 1.5f * k);
}
static void drawScenery(int here) {
  modes(Cycle2, Fogged);
  combine2(STEP(ZERO, ZERO, ZERO, SHADE, 7, 7, 7, 6), STEP(ZERO, ZERO, ZERO, COMBINED, 7, 7, 7, 6));
  style(Shaded | Deep, 0);
  int first = 0, left = 1500 * detail * detail * fine * fine; // triangles that there is time for. What is ahead comes first
  while (first < placeCount - 1 && places[first].ring < here - 12) first++;
  for (int n = 0; n < placeCount && left > 0; n++) {
    int i = n < placeCount - first ? first + n : placeCount - 1 - n;
    const Place *q = places + i;
    if (q->kind >= Cloud) continue;
    const Model *m = models + ModelScene + q->kind * 2;
    f32 size_ = m->size * q->size;
    V3 d = sub(q->p, cam->eye);
    f32 far = dot(d, d);
    if (far > 560 * 560 * detail || far > size_ * size_ * 1800 || !visible(q->p, size_ + 3)) continue;
    if (far > 130 * 130 * detail * fine || far > size_ * size_ * 60) m++;
    for (int k = 0; k < m->parts; k++) left -= parts_[m->first + k].faces;
    int move = stands[theme - themes][q->kind].move;
    f32 t = scene.clock * DT, turn = q->turn + (move == Spins ? t * 0.5f : 0), s = sine(turn), c = cosine(turn);
    Axes a = {V(c, 0, -s), V(0, 1, 0), V(s, 0, c)};
    V3 p = q->p;
    if (move == Floats) p.y += sine(t * 1.4f + q->turn * 5) * 3;
    if (move == Turns) { // around the axis that points ahead
      f32 w = t * (q->turn > 3 ? 0.7f : -0.5f), u = sine(w), v = cosine(w);
      V3 x = a.x;
      a.x = add(times(x, v), times(a.y, u));
      a.y = sub(times(a.y, v), times(x, u));
    }
    drawModel(m, &a, p, q->size);
  }
}
// ---- what is far away in the sky, and what floats through the air ----
static Corner *bands[12]; // as far away as they are, they look the same in all views of a picture
static u8 bandLength[12];
static int bandCount;
static void drawBand(const Corner *c, int n) {
  corners(c, n * 2, 0);
  for (int i = 0; i + 1 < n; i++) pair(i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 2, i * 2 + 1, i * 2 + 3);
}
static void ribbon(const V3 *at, int n, u32 low, u32 high, const u8 *strength) { // a band of light: places from left to right, each with one above it
  Corner *c = room(sizeof(Corner) * n * 2);
  bands[bandCount] = c;
  bandLength[bandCount++] = n;
  for (int i = 0; i < n * 2; i++) {
    setPlace(c + i, at[i], V(0, 0, 0), 32);
    *(u32 *)&c[i].r = i & 1 ? high : low & ~255u | (low & 255) * strength[i >> 1] >> 8;
  }
  drawBand(c, n);
}
static void drawHeavens(void) {
  f32 t = scene.clock * DT;
  eyeMatrix();
  if (theme->more & (Sun | Stars)) {
    modes(Cycle1 | Perspective | Smooth, GlassNoDepth);
    combine1(STEP(ZERO, ZERO, ZERO, SHADE, TEXEL0, 7, SHADE, 7));
    tmem = 0;
    picture(0, blobPicture, I8, 5, 5, Clamp, 0);
    style(Shaded | Textured, 2);
    if (theme->more & Stars)
      for (int i = 0; i < 60; i++) {
        u32 h = scramble(i, 3);
        f32 a = (h & 1023) * (2 * PI / 1024), up = (h >> 10 & 255) * (1 / 255.0f), k = 1.2f + (h >> 18 & 15) * 0.16f;
        V3 way = unit(V(sine(a), up * 1.5f - 0.12f, cosine(a)));
        square(more(cam->eye, way, 400), times(cam->to.x, k), times(cam->to.y, k), 0xffffff00 | (u32)(150 + 90 * sine(t * 3 + i)));
      }
    if (theme->more & Sun) {
      V3 p = more(cam->eye, sun, 400);
      square(p, times(cam->to.x, 150), times(cam->to.y, 150), withAlpha(theme->light, 130));
      square(p, times(cam->to.x, 44), times(cam->to.y, 44), 0xfffff0ff);
      square(p, times(cam->to.x, 34), times(cam->to.y, 34), 0xfffff8ff);
    }
    tilesOut();
  }
  if (theme->more & (Aurora | Rays)) {
    modes(Cycle1, GlassNoDepth);
    combine1(STEP(ZERO, ZERO, ZERO, SHADE, 7, 7, 7, SHADE));
    style(Shaded, 2);
    if (viewNow)
      for (int i = 0; i < bandCount; i++) drawBand(bands[i], bandLength[i]);
    else
      bandCount = 0;
    for (int n = viewNow ? 3 : 0; n < 3; n++) {
      V3 at_[32];
      u8 strong[16];
      if (theme->more & Aurora) {
        for (int i = 0; i < 16; i++) {
          f32 a = n * 2.1f + i * 0.13f, far = 380 + 60 * sine(i * 0.5f + t * 0.3f + n), high = 44 + 22 * sine(i * 0.45f + t * 0.5f + n * 2);
          at_[i * 2] = V(sine(a) * far, high, cosine(a) * far);
          at_[i * 2 + 1] = V(sine(a + 0.05f) * far, high + 130 + 40 * sine(i * 1.3f + t), cosine(a + 0.05f) * far);
          strong[i] = 255 * sine(i * PI / 15) * (0.7f + 0.3f * sine(i * 2.1f + t * 1.7f));
        }
        static const u32 inks[3][2] = {{0x60ffb0ff, 0x40a0ff00}, {0x40f0ffe0, 0xa060ff00}, {0x90ffa0e0, 0xff60c000}};
        ribbon(at_, 16, inks[n][0], inks[n][1], strong);
      } else
        for (int k = 0; k < 4; k++) { // shafts of light that fall from above
          f32 a = n * 1.57f + k * 0.52f + 0.1f * sine(t * 0.2f + k), w = 0.05f + 0.03f * sine(k * 5 + n + t * 0.7f);
          for (int i = 0; i < 2; i++) {
            f32 q = a + (i ? w : -w);
            at_[i * 2] = V(sine(q) * 420, 330, cosine(q) * 420);
            at_[i * 2 + 1] = V(sine(q + 0.25f) * 480, -160, cosine(q + 0.25f) * 480);
            strong[i] = 130 + 90 * sine(t + k * 2 + n);
          }
          ribbon(at_, 2, withAlpha(theme->light, 120), withAlpha(theme->light, 0), strong);
        }
    }
  }
}
static V3 rush; // how fast the camera's marble is
static void drawWeather(void) { // the same few specks again and again, wherever the camera is. With speed they become lines
  f32 t = scene.clock * DT, size_ = theme->speckSize * 0.045f, fast = length(rush);
  enum { Around = 56 };
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  combine1(STEP(ZERO, ZERO, ZERO, SHADE, TEXEL0, 7, SHADE, 7));
  tmem = 0;
  picture(0, blobPicture, I8, 5, 5, Clamp, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int i = 0; i < 40 / views; i++) {
    u32 h = scramble(i, 11);
    f32 v[3], k = 1;
    for (int n = 0; n < 3; n++) {
      f32 eye = n == 0 ? cam->eye.x
          : n == 1     ? cam->eye.y
                       : cam->eye.z,
          q = ((h >> n * 8 & 255) * (1 / 255.0f)) +
          (theme->drift[n] * t * (0.7f + (i & 3) * 0.2f) + 1.5f * sine(t * 1.3f + i * (n + 2)) - eye) * (1.0f / Around) + 4096;
      q -= (s32)q;
      v[n] = (q - 0.5f) * Around;
      k *= 1 - size(q - 0.5f) * 1.9f;
    }
    V3 p = V(v[0], v[1], v[2]), a = times(cam->to.x, size_), b = times(cam->to.y, size_);
    if (fast > 48) a = times(rush, (fast - 46) * 0.0011f), b = times(unit(cross(rush, p)), size_ * 0.8f);
    square(add(cam->eye, p), a, b, withAlpha(theme->speck, 900 * k));
  }
  tilesOut();
}
static void drawClouds(void) {
  modes(Cycle1 | Perspective | Smooth, Glass & ~0x20);
  combine1(STEP(SHADE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 7, SHADE, 7)); // the colour of the sky where they are dark
  colour(EnvironmentColour, withAlpha(theme->sky[1], 255));
  tmem = 0;
  picture(0, cloudPicture, IA8, 6, 5, Clamp, 0);
  style(Shaded | Textured | Deep, 2);
  set(Fog, 0);
  eyeMatrix();
  for (int i = placeCount - 1; i >= 0; i--) {
    const Place *q = places + i;
    if (q->kind != Cloud || !visible(q->p, q->size * 2)) continue;
    f32 far = length(sub(q->p, cam->eye)), a = limit((far - 12) * 8, 0, 235) * limit((640 - far) * 0.006f, 0, 1);
    square(q->p, times(cam->to.x, q->size * (q->turn > 3 ? 2 : -2)), times(cam->to.y, q->size), withAlpha(theme->cloud, a));
    if (tiles)
      for (int k = 0; k < 4; k++) tiles[(tileCount - 1) * 4 + k].s = k & 1 ? 2032 : 16;
  }
  tilesOut();
}
static void drawWorld(Camera *c, int ring, int last) { // ring: about where the camera is. last: no other view comes after this one
  view(c);
  keep(110);
  drawSky();
  drawHeavens();
  const u8 *q = theme->sky[3];
  colour(FogColour, q[0] << 24 | q[1] << 16 | q[2] << 8 | 255);
  set(Fog, 0xffffffff);
  handOver(0);
  int here = ringNear(ring, c->eye), from = here > 2 ? here - 2 : 0, to = here + 70 * detail, end = ringCount - 1;
  if (to > end) to = end;
  drawTrack(here);
  handOver(0);
  drawScenery(here);
  handOver(0);
  drawFeatures(from, to);
  drawPads(from, to);
  drawShadows();
  set(Fog, 0xffffffff);
  style(Shaded | Textured | Deep, 2);
  drawMarbles();
  drawShine();
  drawClouds();
  drawBoxes(from, to);
  drawBubbles();
  drawWeather();
  drawSparks(last);
}
static Camera lens(f32 zoom, int x, int y, int w, int h) {
  return (Camera){
      .zoom = zoom, .near = 1.5f, .far = 330 + 470 * detail, .x = x, .y = y, .w = w, .h = h, .fogStart = 170 * detail, .fogEnd = 230 + 390 * detail};
}
