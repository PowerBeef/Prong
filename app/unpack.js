// Unpacks what app/pack.py has packed with LZMA, which takes a quarter less room than gzip. In front of the data: the
// three numbers lc, lp and pb in one byte, and the length of what comes out.
function unpackTight(from) {
  const settings = from[0],
    lc = settings % 9,
    lp = Math.floor(settings / 9) % 5,
    pb = Math.floor(settings / 45),
    size = new DataView(from.buffer, from.byteOffset).getUint32(1),
    out = new Uint8Array(size),
    chances = count => new Uint16Array(count).fill(1024),
    literal = chances(0x300 << (lc + lp)),
    match = chances(192),
    rep = chances(12),
    rep0 = chances(12),
    rep1 = chances(12),
    rep2 = chances(12),
    rep0long = chances(192),
    slots = chances(256),
    special = chances(128),
    align = chances(16),
    lengths = [chances(514), chances(514)];
  let at = 10, // the first byte of the stream is always 0
    range = 0xffffffff,
    code = ((from[6] << 24) | (from[7] << 16) | (from[8] << 8) | from[9]) >>> 0;

  const bit = (p, i) => {
    const v = p[i],
      bound = (range >>> 11) * v;
    let b;
    if (code < bound) {
      range = bound;
      p[i] = v + ((2048 - v) >> 5);
      b = 0;
    } else {
      range -= bound;
      code -= bound;
      p[i] = v - (v >> 5);
      b = 1;
    }
    if (range < 0x1000000) {
      range = (range << 8) >>> 0;
      code = ((code << 8) | from[at++]) >>> 0;
    }
    return b;
  };
  const tree = (p, base, bits) => {
    let m = 1;
    for (let i = 0; i < bits; i++) m = (m << 1) | bit(p, base + m);
    return m - (1 << bits);
  };
  const backwards = (p, base, bits) => {
    let m = 1,
      v = 0;
    for (let i = 0; i < bits; i++) {
      const b = bit(p, base + m);
      m = (m << 1) | b;
      v |= b << i;
    }
    return v;
  };
  const lengthOf = (p, place) => {
    if (!bit(p, 0)) return 2 + tree(p, 2 + place * 8, 3);
    if (!bit(p, 1)) return 10 + tree(p, 130 + place * 8, 3);
    return 18 + tree(p, 258, 8);
  };

  let state = 0,
    done = 0,
    d0 = 0,
    d1 = 0,
    d2 = 0,
    d3 = 0;
  while (done < size) {
    const place = done & ((1 << pb) - 1),
      s = state * 16 + place;
    if (!bit(match, s)) {
      const before = done ? out[done - 1] : 0,
        base = 0x300 * (((done & ((1 << lp) - 1)) << lc) + (before >> (8 - lc)));
      let m = 1;
      if (state > 6) {
        let guess = out[done - d0 - 1];
        do {
          const g = (guess >> 7) & 1;
          guess <<= 1;
          const b = bit(literal, base + ((1 + g) << 8) + m);
          m = (m << 1) | b;
          if (g != b) break;
        } while (m < 256);
      }
      while (m < 256) m = (m << 1) | bit(literal, base + m);
      out[done++] = m;
      state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
      continue;
    }
    let length;
    if (!bit(rep, state)) {
      d3 = d2;
      d2 = d1;
      d1 = d0;
      length = lengthOf(lengths[0], place);
      state = state < 7 ? 7 : 10;
      const slot = tree(slots, Math.min(length - 2, 3) * 64, 6);
      if (slot < 4) d0 = slot;
      else {
        const bits = (slot >> 1) - 1;
        d0 = ((2 | (slot & 1)) << bits) >>> 0;
        if (slot < 14) d0 += backwards(special, d0 - slot, bits);
        else {
          let v = 0;
          for (let i = bits - 4; i--;) {
            range >>>= 1;
            const b = code >= range ? 1 : 0;
            if (b) code -= range;
            v = v * 2 + b;
            if (range < 0x1000000) {
              range = (range << 8) >>> 0;
              code = ((code << 8) | from[at++]) >>> 0;
            }
          }
          d0 += v * 16 + backwards(align, 0, 4);
        }
      }
    } else {
      if (!bit(rep0, state)) {
        if (!bit(rep0long, s)) {
          state = state < 7 ? 9 : 11;
          out[done] = out[done - d0 - 1];
          done++;
          continue;
        }
      } else {
        let d = d1;
        if (bit(rep1, state)) {
          d = d2;
          if (bit(rep2, state)) {
            d = d3;
            d3 = d2;
          }
          d2 = d1;
        }
        d1 = d0;
        d0 = d;
      }
      length = lengthOf(lengths[1], place);
      state = state < 7 ? 8 : 11;
    }
    if (d0 >= done || done + length > size) throw new Error('The packed data is damaged.');
    for (let from = done - d0 - 1, end = done + length; done < end;) out[done++] = out[from++];
  }
  return out;
}
if (typeof module != 'undefined') module.exports = { unpackTight };
