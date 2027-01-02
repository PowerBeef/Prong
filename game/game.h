// How a game goes on: title, menus, races and what comes after them. Like the race itself this runs sixty times a second
// on every device that takes part, and nothing in here may depend on what is drawn.
#pragma once
enum { Title, Menu, Pick, Route, Loading, Drive, Results, Standing }; // what can be seen
enum { Tour, Single, Knock, Trial, Modes };
enum { Left = 1, Right = 2, Up = 4, Down = 8, Yes = 16, No = 32, Begin = 64 };
enum { Curtain = 14, Courses = Tracks + 1, Surprise = Tracks }; // the last course is a new one every time
typedef struct {
  u32 seed;
  u16 clock;            // fields since this screen began
  u16 version;          // counts the tracks that were made
  u8 screen, next;
  s8 curtain;           // 0: open. Closes up to Curtain, then opens again from -Curtain
  u8 made, course, world, wanted, rest; // how far the track is, which one it is, and which one comes when nobody has moved for a while
  u8 mode, row, level, cup, leg;
  u8 joined, chosen;    // one bit for each player
  u8 looks[Racers], cursor[4];
  u8 points[Racers], order[Racers], won[Racers];
  u8 paused, demo, there, arena;
  u16 held[4];
  u8 repeat[4];
  u16 waits;            // fields until the results come
} Game;
static Game game;

static const Piece disc[] = {P(8, 0, 0, 10, 0, 0, DiscP), {0}};
static const Piece *courseList(void) { return game.arena ? disc : game.course == Surprise ? surprise : tracks[game.course].list; }
static void makeCourse(int n, int arena) {
  game.course = n;
  game.arena = arena;
  game.version++;
  game.made = 0;
  race.phase = Ready;
  game.world = n;
  if (n == Surprise) invent(dice(&game.seed)), game.world = (dice(&game.seed) >> 9) % Tracks;
  trackBegin();
}
static void goTo(int screen) {
  if (game.curtain) return;
  game.next = screen;
  game.curtain = 1;
}
static void startRace(int humans) { raceStart(dice(&game.seed), game.level, game.looks, humans, game.mode == Trial && humans, game.arena); }
static void lineUp(void) { // all marbles next to each other, to be looked at
  raceStart(1, 0, (const u8[8]){0, 1, 2, 3, 4, 5, 6, 7}, 0, 0, game.arena);
  if (!game.arena)
    for (int i = 0; i < Racers; i++) setDown(race.m + i, 9, (3.5f - i) * 2.45f, 1);
}
static void spread(void) { // marbles that nobody has chosen go to the computer's players
  int used = 0, n = 0;
  for (int i = 0; i < 4; i++)
    if (game.joined >> i & 1) used |= 1 << (game.looks[i] = game.cursor[i]);
  for (int i = 0; i < Racers; i++)
    if (i > 3 || !(game.joined >> i & 1)) {
      while (used >> n & 1) n++;
      used |= 1 << (game.looks[i] = n);
    }
}
static void enter(int screen) { // the curtain is closed
  int was = game.screen;
  game.screen = screen;
  game.clock = 0;
  if (screen == Title) {
    game.joined = 0;
    game.demo = 1;
    for (int i = 0; i < Racers; i++) game.looks[i] = i;
#ifdef POSTER
    makeCourse(POSTER, 0);
#else
    makeCourse((dice(&game.seed) >> 8) % Tracks, 0);
#endif
  } else if (screen == Menu)
    game.chosen = 0;
  else if (screen == Pick) {
    game.chosen = 0;
    game.demo = 0;
    if (!game.joined)
      for (int i = 0; i < 4; i++) game.cursor[i] = i;
    game.joined = 0; // some may have left
    if (game.arena) makeCourse(game.course, 0);
  } else if (screen == Route) {
    game.wanted = game.mode == Tour ? legs[game.cup][0] : game.course;
    game.rest = 1;
    if (game.mode == Knock && game.wanted == Surprise) game.wanted = 0;
    if (game.wanted == Surprise && was == Results) makeCourse(Surprise, 0); // another one
  } else if (screen == Loading && was != Drive) { // after "start again" it is still there
    if (game.mode == Tour)
      makeCourse(legs[game.cup][game.leg], 0);
    else if (game.wanted != game.course || game.arena != (game.mode == Knock))
      makeCourse(game.wanted, game.mode == Knock);
  } else if (screen == Results) {
    static const u8 worth[Racers] = {10, 8, 6, 5, 4, 3, 2, 1};
    for (int i = 0; i < Racers; i++) {
      game.won[race.order[i]] = worth[i];
      if (game.mode == Tour) game.points[race.order[i]] += worth[i];
      if (game.mode == Knock && !i) game.points[race.order[0]]++;
    }
  } else if (screen == Standing)
    for (int i = 0; i < Racers; i++) { // the one with the most points first
      int k = i;
      for (; k && game.points[game.order[k - 1]] < game.points[i]; k--) game.order[k] = game.order[k - 1];
      game.order[k] = i;
    }
}
static int listenTo(const u32 *pads, int *each) { // what the players want, all of them together and each alone
  int all = 0;
  for (int i = 0; i < 4; i++) {
    u32 p = pads[i];
    int sx = (s8)(p >> 8), sy = (s8)p,
        now = (sx < -45 || p & 0x02000000 ? Left : 0) | (sx > 45 || p & 0x01000000 ? Right : 0) | (sy > 45 || p & 0x08000000 ? Up : 0) |
        (sy < -45 || p & 0x04000000 ? Down : 0) | (p & 0x80000000 ? Yes : 0) | (p & 0x40000000 ? No : 0) | (p & 0x10000000 ? Begin : 0);
    int fresh = now & ~game.held[i];
    if (now & 15 && now == game.held[i]) {
      if (++game.repeat[i] > 26) fresh |= now & 15, game.repeat[i] = 19;
    } else
      game.repeat[i] = 0;
    game.held[i] = now;
    each[i] = game.curtain ? 0 : fresh;
    all |= each[i];
  }
  return all;
}
static void choose(u8 *what, int step, int count) {
  if (!step) return;
  *what = (*what + step + count) % count;
  tell(Select, 0, V(0, 0, 0), 1);
}
static int watching(void) { // is anybody still playing?
  for (int i = 0; i < 4; i++)
    if (game.joined >> i & 1 && !race.m[i].done) return 1;
  return 0;
}
static NOINLINE void gameStep(const u32 *pads) {
  int each[4], all = listenTo(pads, each), side = (all & Right ? 1 : 0) - (all & Left ? 1 : 0), down = (all & Down ? 1 : 0) - (all & Up ? 1 : 0);
  static const V3 here = {0, 0, 0};
  game.clock++;
  dice(&game.seed);
  if (game.curtain && ++game.curtain > Curtain) {
    enter(game.next);
    game.curtain = -Curtain;
  }
  if (game.curtain < 0 && game.made < 30) game.curtain = -Curtain; // stays closed until the track is there, and a moment longer for the one who draws it
  // the next track, a little at a time
  if (!game.made) {
    if (trackMake(courseList(), 60)) game.made = 1;
  } else if (game.made == 1) {
    placeFeatures(courseList());
    game.made = 2;
    if (game.screen == Title)
      startRace(0);
    else if (game.screen == Loading)
      startRace(game.joined);
    else if (game.screen != Drive)
      lineUp();
  } else if (game.made < 30)
    game.made++;

  switch (game.screen) {
    case Title:
      if (all & (Begin | Yes)) tell(Accept, 0, here, 1), goTo(Menu);
      if (race.doneCount > 5 || game.clock > 5400) goTo(Title);
      break;
    case Menu:
      if (game.there != 1) { // time trials are for one
        choose(&game.row, down, Trial);
      } else
        choose(&game.row, down, Modes);
      if (all & (Begin | Yes)) {
        tell(Accept, 0, here, 1);
        game.mode = game.row;
        goTo(Pick);
      } else if (all & No)
        tell(Cancel, 0, here, 1), goTo(Title);
      break;
    case Pick: {
      if (game.clock == 1) lineUp();
      for (int i = 0; i < 4; i++) {
        int k = each[i], bit = 1 << i;
        if (!(game.joined & bit)) {
          if (k || game.there == bit) { // the only controller is in from the start
            game.joined |= bit;
            for (int q = 0; q < 4; q++)
              if (q != i && game.joined >> q & 1 && game.cursor[q] == game.cursor[i]) game.cursor[i] = (game.cursor[i] + 1) % Racers, q = -1;
            if (k) tell(Accept, i, here, 1);
          }
          continue;
        }
        Marble *m = race.m + game.cursor[i];
        if (game.chosen & bit) {
          if (k & No) game.chosen &= ~bit, tell(Cancel, i, here, 1);
          continue;
        }
        int step = (k & Right ? 1 : 0) - (k & Left ? 1 : 0), taken;
        if (step) do {
            choose(game.cursor + i, step, Racers);
            taken = 0;
            for (int q = 0; q < 4; q++)
              if (q != i && game.joined >> q & 1 && game.cursor[q] == game.cursor[i]) taken = 1;
          } while (taken);
        if (k & (Yes | Begin))
          game.chosen |= bit, m->jump = 30, tell(Accept, i, m->p, 1);
        else if (k & No)
          tell(Cancel, 0, here, 1), goTo(Menu);
      }
      if (game.joined && game.chosen == game.joined && ++game.waits > (game.joined == (game.there & 15) ? 45 : 360)) { // there is time for the others to join
        spread();
        goTo(Route);
      } else if (game.chosen != game.joined)
        game.waits = 0;
      for (int i = 0; i < Racers; i++) { // they turn, and hop when they are chosen
        Marble *m = race.m + i;
        m->spin = V(0.3f, 1.6f, 0);
        turnMarble(m);
        m->h = 1;
        if (m->jump && m->jump < 99) {
          m->jump--;
          f32 t = m->jump / 30.0f;
          m->h = 1 + 14 * t * (1 - t);
        }
        V3 up;
        m->p = surfaceAt(rings[9].c, &rings[9].a, rings[9].k, m->u, &up);
        m->p = more(more(m->p, up, m->h), rings[9].a.z, 0.5f);
      }
      break;
    }
    case Route:
      if (game.mode == Tour)
        choose(&game.cup, side, 2), game.wanted = legs[game.cup][0];
      else
        choose(&game.wanted, side, game.mode == Knock ? Tracks : Courses);
      choose(&game.level, -down, 4);
      if (side) game.rest = 24;
      if (game.rest && !--game.rest && (game.course != game.wanted || game.arena != (game.mode == Knock)) && game.made >= 30)
        makeCourse(game.wanted, game.mode == Knock);
      if (all & (Begin | Yes)) {
        tell(Accept, 0, here, 1);
        game.leg = 0;
        for (int i = 0; i < Racers; i++) game.points[i] = 0;
        goTo(Loading);
      } else if (all & No)
        tell(Cancel, 0, here, 1), goTo(Pick);
      break;
    case Loading:
      if (game.clock == 1 && game.made >= 30) startRace(game.joined);
      if (game.made >= 30 && !game.curtain) game.screen = Drive, game.clock = 0, game.waits = 0;
      break;
    case Drive: {
      if (all & Begin)
        game.paused = !game.paused, game.row = 0, tell(Select, 0, here, 1);
      else if (game.paused) {
        choose(&game.row, down, 3);
        if (all & Yes) {
          tell(Accept, 0, here, 1);
          game.paused = 0;
          if (game.row == 1) goTo(Loading);
          if (game.row == 2) goTo(Menu);
        } else if (all & No)
          game.paused = 0;
      }
      int left = 0;
      for (int i = 0; i < 4; i++)
        if (game.joined >> i & 1 && !race.m[i].done) left++;
      if (((!left && !game.arena && race.phase == Racing) || race.phase == Over) && !game.paused) {
        if (++game.waits > (game.arena ? 200 : 300) || (game.waits > 60 && all & (Yes | Begin))) goTo(Results);
      }
      break;
    }
    case Results:
      if (all & (Yes | Begin)) {
        tell(Accept, 0, here, 1);
        if (game.mode == Tour) {
          if (++game.leg < 4)
            goTo(Loading);
          else
            goTo(Standing);
        } else if (game.mode == Knock)
          goTo(game.points[race.order[0]] > 2 ? Standing : Loading); // three rounds have to be won
        else
          goTo(Route);
      }
      break;
    case Standing:
      if (game.clock > 90 && all & (Yes | Begin)) goTo(Title);
      break;
  }
  if (game.made > 1 && !game.paused &&
      (game.screen == Title || game.screen == Menu || game.screen == Drive || game.screen == Results || (game.screen == Loading && game.curtain < 0)))
    for (int n = game.screen == Drive && game.arena && !watching() ? 3 : 1; n; n--) raceStep(pads); // quickly to the end when only the computer is left
}
