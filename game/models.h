// Small models: turned on a lathe or folded from flat faces, with the light already in their colours.
#pragma once
SMALL
typedef struct { // up to 64 corners at a time fit into the signal processor
  Corner *c;
  u8 *list;
  s16 corners, faces;
} Part;
typedef struct {
  s16 first, parts;
  f32 size, wide, high, deep; // how far it reaches in all directions, to the sides, up and down
} Model;
enum { ModelGem, FarGem, ModelPost, FarPost, ModelSpinner, ModelBall, ModelArch, ModelScene, Models = ModelScene + 12, MaxParts = 64 };
static Model models[Models];
static Part parts_[MaxParts];
static Corner modelCorners[3000] ALIGNED;
static u8 modelLists[9000] ALIGNED;
static int cornersUsed, listUsed, partsUsed;
static Model *model; // the one that is being made
static Part *part;

static void newPart(void) {
  cornersUsed += cornersUsed & 1;
  listUsed = listUsed + 15 & ~15;
  part = parts_ + partsUsed++;
  *part = (Part){modelCorners + cornersUsed, modelLists + listUsed};
  model->parts++;
}
static void begin(int n) {
  model = models + n;
  *model = (Model){partsUsed};
  newPart();
}
static void need(int corners_) { // what comes next has to stay together
  if (part->corners + corners_ > 64) newPart();
}
static int corner(V3 p, V3 n, const u8 *rgb, f32 k) { // returns its number
  Corner *c = modelCorners + cornersUsed++;
  shine(c, rgb, n, k);
  setPlace(c, p, V(0, 0, 0), SCALE);
  f32 l = length(p);
  if (l > model->size) model->size = l;
  l = root(p.x * p.x + p.z * p.z);
  if (l > model->wide) model->wide = l;
  if (p.y > model->high) model->high = p.y;
  if (-p.y > model->deep) model->deep = -p.y;
  return part->corners++;
}
static void face(int a, int b, int c) {
  modelLists[listUsed++] = a * 3;
  modelLists[listUsed++] = b * 3;
  modelLists[listUsed++] = c * 3;
  part->faces++;
}
static void flatFace(V3 a, V3 b, V3 c, const u8 *rgb, f32 k) { // with a light of its own
  need(3);
  V3 n = unit(cross(sub(b, a), sub(c, a)));
  int i = corner(a, n, rgb, k);
  corner(b, n, rgb, k);
  corner(c, n, rgb, k);
  face(i, i + 1, i + 2);
}
// Rings of corners around the line from a on along y. Each ring: radius, height, and the number of its colour.
typedef struct {
  f32 r, y;
  u8 rgb[3];
} Turn;
static void lathe(V3 at, const Turn *t, int n, int sides, f32 rough, u32 seed) {
  need(n * sides);
  int first = part->corners;
  for (int i = 0; i < n; i++) {
    const Turn *a = t + (i ? i - 1 : 0), *b = t + (i + 1 < n ? i + 1 : i);
    f32 dr = b->r - a->r, dy = b->y - a->y;
    for (int k = 0; k < sides; k++) {
      f32 q = k * 2 * PI / sides, x = sine(q), z = cosine(q), far = t[i].r * (1 + (chance(&seed) - 0.5f) * rough);
      corner(add(at, V(x * far, t[i].y + (chance(&seed) - 0.5f) * rough * t[i].r * 0.5f, z * far)), unit(V(x * dy, -dr, z * dy)), t[i].rgb,
             1 + (chance(&seed) - 0.5f) * rough * 0.5f);
    }
  }
  for (int i = 0; i + 1 < n; i++)
    for (int k = 0; k < sides; k++) {
      int a = first + i * sides + k, b = first + i * sides + (k + 1) % sides;
      face(a, b, a + sides);
      face(b, b + sides, a + sides);
    }
}
static void blob(V3 at, f32 r, f32 flat, const u8 *top, const u8 *low, int sides, u32 seed, f32 rough) { // a round thing with two colours
  Turn t[5];
  static const f32 high[5] = {-0.95f, -0.45f, 0.25f, 0.78f, 1};
  for (int i = 0; i < 5; i++) {
    t[i] = (Turn){r * root(1 - high[i] * high[i] + 0.0001f), high[i] * r * flat};
    for (int k = 0; k < 3; k++) t[i].rgb[k] = mix(low[k], top[k], limit(high[i] * 0.6f + 0.55f, 0, 1));
  }
  lathe(at, t, 5, sides, rough, seed);
}
FAST static void drawModel(const Model *m, const Axes *a, V3 p, f32 size_) {
  matrix(a, p, size_ / SCALE);
  for (const Part *q = parts_ + m->first, *end = q + m->parts; q < end; q++) {
    if (q->corners) corners(q->c, q->corners, 0);
    for (int i = 0; i < q->faces; i += 40) triangles(q->list + i * 3, q->faces - i > 40 ? 40 : q->faces - i);
  }
}

SMALL
#define RGB(r, g, b) ((const u8[3]){r, g, b})

// ---- what stands beside the track ----
typedef struct {
  V3 p;
  f32 turn, size;
  s16 kind, ring;
} Place;
enum { Cloud = 100, MaxPlaces = 260 };
static Place places[MaxPlaces];
static int placeCount, sceneKinds;
static void layers(V3 at, const f32 (*shape)[2], int n, int sides, const u8 *a, const u8 *b, const u8 *c, f32 k, f32 rough,
                   u32 seed) { // on a lathe, in turn with these colours
  Turn t[12];
  for (int i = 0; i < n; i++) {
    const u8 *q = i % 3 == 0 ? a : i % 3 == 1 ? b : c;
    t[i] = (Turn){shape[i][0] * k, shape[i][1] * k, {q[0], q[1], q[2]}};
  }
  lathe(at, t, n, sides, rough, seed);
}
static void island(const u8 *grass, const u8 *earth, const u8 *deep, int sides, u32 seed) { // a piece of land that floats
  Turn t[5] = {{0.1f, 0.9f}, {4.4f, 0.7f}, {6.2f, -0.3f}, {4.2f, -3}, {0.2f, -8.5f}};
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 3; k++) t[i].rgb[k] = (i < 2 ? grass : i < 4 ? earth : deep)[k];
  lathe(V(0, 0, 0), t, 5, sides, 0.35f, seed);
}
static void tree(V3 at, f32 high, const u8 *leaf, const u8 *dark, int round, u32 seed) {
  static const f32 trunk[2][2] = {{0.28f, -0.5f}, {0.2f, 3}}, ball[4][2] = {{0.12f, 0.36f}, {0.38f, 0.6f}, {0.3f, 0.92f}, {0.02f, 1.08f}},
                   fir[4][2] = {{0.34f, 0.28f}, {0.14f, 0.6f}, {0.24f, 0.58f}, {0.01f, 1.1f}};
  layers(at, trunk, 2, 3, RGB(130, 84, 50), RGB(110, 70, 44), 0, 1, 0, 1);
  layers(at, round ? ball : fir, 4, round ? 6 : 5, dark, leaf, round ? leaf : dark, high, 0.16f, seed);
}
static void crystal(V3 at, V3 to, f32 wide, const u8 *rgb) { // a six-sided one from at to its tip
  V3 z = unit(sub(to, at)), x = unit(cross(z, V(0.3f, 0.2f, 1))), y = cross(z, x), m = between(at, to, 0.72f);
  static const f32 light[6] = {1.25f, 0.75f, 1.0f, 0.6f, 1.4f, 0.85f};
  for (int k = 0; k < 6; k++) {
    f32 a = k * PI / 3, b = a + PI / 3;
    V3 p = add(times(x, cosine(a) * wide), times(y, sine(a) * wide)), q = add(times(x, cosine(b) * wide), times(y, sine(b) * wide));
    flatFace(add(m, p), add(m, q), add(at, times(q, 0.7f)), rgb, light[k]);
    flatFace(add(m, p), add(at, times(q, 0.7f)), add(at, times(p, 0.7f)), rgb, light[k]);
    flatFace(to, add(m, q), add(m, p), rgb, light[k] * 1.3f);
  }
}
static void gear(f32 r, f32 thick, const u8 *face_, const u8 *side_) { // stands upright, turns around z
  enum { Teeth = 10, Edge = Teeth * 4 };
  for (int half = 0; half < 2; half++) {
    newPart();
    f32 z = half ? -thick : thick;
    int m = corner(V(0, 0, z * 1.5f), V(0, 0, z), RGB(90, 70, 60), 1);
    for (int k = 0; k < Edge; k++) {
      f32 a = (k + ((k & 1) ? 0.25f : -0.25f)) * 2 * PI / Edge, q = (k & 3) < 2 ? r : r * 0.8f;
      corner(V(sine(a) * q, cosine(a) * q, z), V(sine(a) * 0.5f, cosine(a) * 0.5f, z), face_, (k & 3) < 2 ? 1.1f : 0.85f);
    }
    for (int k = 0; k < Edge; k++) face(m, m + 1 + (k + half) % Edge, m + 1 + (k + !half) % Edge);
  }
  for (int half = 0; half < 2; half++) {
    newPart();
    for (int k = 0; k <= Edge / 2; k++)
      for (int i = 0; i < 2; i++) {
        int j = (k + half * Edge / 2) % Edge;
        f32 a = (j + ((j & 1) ? 0.25f : -0.25f)) * 2 * PI / Edge, q = (j & 3) < 2 ? r : r * 0.8f;
        corner(V(sine(a) * q, cosine(a) * q, i ? -thick : thick), V(sine(a), cosine(a), 0), side_, 1);
      }
    for (int k = 0; k < Edge / 2; k++) face(k * 2, k * 2 + 1, k * 2 + 2), face(k * 2 + 2, k * 2 + 1, k * 2 + 3);
  }
}
static void tower(f32 wide, f32 high, int floors, const u8 *lit, const u8 *dark, const u8 *roof) { // with bands of light
  for (int i = 0; i < floors; i++) {
    Turn t[4];
    for (int k = 0; k < 4; k++) {
      const u8 *q = k > 1 ? lit : dark;
      t[k] = (Turn){wide * (i == floors - 1 ? 0.8f : 1), -30 + (high + 30) * (i + (k == 0 ? 0 : k == 3 ? 1 : 0.72f)) / floors, {q[0], q[1], q[2]}};
    }
    lathe(V(0, 0, 0), t, 4, 4, 0, 1);
  }
  const Turn top[3] = {{wide * 0.8f, high, {roof[0], roof[1], roof[2]}}, {0.5f, high + 2, {roof[0], roof[1], roof[2]}}, {0.05f, high + 12, {255, 255, 255}}};
  lathe(V(0, 0, 0), top, 3, 4, 0, 1);
}
// How the things of a world stand around: how low and high, how far away at least, how large, and how they move.
enum { Still, Spins, Turns, Floats };
typedef struct {
  s8 low, high;
  u8 away, small, large, move;
} Stand;
static const Stand stands[][3] = {
    {{-16, 4, 14, 9, 25, 0}, {-16, 4, 14, 9, 25, 0}},
    {{-40, 0, 30, 12, 34, 0}, {-18, 0, 16, 8, 18, 0}, {-30, 20, 24, 6, 14, Spins}},
    {{-18, 2, 14, 8, 22, 0}, {-22, 4, 18, 10, 26, 0}, {-30, 30, 20, 5, 12, Spins}},
    {{-60, -6, 34, 10, 20, 0}, {-50, 0, 30, 9, 18, 0}, {2, 26, 12, 8, 14, Spins}},
    {{-22, 0, 15, 8, 22, 0}, {-34, -10, 16, 9, 20, 0}, {-6, 24, 12, 8, 18, Floats}},
    {{-60, -20, 40, 14, 34, 0}, {-34, 2, 18, 9, 22, 0}},
    {{-60, 50, 90, 14, 40, Spins}, {-26, 26, 18, 6, 18, Spins}, {-12, 20, 12, 7, 13, Spins}},
    {{-30, 20, 10, 12, 34, Turns}, {-36, 20, 10, 12, 40, Turns}, {-50, 0, 18, 9, 16, 0}},
};
static void makeThing(int world_, int k, int far) {
  static const f32 mesa[9][2] = {{0.1f, 7}, {4.6f, 6.8f}, {5.2f, 4}, {4.2f, 3.6f}, {4.7f, -2}, {5.6f, -2.6f}, {5.2f, -11}, {6.4f, -12}, {8, -40}},
                   cactus[4][2] = {{0.7f, 0}, {0.9f, 2}, {0.9f, 4.6f}, {0.1f, 5.6f}}, arm[4][2] = {{0.4f, 0}, {0.6f, 0.6f}, {0.6f, 2}, {0.1f, 2.7f}},
                   rock[4][2] = {{0.1f, 2.4f}, {2.6f, 1}, {2.2f, -1.4f}, {0.1f, -3}}, cup[3][2] = {{0.3f, -0.5f}, {1.1f, 2.6f}, {2.1f, 3.9f}},
                   fire[7][2] = {{0.4f, 7}, {2.6f, 8.6f}, {3.4f, 6.4f}, {6, 1}, {9, -6}, {13, -16}, {16, -30}},
                   kelp[7][2] = {{0.5f, -12}, {1.5f, -6}, {0.5f, -1}, {1.4f, 4}, {0.5f, 9}, {1.1f, 13}, {0.05f, 18}},
                   bell[5][2] = {{0.1f, 2.2f}, {1.7f, 1.6f}, {2.6f, 0}, {2, -0.5f}, {1.5f, -0.1f}};
  switch (world_ * 4 + k) {
    case 0:
    case 1:
      island(RGB(120, 214, 88), RGB(178, 124, 84), RGB(120, 80, 70), far ? 4 : 7, 5 + k);
      if (far) break;
      if (k)
        tree(V(0.6f, 0.5f, -0.4f), 7.5f, RGB(64, 176, 110), RGB(24, 104, 84), 0, 4), tree(V(-2.9f, 0.4f, 1), 5, RGB(84, 190, 110), RGB(30, 114, 84), 0, 14);
      else
        tree(V(-1.8f, 0.4f, 1), 6.4f, RGB(96, 210, 92), RGB(40, 140, 84), 1, 3), tree(V(2, 0.4f, -1.2f), 4.6f, RGB(150, 220, 80), RGB(70, 150, 70), 1, 9);
      break;
    case 4: layers(V(0, 0, 0), mesa, 9, far ? 4 : 7, RGB(226, 150, 92), RGB(190, 92, 56), RGB(236, 178, 118), 1, 0.2f, 11); break;
    case 5:
      island(RGB(236, 180, 110), RGB(196, 108, 66), RGB(120, 60, 50), far ? 4 : 7, 8);
      if (far) break;
      layers(V(0.4f, 0.5f, 0), cactus, 4, 6, RGB(40, 120, 70), RGB(90, 170, 80), RGB(70, 150, 76), 1, 0, 1);
      layers(V(1.9f, 2.1f, 0), arm, 4, 5, RGB(40, 120, 70), RGB(90, 170, 80), RGB(70, 150, 76), 1, 0, 1);
      layers(V(-1, 1.3f, 0.2f), arm, 4, 5, RGB(40, 120, 70), RGB(90, 170, 80), RGB(70, 150, 76), 1, 0, 1);
      break;
    case 6: layers(V(0, 0, 0), rock, 4, far ? 4 : 6, RGB(226, 150, 92), RGB(190, 92, 56), RGB(150, 74, 56), 1, 0.4f, 2); break;
    case 8:
      island(RGB(250, 252, 255), RGB(150, 180, 226), RGB(80, 110, 180), far ? 4 : 7, 6);
      if (!far)
        tree(V(-1.4f, 0.4f, 0.6f), 7.4f, RGB(236, 246, 255), RGB(40, 104, 110), 0, 4), tree(V(2, 0.4f, -1), 5, RGB(236, 246, 255), RGB(44, 112, 116), 0, 14);
      break;
    case 9:
      crystal(V(0, -5, 0), V(0.5f, 9, 0.4f), 1.6f, RGB(130, 220, 255));
      crystal(V(0.6f, -4, 0.3f), V(4.4f, 5, 1.8f), 1.1f, RGB(160, 200, 255));
      if (!far) crystal(V(-0.6f, -4, 0), V(-4, 4, -1.4f), 1.2f, RGB(110, 190, 250)), crystal(V(0, -4, 0.6f), V(-0.6f, 3, 4), 0.9f, RGB(190, 240, 255));
      break;
    case 10: crystal(V(0, -2.4f, 0), V(0, 2.8f, 0), 1.3f, RGB(190, 240, 255)); break;
    case 12: tower(4, 20, far ? 3 : 7, RGB(255, 230, 140), RGB(36, 30, 84), RGB(70, 50, 140)); break;
    case 13: tower(6, 9, far ? 3 : 6, RGB(90, 230, 255), RGB(50, 26, 90), RGB(255, 70, 190)); break;
    case 14:
      crystal(V(0, -2.2f, 0), V(0, 2.2f, 0), 1.5f, RGB(255, 90, 210));
      crystal(V(0, 2.6f, 0), V(0, 4, 0), 0.5f, RGB(120, 255, 255));
      break;
    case 16:
      island(RGB(240, 216, 160), RGB(150, 130, 130), RGB(60, 70, 110), far ? 4 : 7, 15);
      if (far) break;
      layers(V(-1.4f, 0.4f, 0.8f), cup, 3, 7, RGB(200, 50, 90), RGB(255, 110, 140), RGB(255, 200, 190), 1, 0.15f, 4);
      layers(V(2, 0.4f, -0.8f), cup, 3, 6, RGB(200, 90, 20), RGB(255, 160, 50), RGB(255, 230, 130), 0.7f, 0.15f, 5);
      layers(V(1, 0.4f, 2.2f), cup, 3, 6, RGB(110, 50, 180), RGB(190, 110, 255), RGB(230, 200, 255), 0.55f, 0.15f, 6);
      break;
    case 17:
      for (int i = 0; i < (far ? 1 : 3); i++)
        layers(V(i * 2.6f - 2, i * 2 - 2, i % 2 * 2.5f), kelp, 7, far ? 3 : 4, RGB(20, 110, 80), RGB(70, 190, 90), RGB(40, 150, 90), 1 - i * 0.15f, 0.5f,
               7 + i);
      break;
    case 18:
      layers(V(0, 0, 0), bell, 5, far ? 6 : 9, RGB(255, 220, 255), RGB(240, 130, 230), RGB(170, 80, 220), 1, 0, 1);
      if (!far)
        for (int i = 0; i < 5; i++) {
          V3 p = V(sine(i * 1.257f) * 1.5f, -0.3f, cosine(i * 1.257f) * 1.5f);
          flatFace(p, add(p, V(0.5f, 0, 0.3f)), add(times(p, 0.7f), V(0, -5, 0)), RGB(250, 190, 250), 1.2f);
        }
      break;
    case 20: layers(V(0, 0, 0), fire, 7, far ? 5 : 8, RGB(255, 200, 60), RGB(255, 110, 20), RGB(110, 50, 44), 1, 0.12f, 3); break;
    case 21: {
      static const s8 at_[6][3] = {{0, 0, 7}, {3, 1, 3}, {-2, 3, 5}, {-3, -2, 1}, {1, -3, 4}, {3, -3, 0}};
      for (int i = 0; i < (far ? 3 : 6); i++) {
        const Turn t[4] = {{0, at_[i][2] + 0.1f, {150, 130, 134}}, {1.7f, at_[i][2], {140, 120, 124}}, {1.7f, -7, {70, 58, 70}}, {1.3f, -16, {255, 100, 20}}};
        lathe(V(at_[i][0], 0, at_[i][1]), t, 4, 6, 0, 1);
      }
      break;
    }
    case 24: { // a planet with a ring
      int n = far ? 10 : 20;
      blob(V(0, 0, 0), 5, 1, RGB(255, 190, 120), RGB(170, 70, 120), far ? 6 : 10, 1, 0);
      newPart();
      for (int i = 0; i < n; i++)
        for (int j = 0; j < 2; j++) {
          f32 a = i * 2 * PI / n, r = j ? 10 : 6.6f;
          corner(V(sine(a) * r, sine(a) * r * 0.35f, cosine(a) * r), V(0, 1, 0), j ? RGB(150, 130, 230) : RGB(255, 230, 190), 1.1f);
        }
      for (int i = 0; i < n; i++)
        face(i * 2, i * 2 + 1, (i * 2 + 2) % (n * 2)), face((i * 2 + 2) % (n * 2), i * 2 + 1, (i * 2 + 3) % (n * 2)),
            face(i * 2, (i * 2 + 2) % (n * 2), i * 2 + 1), face((i * 2 + 2) % (n * 2), (i * 2 + 3) % (n * 2), i * 2 + 1);
      break;
    }
    case 25: blob(V(0, 0, 0), 2.6f, 0.8f, RGB(170, 150, 190), RGB(80, 66, 110), far ? 5 : 7, 9, 0.5f); break;
    case 26:
      for (int i = 0; i < 4; i++) {
        f32 a = i * PI / 2;
        crystal(V(0, 0, 0), V(cosine(a) * 3, sine(a) * 3, 0), 0.7f, RGB(255, 236, 120));
      }
      break;
    case 28: gear(5, 0.8f, RGB(236, 186, 84), RGB(190, 130, 50)); break;
    case 29: gear(6, 1, RGB(206, 120, 80), RGB(150, 80, 54)); break;
    case 30: tower(3.4f, 14, far ? 2 : 5, RGB(255, 226, 150), RGB(120, 82, 60), RGB(70, 130, 130)); break;
  }
}
static void makeSceneModels(void) { // each comes twice: for close by, and with less detail for far away
  int w = theme - themes;
  for (sceneKinds = 0; sceneKinds < 3 && stands[w][sceneKinds].large; sceneKinds++)
    for (int far = 0; far < 2; far++) {
      begin(ModelScene + sceneKinds * 2 + far);
      makeThing(w, sceneKinds, far);
    }
}
static int isFree(V3 p, f32 around, f32 over, f32 under) { // away from the track?
  for (int i = 0; i < ringCount; i += 2) {
    V3 d = sub(rings[i].c, p);
    f32 far = around + rings[i].w;
    if (d.y < over + 3 && d.y > -under && d.x * d.x + d.z * d.z < far * far) return 0;
  }
  return 1;
}
static void place(int kind, V3 p, f32 turn, f32 size_, int ring) {
  if (placeCount < MaxPlaces) places[placeCount++] = (Place){p, turn, size_, kind, ring};
}
static void decorate(void) {
  u32 seed = 4711;
  placeCount = 0;
  int arena = ringCount < 20;
  for (int n = 4; n < (arena ? 70 : ringCount); n += 3) {
    int i = arena ? 4 : n;
    const Ring *r = rings + i;
    f32 side = chance(&seed) < 0.5f ? -1 : 1, far = chance(&seed), turn = chance(&seed) * 6, k = chance(&seed), high = chance(&seed);
    V3 out_ = unit(V(r->a.z.z * side, 0, -r->a.z.x * side));
    if (arena) out_ = V(sine(n * 2.4f), 0, cosine(n * 2.4f));
    int kind = (dice(&seed) >> 9) % (sceneKinds + !!(theme->more & Clouds));
    if (kind == sceneKinds) { // a cloud
      f32 q = 6 + k * 11;
      V3 p = more(r->c, out_, r->w + 14 + far * 60);
      p.y += -34 + high * 50;
      if (isFree(p, q * 2, q, q)) place(Cloud, p, turn, q, i);
      continue;
    }
    const Stand *s = stands[theme - themes] + kind;
    const Model *m = models + ModelScene + kind * 2;
    f32 q = (s->small + (s->large - s->small) * k) * 0.1f, wide = m->wide * q;
    V3 p = more(r->c, out_, r->w + s->away * 0.5f + wide * 0.7f + far * 60);
    p.y += s->low + (s->high - s->low) * high;
    if (isFree(p, wide, m->high * q, m->deep * q)) place(kind, p, turn, q, i);
  }
}
static void makeModels(void) {
  cornersUsed = listUsed = partsUsed = 0;
  begin(ModelGem);
  for (int k = 0; k < 6; k++) { // a cut stone
    f32 a = k * PI / 3, b = a + PI / 3;
    V3 p = V(sine(a) * 0.62f, 0.12f, cosine(a) * 0.62f), q = V(sine(b) * 0.62f, 0.12f, cosine(b) * 0.62f);
    static const f32 light[6] = {1.5f, 0.8f, 1.9f, 0.65f, 1.3f, 1.0f};
    flatFace(V(0, 1, 0), p, q, RGB(255, 214, 60), light[k]);
    flatFace(V(0, -0.95f, 0), q, p, RGB(255, 150, 30), light[5 - k]);
  }
  begin(FarGem);
  static const Turn stone[] = {{0.05f, -0.95f, {255, 150, 30}}, {0.62f, 0.12f, {255, 190, 40}}, {0.05f, 1, {255, 230, 90}}};
  lathe(V(0, 0, 0), stone, 3, 4, 0, 1);
  begin(ModelPost);
  static const Turn post[] = {{1.05f, 0, {230, 240, 255}},  {0.7f, 0.5f, {230, 240, 255}}, {0.7f, 1.7f, {90, 110, 255}}, {1.25f, 2.0f, {255, 70, 110}},
                              {1.3f, 2.8f, {255, 90, 120}}, {0.7f, 3.3f, {255, 235, 235}}, {0, 3.4f, {255, 255, 255}}};
  lathe(V(0, 0, 0), post, 7, 8, 0, 1);
  begin(FarPost);
  static const Turn farPost[] = {{0.7f, 0, {200, 210, 240}}, {0.7f, 1.9f, {90, 110, 255}}, {1.3f, 2.2f, {255, 80, 115}}, {0.5f, 3.4f, {255, 200, 210}}};
  lathe(V(0, 0, 0), farPost, 4, 5, 0, 1);
  begin(ModelSpinner); // a bar along x, one long
  for (int k = 0; k < 7; k++)
    for (int i = 0; i < 6; i++) {
      f32 a = i * PI / 3, x = k / 3.0f - 1;
      V3 n = V(0, sine(a), cosine(a));
      corner(V(x, n.y * 0.5f, n.z * 0.5f), n, k & 1 ? RGB(255, 255, 255) : RGB(255, 80, 60), 1);
      if (k < 6) face(k * 6 + i, k * 6 + 6 + i, k * 6 + (i + 1) % 6), face(k * 6 + (i + 1) % 6, k * 6 + 6 + i, k * 6 + 6 + (i + 1) % 6);
    }
  begin(ModelBall);
  static const Turn heavy[] = {{0.05f, -1, {170, 50, 80}},   {0.5f, -0.87f, {220, 70, 80}},  {0.87f, -0.5f, {250, 80, 70}}, {1, 0, {255, 250, 245}},
                               {0.87f, 0.5f, {255, 90, 70}}, {0.5f, 0.87f, {255, 245, 240}}, {0.05f, 1, {255, 255, 255}}};
  lathe(V(0, 0, 0), heavy, 7, 9, 0, 1);
  begin(ModelArch); // over the start and the finish; half as wide as it says in size
  for (int k = 0; k <= 10; k++) {
    f32 a = k * PI / 10;
    V3 n = V(-cosine(a), sine(a), 0);
    for (int i = 0; i < 4; i++) {
      V3 p = times(n, i == 1 || i == 2 ? 1.0f : 0.86f);
      p.y = p.y * 0.95f - 0.15f;
      p.z = i > 1 ? 0.07f : -0.07f;
      corner(p, i == 0 || i == 3 ? times(n, -1) : n, k & 1 ? RGB(255, 255, 255) : theme->rail[1], 1);
    }
    if (k < 10)
      for (int i = 0; i < 4; i++) {
        int p = k * 4 + i, q = k * 4 + (i + 1) % 4;
        face(p, p + 4, q);
        face(q, p + 4, q + 4);
      }
  }
  makeSceneModels();
  store(modelCorners, sizeof modelCorners);
  store(modelLists, sizeof modelLists);
}
FAST
