// Sound: instruments are calculated at the start, songs are short texts, and swirl.rsp adds the voices together.
#pragma once
enum {
  Rate = 32006,
  Block = 136,
  Blocks = 4,
  MusicVoices = 18,
  EffectVoices = 8,
  Voices = MusicVoices + EffectVoices + 2,
  SampleBytes = 640 << 10,
  EchoBlocks = 128
};

// ---- instruments ----
typedef struct { // how a sound is made
  u8 note, length, loop,
      half; // the key it is calculated in, its length in 40ths of a second, how many of these at its end go on for ever, and whether half as many samples will do
  u8 saw, pulse, sine, noise; // how much of each, 0 to 99
  u8 detune; // two more saws beside the first
  u8 ratio, depth, depthFall; // another wave that bends the sine: its pitch in quarters, how far, and how soon that is over
  u8 cut, cutEnd, cutFall, peak; // a filter that closes, in steps of 64 Hz
  u8 rise, fall; // how soon it is there (in 4 ms), and gone
  s8 slide; // starts that many keys higher
  u8 slideFall, high; // high: leaves out the low sounds
} Tone;
enum {
  Bass,
  Pluck,
  Keys,
  Bell,
  Strings,
  Lead,
  Brass,
  Organ,
  Kick,
  Snare,
  Hat,
  OpenHat,
  Clap,
  Tom,
  Crash,
  GlassHit,
  Rumble,
  Whoosh,
  Zap,
  Thud,
  Shards,
  Hop,
  Blip,
  Patches
};
static const Tone patches[Patches] = {
    [Bass] = {36, 20, 4, 1, 70, 50, 60, 0, 0, 0, 0, 0, 30, 7, 70, 45, 0, 14, 0, 0, 0},
    [Pluck] = {60, 18, 4, 0, 70, 40, 0, 0, 0, 0, 0, 0, 110, 14, 110, 35, 0, 42, 0, 0, 0},
    [Keys] = {60, 24, 4, 1, 0, 0, 99, 0, 0, 4, 13, 50, 0, 0, 0, 0, 0, 22, 0, 0, 0},
    [Bell] = {72, 24, 4, 0, 0, 0, 99, 0, 0, 14, 15, 60, 0, 0, 0, 0, 0, 26, 0, 0, 0},
    [Strings] = {60, 32, 20, 1, 80, 0, 0, 0, 1, 0, 0, 0, 34, 34, 0, 10, 40, 0, 0, 0, 0},
    [Lead] = {72, 20, 10, 0, 50, 60, 0, 0, 1, 0, 0, 0, 110, 70, 40, 20, 2, 0, 0, 0, 0},
    [Brass] = {60, 20, 10, 0, 90, 0, 0, 0, 1, 0, 0, 0, 74, 34, 60, 20, 6, 7, 0, 0, 0},
    [Organ] = {60, 12, 4, 1, 0, 0, 90, 0, 0, 8, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0},
    [Kick] = {36, 12, 0, 0, 0, 0, 99, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 90, 34, 170, 0},
    [Snare] = {55, 9, 0, 0, 0, 0, 50, 75, 0, 0, 0, 0, 0, 0, 0, 0, 0, 140, 9, 200, 15},
    [Hat] = {60, 3, 0, 0, 0, 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 250, 0, 0, 90},
    [OpenHat] = {60, 11, 0, 0, 0, 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 110, 0, 0, 90},
    [Clap] = {60, 9, 0, 0, 0, 0, 0, 90, 0, 0, 0, 0, 44, 30, 20, 55, 0, 150, 0, 0, 40},
    [Tom] = {45, 14, 0, 0, 0, 0, 99, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 80, 12, 70, 0},
    [Crash] = {60, 44, 0, 0, 0, 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 0, 0, 70},
    [GlassHit] = {96, 14, 0, 0, 0, 0, 90, 4, 0, 11, 22, 60, 0, 0, 0, 0, 0, 95, 0, 0, 0},
    [Rumble] = {40, 24, 20, 1, 0, 0, 0, 99, 0, 0, 0, 0, 14, 14, 0, 40, 0, 0, 0, 0, 0},
    [Whoosh] = {60, 26, 0, 1, 0, 0, 0, 99, 0, 0, 0, 0, 12, 50, 50, 40, 20, 40, 0, 0, 10},
    [Zap] = {72, 14, 0, 0, 50, 50, 0, 0, 0, 0, 0, 0, 90, 40, 60, 40, 0, 70, -19, 80, 0},
    [Thud] = {38, 8, 0, 0, 0, 0, 90, 30, 0, 0, 0, 0, 20, 6, 120, 0, 0, 170, 14, 250, 0},
    [Shards] = {98, 30, 0, 0, 0, 0, 70, 30, 0, 9, 40, 20, 0, 0, 0, 0, 0, 52, 0, 0, 60},
    [Hop] = {72, 16, 0, 1, 0, 20, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 70, -12, 90, 0},
    [Blip] = {84, 6, 0, 0, 0, 40, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 130, 0, 0, 0},
};
static s16 samples[SampleBytes / 2] ALIGNED;
static struct {
  s16 *data;
  u32 length, loop;
  f32 pitch, fall; // steps through the samples for a sound of 1 Hz, and what is left of its loudness after a block
} sounds[Patches];
static u32 samplesUsed;

static f32 pitchOf(f32 note) { // of a key, 69 is 440 Hz
  f32 f = 440;
  for (; note >= 75; note -= 12) f *= 2;
  for (; note < 63; note += 12) f *= 0.5f;
  note = (note - 69) * (0.69314718f / 12);
  return f * (1 + note * (1 + note * (0.5f + note * (0.16666667f + note * 0.0416667f))));
}
static inline f32 wave(f32 *at, f32 step) { // goes from 0 to 1 and starts again
  f32 v = *at + step;
  if (v >= 1) v -= 1;
  return *at = v;
}
static f32 softSaw(f32 v, f32 step) { // without the sharp edge that would sound wrong
  f32 y = 2 * v - 1;
  if (v < step)
    v = v / step - 1, y += v * v;
  else if (v > 1 - step)
    v = (v - 1) / step + 1, y -= v * v;
  return y;
}
static void bake(int n) { // calculates an instrument
  const Tone *p = patches + n;
  f32 rate = p->half ? Rate / 2 : Rate, each = rate / 40, hz = pitchOf(p->note), at[6] = {0, 0.37f, 0.71f, 0.5f, 0, 0}, low = 0, band = 0, before = 0;
  s32 loop = p->loop * (s32)each, length = p->length * (s32)each;
  if (loop) { // a whole number of waves has to fit into it
    f32 one = rate / loop * (p->ratio ? 4 : 1);
    hz = (f32)(s32)(hz / one + 0.5f) * one;
  }
  f32 amp = 1, depth = p->depth * 0.1f, slide = p->slide, open = 1, most = 1, second = 1 / rate;
  f32 fall = 1 - p->fall * 0.1f * second, depthFall = 1 - p->depthFall * 0.1f * second, slideFall = 1 - p->slideFall * 0.2f * second,
      openFall = 1 - p->cutFall * 0.1f * second;
  f32 step = hz * second, side = p->detune ? p->detune / (f32)loop : 0, rise = p->rise * 0.004f * rate;
  u32 seed = 12345 + n * 77;
  s16 *o = samples + samplesUsed;
  for (s32 i = 0; i < length; i++) {
    f32 s = step, v = 0;
    if (slide > 0.01f || slide < -0.01f) s *= 1 + slide * (0.0578f + slide * 0.00167f), slide *= slideFall;
    if (p->saw) {
      v += softSaw(wave(at, s), s) * p->saw;
      if (p->detune) v += (softSaw(wave(at + 1, s + side), s) + softSaw(wave(at + 2, s - side), s)) * p->saw * 0.7f;
    }
    if (p->pulse) {
      f32 a = wave(at + 3, s), b = a + 0.42f;
      v += (softSaw(a, s) - softSaw(b >= 1 ? b - 1 : b, s)) * p->pulse * 0.6f;
    }
    if (p->sine) v += sine((wave(at + 4, s) + (p->ratio ? sine(wave(at + 5, s * p->ratio * 0.25f) * 2 * PI) * depth * 0.159f : 0)) * 2 * PI) * p->sine;
    if (p->noise) v += (chance(&seed) * 2 - 1) * p->noise;
    if (p->cut) {
      f32 f = (p->cutEnd + (p->cut - p->cutEnd) * open) * (64 * PI) * second, q = 1.15f - p->peak * 0.01f;
      if (f > 1) f = 1;
      for (int k = 0; k < 2; k++) {
        low += f * band;
        band += f * (v - low - q * band);
      }
      v = low;
      open *= openFall;
    }
    if (p->high) {
      f32 k = before + (v - before) * (1 - p->high * 0.01f);
      v -= before;
      before = k;
    }
    v *= 50;
    if (!loop) {
      v *= amp;
      amp *= fall;
      if (i > length - 300) v *= (length - i) * (1 / 300.0f);
    }
    if (i < rise) v *= i / rise;
    if (size(v) > most) most = size(v);
    o[i] = limit(v, -32000, 32000);
    depth *= depthFall;
  }
  f32 k = 20000 / limit(most, 1, 32000);
  for (s32 i = 0; i < length; i++) o[i] = o[i] * k;
  if (loop && p->noise)
    for (s32 i = 0; i < 2000; i++) { // noise never comes round by itself: from the end over to what is before the loop
      f32 f = i / 2000.0f;
      o[length - 2000 + i] = o[length - 2000 + i] * (1 - f) + o[length - loop - 2000 + i] * f;
    }
  for (s32 i = 0; i < 560; i++) o[length + i] = loop ? o[length - loop + i] : 0; // the signal processor may read a little beyond the end
  sounds[n].data = o;
  sounds[n].length = length;
  sounds[n].loop = loop;
  sounds[n].pitch = (p->half ? 0.5f : 1) / hz;
  sounds[n].fall = loop ? 1 - p->fall * 0.1f * Block / Rate : 1;
  samplesUsed += length + 560 + 7 & ~7;
  store(o, (length + 560) * 2);
}

// ---- voices ----
typedef struct {
  const s16 *data;
  u32 at, part, length, loop;
  f32 step, glide; // samples for each of the speaker's, and what it is multiplied by after every block
  f32 left, right, echo, loud, fall; // loud goes down by itself
  s16 wasLeft, wasRight;
  u8 on, held, owner, age;
} Voice;
static Voice voices[Voices];
static u32 soundList[2][(Voices + 2) * Blocks * 8 + 8] ALIGNED;
static s16 speaker[3][Block * Blocks * 2] ALIGNED, echoes[EchoBlocks][Block * 2] ALIGNED;
static int echoAt, echoLength = 70, soundSide, speakerAt, soundMade;
static f32 musicLoud = 0.85f, effectLoud = 1;

static Voice *strike(int from, int count, int owner, int patch, f32 note, f32 loud, f32 pan, f32 echo) { // pan: -1 to 1
  Voice *v = voices + from;
  for (int i = 0; i < count; i++) { // a free one, or the one that is hardest to hear
    Voice *q = voices + from + i;
    if (!q->on) {
      v = q;
      break;
    }
    if ((q->left + q->right) * q->loud * (q->held ? 4 : 1) < (v->left + v->right) * v->loud * (v->held ? 4 : 1)) v = q;
  }
  *v = (Voice){.data = sounds[patch].data,
               .length = sounds[patch].length,
               .loop = sounds[patch].loop,
               .step = pitchOf(note) * sounds[patch].pitch,
               .glide = 1,
               .left = limit(1 - pan, 0, 1) * loud,
               .right = limit(1 + pan, 0, 1) * loud,
               .echo = echo * loud,
               .loud = 1,
               .fall = sounds[patch].fall,
               .on = 1,
               .held = 1,
               .owner = owner};
  if (!v->data) v->on = 0;
  return v;
}
static void release(Voice *v, int owner, f32 fall) { // fall: what is left after each block
  if (v->owner != owner || !v->held) return;
  v->held = 0;
  if (v->fall > fall) v->fall = fall;
}

// ---- songs ----
// A song is a tempo and some voices, each a text: notes c to b with + or -, and a length (4 is a quarter, a dot makes it half
// as long again, ^ adds another), r a rest, < > another octave, (ceg) together, [ ]3 again, $ where it starts again at the
// end; and for what follows: o octave, l length, v loudness, @ instrument, q how much of a note is heard, k other keys,
// p place from left to right, w echo. After % every letter is a drum.
typedef struct {
  u8 tempo, echo; // echo: its time in 48ths of a beat
  const char *const *part;
} Song;
enum { Channels = 8 };
typedef struct {
  const char *at, *again, *loops[4];
  Voice *voice[6];
  f32 wait, off;
  u8 left[4], depth, octave, length, loud, patch, gate, echo, drums, count;
  s8 key, pan;
} Channel;
static Channel channels[Channels];
static f32 tempo, hurry = 1;
static void play(const Song *s) {
  for (int i = 0; i < MusicVoices; i++) release(voices + i, voices[i].owner, 0.95f);
  __builtin_memset(channels, 0, sizeof channels);
  if (!s) return;
  for (int i = 0; i < Channels && s->part[i]; i++) channels[i] = (Channel){.at = s->part[i], .octave = 4, .length = 8, .loud = 10, .gate = 7};
  tempo = s->tempo * (48.0f * Block / 60 / Rate);
  echoLength = limit(s->echo / tempo, 8, EchoBlocks - 1);
}
static int number(const char **s, int otherwise) {
  int n = 0, any = 0;
  for (; **s >= '0' && **s <= '9'; ++*s) n = n * 10 + **s - '0', any = 1;
  return any ? n : otherwise;
}
static f32 lengthOf(const char **s, int usual) {
  f32 all = 0;
  for (;;) {
    f32 t = 192.0f / number(s, usual);
    all += t;
    while (**s == '.') all += t *= 0.5f, ++*s;
    if (**s != '^') return all;
    ++*s;
  }
}
static void readMusic(int who) { // up to the next note
  static const u8 keys[7] = {9, 11, 0, 2, 4, 5, 7};
  static const u8 level[] = {20, 15, 18, 13, 7, 11, 9, 13};
  Channel *c = channels + who;
  while (c->at && c->wait <= 0) {
    char k = *c->at;
    if (!k) {
#ifdef HOST
      if (readOne) return;
#endif
      c->at = c->again;
      continue;
    }
    c->at++;
    f32 loud = c->loud * c->loud * 0.0001f * musicLoud;
    if (c->drums && ((k >= 'a' && k <= 'z' && k != 'v') || (k >= 'A' && k <= 'Z') || k == '.')) {
      static const char names[] = "kshoctx";
      static const u8 key[] = {36, 55, 60, 60, 60, 45, 60}, level_[] = {26, 18, 6, 5, 7, 18, 12};
      for (int i = 0; i < 7; i++)
        if (k != '.' && names[i] == (k | 32))
          strike(0, MusicVoices, 99, i == 6 ? Clap : Kick + i - (i > 3) + (i == 4) * 3 - (i == 5) * 0, key[i], level_[i] * loud,
                 i == 2 || i == 3 ? 0.2f
                     : i == 5     ? -0.25f
                                  : 0,
                 i == 1 || i == 6 ? 0.2f : 0.03f);
      if (k >= 'A' && k <= 'Z') strike(0, MusicVoices, 99, Hat, 60, 6 * loud, 0.2f, 0); // a capital letter: with a hat
      c->wait += 192.0f / c->length;
      continue;
    }
    if (k == '(' || (k >= 'a' && k <= 'g') || k == 'r') {
      for (int i = 0; i < c->count; i++) release(c->voice[i], who + 1, 0.9f);
      c->count = 0;
      int notes[6], n = 0, octave = c->octave, many = k == '(';
      if (many) k = *c->at++;
      while (k && k != ')') {
        if (k == '<')
          octave--;
        else if (k == '>')
          octave++;
        else if (k >= 'a' && k <= 'g') {
          int key = keys[k - 'a'] + octave * 12 + 12 + c->key;
          while (*c->at == '+' || *c->at == '-') key += *c->at++ == '+' ? 1 : -1;
          if (n < 6) notes[n++] = key;
        }
        if (!many) break;
        k = *c->at++;
      }
      f32 t = lengthOf(&c->at, c->length);
#ifdef HOST
      for (int i = 0; i < n; i++) noteLog(who, notes[i], t, c->patch);
#endif
      for (int i = 0; i < n; i++)
        c->voice[c->count++] = strike(0, MusicVoices, who + 1, c->patch, notes[i], loud * level[c->patch & 7],
                                      c->pan * 0.25f + (many ? (i - (n - 1) * 0.5f) * 0.4f : 0), c->echo * 0.1f);
      c->off = t * (1 - c->gate * 0.125f);
      c->wait += t;
      continue;
    }
    switch (k) {
      case 'o': c->octave = number(&c->at, 4); break;
      case '<': c->octave--; break;
      case '>': c->octave++; break;
      case 'l': c->length = number(&c->at, 8); break;
      case 'v': c->loud = number(&c->at, 10); break;
      case '@': c->patch = number(&c->at, 0); break;
      case 'q': c->gate = number(&c->at, 7); break;
      case 'w': c->echo = number(&c->at, 0); break;
      case 'p': c->pan = number(&c->at, 4) - 4; break;
      case 'k': {
        int down = *c->at == '-';
        if (down) c->at++;
        c->key = number(&c->at, 0) * (down ? -1 : 1);
        break;
      }
      case '%': c->drums = 1; break;
      case '$': c->again = c->at; break;
      case '[':
        c->left[c->depth] = 0;
        c->loops[c->depth++] = c->at;
        break;
      case ']': {
        int n = number(&c->at, 2), d = c->depth - 1;
        if (++c->left[d] < n)
          c->at = c->loops[d];
        else
          c->depth--;
      }
    }
  }
}
static void soundStep(void) { // writes down what the signal processor has to add up for the time of the next picture
  u32 *o = soundList[soundSide ^= 1];
  s16 *to = speaker[speakerAt];
  for (int b = 0; b < Blocks; b++) {
    for (int i = 0; i < Channels; i++) {
      Channel *c = channels + i;
      if (!c->at) continue;
      c->wait -= tempo * hurry;
      if (c->wait <= c->off)
        for (int k = 0; k < c->count; k++) release(c->voice[k], i + 1, c->patch == Strings ? 0.985f : 0.94f);
      readMusic(i);
    }
    o[0] = 0x0a000000;
    o += 8;
    for (int i = 0; i < Voices; i++) {
      Voice *v = voices + i;
      if (!v->on) continue;
      if (v->age < 255) v->age++;
      s16 l = limit(v->left * v->loud, 0, 1) * 32767, r = limit(v->right * v->loud, 0, 1) * 32767;
      u32 step = limit(v->step, 0.01f, 3.9f) * 65536;
      if (v->data == sounds[Lead].data && v->age > 50) step += (s32)(step * 0.006f * sine((v->age - 50) * 0.155f)); // long notes begin to sing
      int n = v->at & 3, last = (v->part + step * Block >> 16) + n + 2;
      o[0] = 0x09000000 | ((last * 2 + 7 & ~7) - 1);
      o[1] = PHYS(v->data + (v->at & ~3));
      o[2] = n << 16 | v->part;
      o[3] = step;
      o[4] = v->wasLeft << 16 | v->wasRight;
      o[5] = (l - v->wasLeft) / 17 << 16 | ((r - v->wasRight) / 17 & 0xffff);
      o[6] = (s32)(limit(v->echo * v->loud, 0, 1) * 32767) << 16;
      o += 8;
      v->wasLeft = l;
      v->wasRight = r;
      u32 far = v->part + step * Block;
      v->at += far >> 16;
      v->part = far & 0xffff;
      while (v->loop && v->at >= v->length) v->at -= v->loop;
      if (v->at >= v->length || v->loud < 0.002f) v->on = 0;
      v->loud *= v->fall;
      v->step *= v->glide;
    }
    o[0] = 0x0b000000;
    o[1] = PHYS(to + b * Block * 2);
    o[2] = PHYS(echoes[echoAt]);
    o[3] = 15000 << 16 | 20000;
    o += 8;
    if (++echoAt >= echoLength) echoAt = 0;
  }
  o[0] = 0x0c000000;
  store(soundList[soundSide], (u8 *)(o + 2) - (u8 *)soundList[soundSide]);
}
#ifndef HOST
static void startSound(void) {
  AI(4) = 48681818 / Rate - 1;
  AI(5) = 15;
  AI(2) = 1;
  store(echoes, sizeof echoes);
  store(speaker, sizeof speaker);
}
static void soundTick(void) { // once for every picture of the television
  if (AI(3) & 0x80000000 || soundWaits || partBusy == 2) return; // enough is waiting to be heard
  if (soundMade) {
    AI(0) = PHYS(speaker[speakerAt]);
    AI(1) = sizeof speaker[0];
    speakerAt = (speakerAt + 1) % 3;
  }
  soundStep();
  if (replay <= 3) soundWaits = soundList[soundSide]; // what nobody hears does not have to be added up
  soundMade = 1;
  startPart();
}
#endif
