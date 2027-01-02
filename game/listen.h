// What a race sounds like for those who sit at this screen.
#pragma once
static int seats = 1;       // one bit for each marble that is played at this screen
static u16 eventsHeard;
static u8 gemRow[4], gemClock[4];
static u8 shakes[4];        // for how many fields each controller rumbles still
static f32 heardFrom;       // left or right, of the last place that was asked about
static f32 nearness(V3 p, int who) { // 1 for what the players here do themselves
  f32 best = 0;
  heardFrom = 0;
  for (int i = 0; i < 4; i++)
    if (seats >> i & 1) {
      const Marble *m = race.m + i;
      V3 d = sub(p, m->p);
      f32 l = dot(d, d), k = who == i ? 1 : 0.8f / (1 + l * 0.003f);
      if (k > best) best = k, heardFrom = who == i ? 0 : limit(dot(d, rings[m->ring].a.x) / (root(l) + 12), -0.8f, 0.8f);
    }
  return best;
}
static Voice *noise(int patch, f32 note, f32 loud, f32 glide) {
  static Voice none;
  loud *= effectLoud;
  if (loud < 0.01f) return &none;
  Voice *v = strike(MusicVoices, EffectVoices, 100, patch, note, limit(loud, 0, 0.9f) * 0.5f, heardFrom, 0.12f);
  v->glide = glide;
  return v;
}
static void listen(int still) { // still: nothing moves now
  if ((u16)(race.eventCount - eventsHeard) > MaxEvents) eventsHeard = race.eventCount;
  for (int i = 0; i < 4; i++)
    if (gemClock[i] && !--gemClock[i]) gemRow[i] = 0;
  for (; eventsHeard != race.eventCount; eventsHeard++) {
    const Event *e = race.events + eventsHeard % MaxEvents;
    int who = e->who, own = who < 4 && seats >> who & 1;
    f32 k = nearness(e->p, who), q = e->power;
    static const u8 scale[8] = {0, 2, 4, 7, 9, 12, 14, 16};
    if (who < 4 && race.m[who].human) { // the same on every device
      int n = e->kind == Hit || e->kind == Shatter || e->kind == Caught ? 12
          : e->kind == Fell                                             ? 18
          : e->kind == Padded || e->kind == Boosted                     ? 8
          : e->kind == UsedComet || e->kind == UsedPulse                ? 24
          : (e->kind == Landed || e->kind == Clink) && q > 9            ? 5
                                                                        : 0;
      if (n > shakes[who]) shakes[who] = n;
    }
    switch (e->kind) {
      case Clink:
        noise(GlassHit, 84 + (race.m[who & 7].look & 7) * 1.5f, k * limit(q * 0.05f, 0.12f, 0.8f), 1);
        if (q > 12) noise(Thud, 46, k * 0.5f, 1);
        break;
      case Jumped: noise(Hop, 74, k * 0.35f, 1); break;
      case Landed: noise(Thud, 42, k * limit(q * 0.035f, 0.2f, 0.8f), 1); break;
      case GotGem:
        if (!own) k *= 0.4f;
        noise(Bell, 84 + (own ? scale[gemRow[who] & 7] : 0), k * 0.35f, 1);
        if (own && gemRow[who] < 7) gemRow[who]++;
        if (own) gemClock[who] = 50;
        break;
      case GotBox: noise(Shards, 96, k * 0.5f, 1); break;
      case GotItem:
        if (own) noise(Bell, 79, 0.35f, 1), noise(Bell, 86, 0.3f, 1);
        break;
      case Boosted: noise(Whoosh, 62, k * 0.5f, 1.002f); break;
      case Padded: noise(Zap, 72, k * 0.4f, 1.01f), noise(Whoosh, 66, k * 0.5f, 1); break;
      case Hit: noise(Thud, 44, k * 0.8f, 1), noise(GlassHit, 76, k * 0.4f, 1); break;
      case Shatter: noise(Shards, 93, k * 0.9f, 1), noise(GlassHit, 91, k * 0.5f, 1); break;
      case Fell: noise(Hop, 79, k * 0.4f, 0.985f); break;
      case Back: noise(Bell, 91, k * 0.3f, 1), noise(Whoosh, 72, k * 0.3f, 1); break;
      case UsedComet: noise(Whoosh, 50, k * 0.9f, 1.003f), noise(Crash, 48, k * 0.4f, 1); break;
      case UsedTitan:
        noise(Brass, 43, k * 0.5f, 1.003f)->fall = 0.985f;
        noise(Kick, 30, k * 0.7f, 1);
        break;
      case UsedPulse: noise(Kick, 40, k * 0.9f, 1), noise(Zap, 60, k * 0.5f, 0.995f); break;
      case UsedBubble: noise(Hop, 67, k * 0.6f, 1.004f); break;
      case UsedFrost: noise(Shards, 101, k * 0.4f, 1), noise(Bell, 88, k * 0.3f, 0.997f); break;
      case UsedSwap: noise(Zap, 79, k * 0.5f, 1.004f), noise(Zap, 67, k * 0.4f, 0.996f); break;
      case Caught: noise(Hop, 62, k * 0.7f, 1.002f); break;
      case Scrape: noise(Hat, 55, k * limit(q * 0.02f, 0.1f, 0.35f), 1); break;
      case Count: noise(Blip, 72, 0.7f, 1)->echo = 0.1f; break;
      case Go: noise(Bell, 84, 0.6f, 1), noise(Blip, 84, 0.8f, 1); break;
      case Finished:
        if (own) noise(Crash, 60, 0.4f, 1);
        noise(Bell, 91, k * 0.4f, 1);
        break;
      case Select: noise(Blip, 76, 0.3f, 1); break;
      case Accept: noise(Bell, 79, 0.35f, 1), noise(Bell, 86, 0.3f, 1); break;
      case Cancel: noise(Blip, 67, 0.4f, 1); break;
    }
  }
  // rolling, and the wind
  f32 roll = 0, wind = 0, fast = 0;
  int ice = 0;
  for (int i = 0; i < 4; i++)
    if (seats >> i & 1 && race.phase && !still) {
      const Marble *m = race.m + i;
      f32 v = length(m->v);
      if (v <= fast) continue;
      fast = v;
      ice = rings[m->ring].surface;
      roll = m->ground < 3 && !m->state ? limit(v * 0.006f, 0, 0.4f) * (ice == Ice ? 0.4f : ice == Rough ? 1.6f : 1) : 0;
      wind = m->boosting ? 0.34f : limit((v - 45) * 0.005f, 0, 0.16f);
    }
  for (int i = 0; i < 2; i++) {
    Voice *v = voices + MusicVoices + EffectVoices + i;
    if (!v->on && fast > 1) v = strike(MusicVoices + EffectVoices + i, 1, 101, Rumble, 40, 0, 0, 0);
    f32 loud = (i ? wind : roll) * effectLoud * 0.5f, note = (i ? 1.6f : ice == Ice ? 1.1f : 0.35f) + fast * (i ? 0.014f : 0.008f);
    v->left = v->right = mix(v->left, loud, 0.2f);
    v->loud = 1;
    v->step = mix(v->step, note, 0.2f);
  }
}
