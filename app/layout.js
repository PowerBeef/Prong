// Where the picture and every control go. Sizes are in units (u) of a 320-unit-wide phone, so buttons keep
// about the same physical size everywhere; what adapts is the arrangement:
//   tall  - upright phones: picture on top, controls stacked on a deck below it
//   wide  - unfolded foldables and small tablets: the same deck with the groups side by side
//   sides - on its side: controls beside the picture, off it wherever the screen is wide enough
//   none  - a controller or a keyboard is in use: only the picture, and on a computer (full) a button for full screen
const DeckTall = 326,
  DeckWide = 188,
  MaxUnit = 1.34;
function planLayout({ w, h, inset = {}, cut = 'none', ratio = 4 / 3, pads = true, size = 1, custom = {}, full = false }) {
  const { top = 0, right = 0, bottom = 0, left = 0 } = inset,
    s = {};
  let mode,
    u,
    picture,
    deck = null,
    over = false;
  const put = (n, x, y, pw, ph = pw) => {
    s[n] = { x, y, w: pw, h: ph };
  };
  const upright = h > w * 0.8 && (h > w || w >= 560);
  if (!pads) {
    // a controller is in use: all the room is for the picture
    const room = h - top - (upright ? bottom : 0),
      pw = Math.min(w, (upright ? room : h) * ratio),
      ph = pw / ratio,
      x = (w - pw) / 2,
      y = upright ? top + Math.max(0, room - ph) * 0.38 : (h - ph) / 2;
    picture = { x, y, w: pw, h: ph };
    u = 1.1;
    mode = 'none';
    if (upright && h - y - ph > 76) {
      const apart = full ? 64 : 32;
      put('menu', w / 2 - apart, y + ph + 40, 52, 40);
      put('fast', w / 2 + (full ? 0 : 32), y + ph + 40, 52, 40);
      if (full) put('full', w / 2 + 64, y + ph + 40, 52, 40);
    } else {
      const at = Math.max(12, left + 6, x / 2 - 24),
        to = Math.max(12, right + 6, x / 2 - 24);
      over = x < 68;
      put('menu', at + 24, Math.max(14, top + 6) + 20, 48, 40);
      put('fast', w - to - 24, Math.max(14, top + 6) + 20, 48, 40);
      if (full) put('full', over ? w - to - 80 : w - to - 24, Math.max(14, top + 6) + (over ? 20 : 68), 48, 40);
    }
    return { mode, u, over, picture, deck, spots: s, base: s };
  }
  if (upright) {
    const full = { w, h: w / ratio },
      low = Math.max(bottom, 6),
      free = k => h - top - low - full.h * k;
    // Narrow or short: the deck gets its due by taking a little from the picture.
    const fit = (units, across, wanted) => {
      const most = Math.min(w / across, MaxUnit);
      let k = 1;
      while (k > 0.7 && Math.min(most, free(k) / units) < Math.min(most, wanted)) k -= 0.02;
      return { k, u: Math.max(0.6, Math.min(most, free(k) / units)) };
    };
    const tall = fit(DeckTall, 320, 0.98),
      wide = w >= 560 ? fit(DeckWide, 604, 1.2) : null;
    mode = wide && (tall.k < 0.98 || tall.u < 1.12) ? 'wide' : 'tall';
    const f = mode == 'wide' ? wide : tall;
    u = f.u;
    const units = mode == 'wide' ? DeckWide : DeckTall,
      spare = Math.max(0, free(f.k) - units * u),
      a = Math.min(spare * 0.24, 16 * u),
      b = mode == 'tall' ? Math.min(spare * 0.3, 22 * u) : 0,
      c = Math.min(spare * 0.26, 26 * u);
    deck = { h: units * u + a + b + c + low };
    deck.y = h - deck.h;
    const y = v => deck.y + v * u,
      L = v => v * u,
      R = v => w - v * u,
      side = Math.min(26 * u, Math.max(0, w - (mode == 'wide' ? 604 : 320) * u) * 0.12);
    const pw = full.w * f.k,
      ph = pw / ratio;
    const air = Math.max(0, deck.y - top - ph);
    picture = { x: (w - pw) / 2, y: top + (air < 28 ? air : air / 2), w: pw, h: ph };
    const tab = 96 * u;
    put('l', tab / 2, y(17), tab, 34 * u);
    put('r', w - tab / 2, y(17), tab, 34 * u);
    put('menu', w / 2 - 27 * u, y(24), 46 * u, 32 * u);
    put('fast', w / 2 + 27 * u, y(24), 46 * u, 32 * u);
    if (mode == 'tall') {
      put('stick', side + L(76), y(113) + a, 110 * u);
      put('pad', side + L(76), y(255) + a + b, 118 * u);
      put('z', -side + R(63), y(82) + a, 56 * u);
      put('b', -side + R(121), y(128) + a, 56 * u);
      put('a', -side + R(45), y(152) + a, 56 * u);
      put('c', -side + R(83), y(257) + a + b, 122 * u);
      put('start', (s.pad.x + 59 * u + s.c.x - 77 * u) / 2, y(192) + a + b * 0.5, 34 * u);
    } else {
      put('stick', side + L(76), y(112) + a, 108 * u);
      put('pad', side + L(210), y(112) + a, 116 * u);
      put('z', -side + R(63), y(76) + a, 54 * u);
      put('b', -side + R(121), y(121) + a, 54 * u);
      put('a', -side + R(45), y(145) + a, 54 * u);
      put('c', -side + R(222), y(114) + a, 122 * u);
      put('start', (s.pad.x + 58 * u + s.c.x - 61 * u) / 2, y(108) + a, 34 * u);
    }
  } else {
    mode = 'sides';
    const pw = Math.min(w, h * ratio),
      ph = pw / ratio,
      island = Math.max(left, right) > 55,
      notch = !island && Math.max(left, right) > 43;
    // The cutout only takes the middle of a short edge, so controls above and below it may go further out.
    const depth = v => (island ? Math.min(v, 50) : notch ? Math.min(v, 35) : v),
      half = island ? 66 : notch ? 106 : 44,
      near = 14;
    const margin = (edge, y0, y1) => {
      const v = edge == 'left' ? left : right;
      return (cut == edge || cut == 'both') && y1 > h / 2 - half && y0 < h / 2 + half ? Math.max(near, depth(v)) : near;
    };
    const topEdge = Math.max(12, top + 4),
      bottomEdge = h - Math.max(10, Math.min(bottom, 14)),
      room = bottomEdge - topEdge,
      need = 312;
    const lay = v => {
      // both groups at this size: rows first, then how far each reaches in from its edge
      const g = Math.min(room, need * v * 1.22),
        y0 = bottomEdge - g,
        pill = 36 * v,
        sl = Math.max(0, g - pill - 104 * v - 118 * v),
        sr = Math.max(0, g - pill - 250 * v),
        out = {};
      out.top = y0 + pill / 2;
      out.stick = y0 + pill + sl * 0.46 + 52 * v;
      out.pad = bottomEdge - 59 * v;
      out.tri = y0 + pill + sr * 0.5;
      out.c = bottomEdge - 61 * v;
      out.pill = pill;
      const span = (n, y, r) => [n, y - r, y + r];
      out.ml = { stick: margin(...span('left', out.stick, 52 * v)), pad: margin(...span('left', out.pad, 22 * v)), top: near };
      out.mr = {
        a: margin(...span('right', out.tri + 100 * v, 28 * v)),
        z: margin(...span('right', out.tri + 28 * v, 28 * v)),
        c: margin(...span('right', out.c, 21 * v)),
        top: near,
      };
      out.mr.tri = Math.max(out.mr.a, out.mr.z - 18 * v, near);
      out.left = Math.max(out.ml.stick + 104 * v, out.ml.pad + 118 * v, near + 128 * v);
      out.right = Math.max(out.mr.tri + 131 * v, out.mr.c + 122 * v, near + 128 * v);
      return out;
    };
    const most = Math.min(MaxUnit, room / need),
      gap = 6;
    let g;
    u = most;
    for (; u > 0.84; u -= 0.01) {
      g = lay(u);
      if (g.left + g.right + 2 * gap <= w - pw) break;
    }
    if (u <= 0.84 || most <= 0.84) {
      over = w - pw < 2 * 0.84 * 140;
      u = over ? Math.min(most, h > 600 ? 1.25 : 1) : most;
      g = lay(u);
      if (!over) over = g.left + g.right + 2 * gap > w - pw;
    }
    const x = over ? (w - pw) / 2 : Math.max(g.left + gap, Math.min(w - g.right - gap - pw, (w - pw) / 2));
    picture = { x, y: (h - ph) / 2, w: pw, h: ph };
    // Leftover width: groups move towards the middle of their column, so thumbs don't have to curl.
    const slackL = over ? 0 : Math.max(0, x - gap - g.left) * 0.4,
      slackR = over ? 0 : Math.max(0, w - x - pw - gap - g.right) * 0.4;
    const cl = Math.max(g.ml.stick + 52 * u, g.ml.pad + 59 * u) + slackL;
    put('stick', cl, g.stick, 104 * u);
    put('pad', Math.min(cl, Math.max(cl - 10 * u, g.ml.pad + 59 * u + slackL)), g.pad, 118 * u);
    put('l', near + slackL + 42 * u, g.top, 84 * u, g.pill);
    put('menu', near + slackL + 109 * u, g.top, 38 * u, g.pill);
    const er = w - slackR;
    put('r', er - near - 42 * u, g.top, 84 * u, g.pill);
    put('fast', er - near - 109 * u, g.top, 38 * u, g.pill);
    const t = er - g.mr.tri;
    put('z', t - 46 * u, g.tri + 28 * u, 56 * u);
    put('b', t - 104 * u, g.tri + 76 * u, 56 * u);
    put('a', t - 28 * u, g.tri + 100 * u, 56 * u);
    const cc = Math.min(er - g.mr.c - 61 * u, t - 60 * u);
    put('c', cc, g.c, 122 * u);
    const ys = (g.tri + 104 * u + g.c - 21 * u) / 2;
    put('start', Math.max(cc - 47 * u, over ? 0 : x + pw + gap + 21 * u), ys, 42 * u, 26 * u);
  }
  const base = {},
    scale = Math.max(0.7, Math.min(1.15, size));
  for (const [n, p] of Object.entries(s)) {
    base[n] = { ...p };
    if (n == 'menu' || n == 'fast') continue;
    const c = custom[n],
      k = (c?.k || 1) * (deck && (n == 'l' || n == 'r') ? 1 : scale);
    p.w *= k;
    p.h *= k;
    if (c) {
      p.x = Math.max(p.w / 2, Math.min(w - p.w / 2, p.x + c.dx * u));
      p.y = Math.max(p.h / 2, Math.min(h - p.h / 2, p.y + c.dy * u));
    }
  }
  return { mode, u, over, picture, deck, spots: s, base };
}
if (typeof module != 'undefined') module.exports = { planLayout };
