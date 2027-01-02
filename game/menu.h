// What is on the screen: the world from one or several cameras, and the words on top of it.
#pragma once
static Game shown;        // the game as it was when this picture was begun
static u32 version;       // of the track that the world was made for
static u16 best[Courses]; // best times, in fields
static u8 cups[8];        // the best place in each tour at each level, 0: none yet
static int seat = -1;     // online: the one whose picture this is

static const u32 PlayerInk[4] = {0xff7060ff, 0x60b0ffff, 0x80f080ff, 0xffd850ff};
static const char *const PlayerName[4] = {"P1", "P2", "P3", "P4"}, *const MarbleName[8] = {"OCEAN",  "EMBER",  "CLOVER",  "HONEY",
                                                                                           "VIOLET", "LAGOON", "BLOSSOM", "SMOKE"},
                         *const Levels[4] = {"EASY", "NORMAL", "HARD", "EXPERT"}, *const CupName[2] = {"DAYLIGHT TOUR", "MIDNIGHT TOUR"};
enum { White = (int)0xffffffff, Gold = (int)0xffe048ff, Soft = (int)0xc8d4f0ff };

static const char *nameOf(int who, int look) { // online, everybody is YOU at home
  if (who > 3 || !(shown.joined >> who & 1)) return MarbleName[look & 7];
  return (seat < 0 ? !(shown.joined & shown.joined - 1) : who == seat) ? "YOU" : PlayerName[who];
}
static const char *courseName(int n) { return n == Surprise ? "SURPRISE" : tracks[n].name; }
static u32 rainbow(f32 k) {
  u8 c[3];
  for (int i = 0; i < 3; i++) c[i] = 165 + 90 * sine((k + i / 3.0f) * 2 * PI);
  return withAlpha(c, 255);
}
static void card(f32 x0, f32 y0, f32 x1, f32 y1, u32 rgba) {
  paper(rgba);
  box(x0, y0, x1, y1);
  writing();
}
static int onScreen(V3 p, f32 *x, f32 *y) { // where a place in the world is on the picture
  V3 d = sub(p, cam->eye);
  f32 z = dot(d, cam->to.z), k = cam->zoom * cam->h * 0.5f / (z > 1 ? z : 1);
  *x = cam->x + cam->w * 0.5f + dot(d, cam->to.x) * k;
  *y = cam->y + cam->h * 0.5f - dot(d, cam->to.y) * k;
  return z > 1;
}
static void medalText(f32 x, f32 y, int place, u32 rgba, f32 k) {
  static const char *const th[] = {"ST", "ND", "RD", "TH"};
  char t[2] = {(char)('1' + place), 0};
  f32 e = print(x, y, t, rgba, k);
  print(e + 1, y + 3 * k, th[place > 3 ? 3 : place], rgba, 0.5f * k);
}
static void drawLogo(f32 y) {
  static const char name[] = "SWIRLWIND";
  f32 k = 1.12f, x = WIDTH / 2 - widthOf(name, k) / 2, t = shown.clock * DT;
  for (int pass = 0; pass < 2; pass++) {
    f32 at_ = x;
    for (int i = 0; i < 9; i++) {
      char c[2] = {name[i], 0};
      f32 high = y + 5 * sine(t * 2.2f - i * 0.55f), in = limit(1 - (t - i * 0.06f) * 2.5f, 0, 1);
      high -= in * in * 120;
      if (pass)
        at_ = print(at_, high, c, rainbow(i * 0.09f - t * 0.12f), k);
      else
        at_ = print(at_ + 3, high + 4, c, 0x101430ff, k) - 3;
    }
  }
}
static void drawCurtain(void) {
  int c = shown.curtain;
  if (!c) return;
  f32 k = c > 0 ? c / (f32)Curtain : -c / (f32)Curtain;
  paper(0x0c1028ff);
  for (int i = 0; i < 8; i++) {
    f32 w = eased(limit(k * 1.7f - (c > 0 ? i : 7 - i) * 0.1f, 0, 1)) * WIDTH;
    if (w < 1) continue;
    if (i & 1)
      box(0, i * 30, w, i * 30 + 30);
    else
      box(WIDTH - w, i * 30, WIDTH, i * 30 + 30);
  }
}
static void drawChoices(const char *const *what, int n, int row, f32 y, f32 step, f32 k) { // a list to choose from
  for (int i = 0; i < n; i++) {
    int on = i == row;
    f32 q = on ? k * (1.12f + 0.05f * sine(shown.clock * 0.16f)) : k;
    centred(WIDTH / 2, y + i * step - (q - k) * 16, what[i], on ? Gold : Soft, q);
  }
}
// ---- one's own best race, to race against: where it was every five fields ----
enum { GhostSteps = 890 };
typedef struct {
  u16 far; // along the track, in 64ths of a ring
  s8 u;    // across it, in eighths
  u8 h;    // over it, in eighths
} Step_;
typedef struct {
  u32 mark;
  u16 count, look;
  Step_ at[GhostSteps];
} Run;
static Run runs[2] ALIGNED; // the best one, and this one
static int behind;          // fields
static void haunt(void) {
  Run *now = runs + 1, *was = runs;
  const Marble *m = scene.m;
  ghostSeen = 0;
  if (!scene.trial || scene.phase < Racing) {
    now->count = 0;
    return;
  }
  u32 n = scene.clock / 5;
  if (!m->done)
    while (now->count <= n && now->count < GhostSteps)
      now->at[now->count++] = (Step_){limit(m->far * 64, 0, 65535), limit(m->u * 8, -127, 127), limit((m->h - 1) * 8, 0, 255)};
  now->look = m->look;
  if (was->mark != 0x47480000u + shown.course || n + 1 >= was->count) return;
  const Step_ *a = was->at + n, *b = a + 1;
  f32 f = (scene.clock - n * 5) * 0.2f, far = mix(a->far, b->far, f) / 64, u = mix(a->u, b->u, f) / 8;
  int ring = far;
  const Ring *r = rings + ring, *q = r + 1;
  f = far - ring;
  Axes x = {between(r->a.x, q->a.x, f), between(r->a.y, q->a.y, f), r->a.z};
  V3 up;
  ghost.p = surfaceAt(between(r->c, q->c, f), &x, mix(r->k, q->k, f), u, &up);
  ghost.p = more(ghost.p, up, 1 + mix(a->h, b->h, f) / 8);
  ghostSeen = 1;
  static int place_;
  if (n < 2) place_ = 0;
  while (place_ + 1 < was->count && was->at[place_].far < m->far * 64) place_++;
  behind = scene.clock - place_ * 5;
}
static void drawPlayer(int who, int x, int y, int w, int h, int last) { // the race for one of the players
  Eye *e = eyes + (who & 3);
  follow(e, who);
  Camera c = lens(e->zoom * (w > h * 2 ? 1.3f : 1), x, y, w, h);
  const Marble *m = scene.m + who;
  V3 back = e->ahead;
  if (m->done) back = turned(back, e->up, limit((scene.clock - m->time) * 0.02f, 0, 2.6f)); // around those who are through
  aim(&c, more(more(e->at, back, -e->dist), e->up, e->dist * 0.44f), more(more(e->at, back, 10), e->up, 1.2f), e->up);
  rush = m->v;
  drawWorld(&c, m->ring, last);
  rush = V(0, 0, 0);
  writing();
  for (int i = 0; i < 4; i++)
    if (i != who && shown.joined >> i & 1 && scene.m[i].state != Out) { // who the others are
      f32 px, py;
      V3 p = more(scene.m[i].p, scene.m[i].up, scene.m[i].r + 0.4f);
      f32 k = limit(26 / length(sub(p, cam->eye)), 0.3f, 0.5f);
      if (onScreen(p, &px, &py) && dot(sub(p, cam->eye), cam->to.z) < 150) centred(px, py - 26 * k, PlayerName[i], PlayerInk[i], k);
    }
  if (shown.screen != Results) drawPanel(who, x, y, w, h);
  if (ghostSeen && scene.clock > 120 && !m->done) { // how far ahead of one's best, or behind it
    char t[16];
    int n = size(behind);
    t[0] = behind > 0 ? '+' : '-';
    timeText(t + 1, n);
    printClock(WIDTH - 10, 26, t, behind > 0 ? 0xff9070ff : 0x90ff90ff, 0.45f);
  }
}
static void drawArena(void) { // one camera for everybody
  static Eye calm;
  Camera c = lens(2.05f, 0, 0, WIDTH, HEIGHT);
  V3 m = arenaMiddle;
  f32 t = scene.clock * DT, low = scene.phase == Counting ? limit((scene.left - 40) * 0.01f, 0, 1) : 0;
  aim(&c, more(m, V(sine(t * 0.15f) * 6, mix(46, 10, low), mix(-38, -52, low)), 1), more(m, V(0, 0, -0.5f), 1), V(0, 1, 0));
  drawWorld(&c, 4, 1);
  for (int i = 0; i < 4; i++)
    if (shown.joined >> i & 1 && !scene.m[i].state) {
      f32 x, y;
      onScreen(more(scene.m[i].p, V(0, 1, 0), scene.m[i].r), &x, &y);
      card(x - 13, y - 9, x + 13, y - 6, 0x101430ff);
      paper(scene.m[i].energy > 0.3f ? 0x60d8ffff : 0xff9050ff);
      box(x - 12, y - 8, x - 12 + 24 * scene.m[i].energy, y - 7);
      writing();
      centred(x, y - 27, nameOf(i, 0), PlayerInk[i], 0.45f);
      if (scene.m[i].item || scene.m[i].turning) {
        char s[2] = {(char)('a' - 1 + (scene.m[i].turning ? 1 + (scene.clock >> 2) % 6 : scene.m[i].item)), 0};
        print(x + 14, y - 30, s, itemInk[scene.m[i].turning ? 1 : scene.m[i].item], 0.6f);
      }
    }
  for (int i = 0; i < Racers; i++) { // who is still in, and how often each has won
    const Marble *q = scene.m + i;
    f32 x = 60 + i * 26;
    paper(q->done > 1 ? 0x10143060 : 0x101430ff);
    box(x - 7, 8, x + 7, 20);
    colour(PrimaryColour, withAlpha(glassColours[q->look & 7][1], q->done > 1 ? 70 : 255));
    box(x - 6, 9, x + 6, 19);
    colour(PrimaryColour, Gold);
    for (int k = 0; k < shown.points[i]; k++) box(x - 7 + k * 5, 23, x - 4 + k * 5, 26);
  }
  writing();
  if (scene.phase == Counting && scene.left <= 150) drawCount(0, 0, WIDTH, HEIGHT, 1);
  if (scene.phase == Racing && scene.clock < 50) drawCount(0, 0, WIDTH, HEIGHT, 1);
  if (scene.phase == Racing && scene.clock > 1500 && scene.clock < 1620 && scene.clock & 16) centred(WIDTH / 2, 190, "HOLD ON!", 0xff7060ff, 1);
  if (scene.phase == Over && shown.screen == Drive) {
    int who = scene.order[0], look = scene.m[who].look & 7;
    const char *name = nameOf(who, look);
    centred(WIDTH / 2, 70, name, withAlpha(glassColours[look][0], 255), 1.2f);
    centred(WIDTH / 2, 110, *name == 'Y' ? "WIN!" : "WINS!", Gold, 1.2f);
  }
}
static void drawResults(void) {
  char t[16];
  int tour = shown.mode == Tour;
  card(20, 16, 300, 226, 0x101430b0);
  centred(WIDTH / 2, 14, shown.arena ? "KNOCKOUT" : courseName(shown.course), Gold, 0.7f);
  for (int i = 0; i < scene.count; i++) {
    int who = scene.order[i], player = who < 4 && shown.joined >> who & 1;
    const Marble *m = scene.m + who;
    f32 y = 42 + i * 21, in = limit(shown.clock * 0.12f - i * 0.5f, 0, 1);
    if (in <= 0) break;
    f32 x = 30 + (1 - in) * 300;
    u32 rgba = player ? PlayerInk[who] : White;
    medalText(x, y, i, i == 0 ? Gold : rgba, 0.62f);
    print(x + 42, y, nameOf(who, m->look), rgba, 0.5f);
    if (m->done) print(x + 153, y, timeText(t, m->time), rgba, 0.5f);
    if (shown.arena)
      for (int k = 0; k < shown.points[who]; k++) print(x + 228 + k * 12, y, "!", Gold, 0.5f);
    if (tour) {
      t[0] = '+';
      digits(t + 1, shown.won[who], 1);
      print(x + 230, y, t, 0x90ff90ff, 0.5f);
    }
  }
  if (shown.mode == Trial && scene.m[0].time == best[shown.course]) centred(WIDTH / 2, 110, "NEW BEST TIME!", rainbow(shown.clock * 0.01f), 0.9f);
}
static void drawStanding(void) {
  char t[8];
  card(20, 10, 300, 232, 0x101430b0);
  int winner = shown.order[0], first = winner < 4 && shown.joined >> winner & 1;
  centred(WIDTH / 2, 8,
          first                     ? "CHAMPION!"
              : shown.mode == Knock ? "KNOCKOUT"
                                    : CupName[shown.cup],
          first ? rainbow(shown.clock * 0.01f) : Gold, first ? 1 : 0.8f);
  for (int i = 0; i < Racers; i++) {
    int who = shown.order[i], player = who < 4 && shown.joined >> who & 1;
    f32 y = 46 + i * 22, in = limit(shown.clock * 0.08f - (Racers - i) * 0.4f, 0, 1), x = 40 + (1 - in) * 300;
    if (in <= 0) continue;
    u32 rgba = player ? PlayerInk[who] : White;
    medalText(x, y, i, i == 0 ? Gold : rgba, 0.65f);
    print(x + 52, y, nameOf(who, shown.looks[who]), rgba, 0.6f);
    digits(t, shown.points[who], 1);
    print(x + 220 - widthOf(t, 0.6f), y, t, rgba, 0.6f);
  }
}
static NOINLINE void drawGame(void) { // one picture
  int humans = shown.joined, n = 0, who[4];
  f32 t = shown.clock * DT;
  detail = 1;
  viewNow = 0;
  views = 1;
  int ready = version == shown.version && shown.made > 1;
  if (!ready) {
    modes(CycleFill | NoDither, 0);
    colour(FillColour, 0x08510851);
    box(0, 0, WIDTH - 1, HEIGHT - 1);
    rdp(0x27000000, 0);
  } else if (shown.screen >= Loading && shown.screen <= Results && shown.arena) {
    n = 1;
    drawArena();
  } else if (shown.screen >= Loading && shown.screen <= Results) {
    haunt();
    for (int i = 0; i < 4; i++)
      if (seat >= 0 ? i == seat : humans >> i & 1) who[n++] = i;
    if (!n) who[n++] = 0;
    detail = n == 1 ? 1 : n == 2 ? 0.55f : 0.36f;
    views = n;
    for (viewNow = 0; viewNow < n; viewNow++) {
      int i = viewNow, half = n == 2;
      if (n == 1)
        drawPlayer(who[i], 0, 0, WIDTH, HEIGHT, 1);
      else
        drawPlayer(who[i], half || !(i & 1) ? 0 : 161, half ? i * 121 : i > 1 ? 121 : 0, half ? WIDTH : 159, 119, i == n - 1);
    }
    window(0, 0, WIDTH, HEIGHT);
    modes(CycleFill | NoDither, 0);
    colour(FillColour, 0x108d108d);
    if (n > 1) box(0, 119, WIDTH - 1, 120);
    if (n > 2) box(159, 0, 160, HEIGHT - 1);
    if (n == 3) box(161, 121, WIDTH - 1, HEIGHT - 1);
  } else {
    Camera c = lens(1.5f, 0, 0, WIDTH, HEIGHT);
    int ring = 9;
    if (shown.screen == Pick) {
      const Ring *r = rings + 9;
      aim(&c, more(more(r->c, r->a.z, 12.2f), r->a.y, 3.6f), more(r->c, r->a.y, 1.7f), r->a.y);
    } else if (shown.arena) {
      aim(&c, more(more(arenaMiddle, V(sine(t * 0.3f), 0, cosine(t * 0.3f)), 46), V(0, 1, 0), 26), arenaMiddle, V(0, 1, 0));
      ring = 3;
    } else if (shown.screen == Route) { // along the track
      static f32 far;
      if (shown.clock < 2 || shown.made < 30) far = 2;
      far += 0.16f;
      if (far > ringCount - 20) far = 2;
      ring = far;
      f32 f = far - ring;
      const Ring *a = rings + ring, *b = rings + ring + 9;
      V3 at_ = between(a->c, a[1].c, f), to = between(b->c, b[1].c, f);
      static V3 eye, look;
      V3 want = more(at_, V(0, 1, 0), 9 + 3 * sine(t * 0.5f));
      if (ring < 4) eye = want, look = to;
      eye = between(eye, want, 0.06f);
      look = between(look, to, 0.06f);
      aim(&c, eye, look, V(0, 1, 0));
    } else { // around the one who leads
      static int lead, held;
      if (--held < 0 || lead >= scene.count) held = 420, lead = scene.order[(shown.clock >> 8) % 3], eyes[0].ready = 0;
      Eye *e = eyes;
      follow(e, lead);
      V3 way = turned(e->ahead, e->up, 0.9f * sine(t * 0.37f) + (held & 256 ? 2.4f : 0));
      aim(&c, more(more(e->at, way, -13), e->up, 5), more(e->at, e->up, 1.5f), e->up);
      ring = scene.m[lead].ring;
#ifdef POSTER // for the picture on the cartridge: they come towards us
      const Marble *q = scene.m + scene.order[1];
      const Axes *r = &rings[q->ring].a;
      c.zoom = 1.3f;
      aim(&c, more(more(more(q->p, r->z, 4.6f), r->x, 0.6f), V(0, 1, 0), 1.5f), more(more(q->p, r->z, -3), V(0, 1, 0), 1.7f), V(0, 1, 0));
      ring = q->ring;
#endif
    }
    drawWorld(&c, ring, 1);
  }
  writing();
  switch (shown.screen) {
    case Title:
#ifdef POSTER
      drawLogo(18);
      break;
#endif
      drawLogo(44);
      if (shown.clock & 32) centred(WIDTH / 2, 172, "PRESS START", White, 0.72f);
      break;
    case Menu: {
      static const char *const names[] = {"GRAND TOUR", "QUICK RACE", "KNOCKOUT", "TIME TRIAL"},
                               *const words[] = {"FOUR RACES, ONE TROPHY", "ONE RACE ON ANY TRACK", "PUSH THEM OFF THE EDGE", "ALONE AGAINST THE CLOCK"};
      card(0, 56, WIDTH, 192, 0x10143090);
      drawLogo(10);
      drawChoices(names, shown.there == 1 ? 4 : 3, shown.row, shown.there == 1 ? 60 : 72, shown.there == 1 ? 32 : 38, 0.84f);
      centred(WIDTH / 2, 202, words[shown.row], White, 0.5f);
      break;
    }
    case Pick: {
      centred(WIDTH / 2, 12, "CHOOSE YOUR MARBLE", White, 0.58f);
      int row = 0;
      if (shown.joined && shown.chosen == shown.joined && shown.joined != shown.there) { // somebody is still missing
        char s[2] = {(char)('1' + (360 - shown.waits) / 60), 0};
        if (shown.waits < 360) centred(WIDTH / 2, 40, s, Gold, 1.2f);
      }
      for (int i = 0; i < 4; i++) {
        if (!(shown.there >> i & 1)) continue;
        f32 y = 190 + (row >> 1) * 20, x = shown.there & shown.there - 1 ? 86 + (row & 1) * 148 : WIDTH / 2;
        row++;
        int m = shown.cursor[i], chosen = shown.chosen >> i & 1;
        char s[24];
        if (!(shown.joined >> i & 1)) {
          __builtin_memcpy(s, "P1: PRESS A", 12);
          s[1] = '1' + i;
          centred(x, y, s, Soft, 0.45f);
          continue;
        }
        centred(x, y, MarbleName[m], PlayerInk[i], shown.there == 1 ? 0.9f : 0.5f);
        f32 px, py;
        if (!ready || !onScreen(more(scene.m[m].p, rings[9].a.y, 2.1f), &px, &py)) continue;
        centred(px, py - 24 + 2 * sine(t * 6), chosen ? "OK!" : PlayerName[i], chosen ? 0x90ff90ff : PlayerInk[i], 0.6f);
      }
      break;
    }
    case Route: {
      char s[16];
      int tour = shown.mode == Tour;
      card(0, 0, WIDTH, tour ? 124 : 46, 0x10143090);
      centred(WIDTH / 2, 8, tour ? CupName[shown.cup] : courseName(shown.wanted), Gold, 0.85f);
      if (tour)
        for (int i = 0; i < 4; i++) centred(WIDTH / 2, 42 + i * 19, tracks[legs[shown.cup][i]].name, White, 0.5f);
      f32 in = 4 * sine(t * 5);
      print(8 - in * 0.5f, 104, "<", Gold, 0.9f);
      print(290 + in * 0.5f, 104, ">", Gold, 0.9f);
      card(0, 190, WIDTH, 232, 0x10143090);
      if (shown.mode == Knock)
        print(16, 198, "THREE WINS", Soft, 0.5f);
      else if (shown.wanted < Surprise) {
        int cup = cups[shown.cup * 4 + shown.level];
        f32 e = print(16, 198, tour ? cup ? "BEST" : "FOUR RACES" : best[shown.wanted] ? "BEST" : "NO TIME YET", Soft, 0.5f);
        if (tour && cup) medalText(e + 10, 196, cup - 1, cup == 1 ? Gold : White, 0.6f);
        if (!tour && best[shown.wanted]) print(76, 198, timeText(s, best[shown.wanted]), White, 0.5f);
      }
      if (shown.mode != Trial) {
        print(190, 190, "+", Soft, 0.4f);
        print(190, 206, "-", Soft, 0.4f);
        print(210, 198, Levels[shown.level], shown.level > 2 ? 0xff7060ff : shown.level ? White : 0x90ff90ff, 0.55f);
      }
      break;
    }
    case Loading: centred(WIDTH / 2, 100, courseName(shown.course), White, 0.9f); break;
    case Drive:
      if (scene.phase == Counting && n == 1) {
        if (scene.left > 150) centred(WIDTH / 2, 60, shown.arena ? "KNOCKOUT" : courseName(shown.course), White, 0.9f);
        card(0, 214, WIDTH, 236, 0x10143090);
        centred(WIDTH / 2, 216, shown.arena ? "A JUMP    B ITEM    Z DASH" : "A JUMP    B ITEM    Z BOOST", White, 0.42f);
      }
      if (shown.paused) {
        static const char *const names[] = {"CONTINUE", "START AGAIN", "LEAVE"};
        card(60, 60, 260, 184, 0x101430d0);
        drawChoices(names, 3, shown.row, 72, 34, 0.75f);
      }
      break;
    case Results: drawResults(); break;
    case Standing: drawStanding(); break;
  }
  drawCurtain();
  if (shown.curtain && shown.next == Loading)
    writing(),
        centred(WIDTH / 2, 100, shown.mode == Tour ? tracks[legs[shown.cup][shown.leg & 3]].name : courseName(shown.wanted),
                withAlpha(RGB(255, 255, 255), size(shown.curtain) * 18), 0.9f);
}
