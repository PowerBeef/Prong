// ---- input: a controller word is Y and X in the low bytes and one bit per button ----
const Bits = {
  cRight: 16,
  cLeft: 17,
  cDown: 18,
  cUp: 19,
  r: 20,
  l: 21,
  right: 24,
  left: 25,
  down: 26,
  up: 27,
  start: 28,
  z: 29,
  b: 30,
  a: 31,
};
const ButtonNames = {
  a: 'A',
  b: 'B',
  z: 'Z',
  start: 'Start',
  l: 'L',
  r: 'R',
  cUp: 'C up',
  cDown: 'C down',
  cLeft: 'C left',
  cRight: 'C right',
  up: 'D-pad up',
  down: 'D-pad down',
  left: 'D-pad left',
  right: 'D-pad right',
};

// The real stick sits in an octagonal gate: about 85 straight, 69 on each axis along a diagonal.
function stickBits(x, y) {
  const m = Math.hypot(x, y);
  if (m < 0.08) return 0;
  const live = Math.min(1, (m - 0.08) / 0.87) / m;
  x *= live;
  y *= live;
  let u = Math.abs(x) * 85,
    v = Math.abs(y) * 85;
  const big = Math.max(u, v),
    small = Math.min(u, v),
    over = (69 * big + 16 * small) / 5865;
  if (over > 1) {
    u /= over;
    v /= over;
  }
  return ((Math.round(v) * Math.sign(y)) & 255) | (((Math.round(u) * Math.sign(x)) & 255) << 8);
}

const Pads = {
  touch: 0,
  keys: 0,
  ports: [],
  words: [0, 0, 0, 0],
  listeners: new Set(),
  // the browser's standard layout, laid over the console's controller
  standard: {
    a: ['b0'],
    b: ['b2'],
    z: ['b6'],
    r: ['b5'],
    l: ['b4'],
    start: ['b9'],
    cDown: ['b1', 'a3+'],
    cLeft: ['b3', 'a2-'],
    cUp: ['a3-'],
    cRight: ['b7', 'a2+'],
    up: ['b12'],
    down: ['b13'],
    left: ['b14'],
    right: ['b15'],
    x: ['a0'],
    y: ['a1'],
  },
  mapFor(pad) {
    return settings.pads[pad.id] || this.standard;
  },
  read(pad, source) {
    const n = +source.slice(1).replace(/[+-]$/, '');
    if (source[0] == 'b') return pad.buttons[n]?.value || +(pad.buttons[n]?.pressed || 0);
    const v = pad.axes[n] || 0;
    return source.endsWith('-') ? Math.max(0, -v) : source.endsWith('+') ? Math.max(0, v) : v;
  },
  word(pad) {
    const map = this.mapFor(pad);
    let w = 0;
    const get = name => (map[name] || []).reduce((m, s) => Math.max(m, this.read(pad, s)), 0);
    for (const name in Bits) if (get(name) > 0.45) w |= 1 << Bits[name];
    const axis = name =>
      (map[name] || []).reduce((v, s) => {
        const r = this.read(pad, s);
        return Math.abs(r) > Math.abs(v) ? r : v;
      }, 0);
    return (w | stickBits(axis('x'), -axis('y'))) >>> 0;
  },
  list() {
    return [...(navigator.getGamepads?.() || [])].filter(p => p && p.connected);
  },
  // controllers take players in the order in which they are first used; touch and keys are player 1
  poll() {
    const list = this.list();
    this.ports = this.ports.filter(i => list.some(p => p.index == i));
    for (const p of list)
      if (!this.ports.includes(p.index) && (p.buttons.some(b => b.pressed) || p.axes.some(a => Math.abs(a) > 0.6))) {
        this.ports.push(p.index);
        this.changed?.();
      }
    const words = [0, 0, 0, 0];
    words[0] = (this.touch | this.keys) >>> 0;
    this.ports.slice(0, 4).forEach((index, n) => {
      const w = this.word(list.find(p => p.index == index));
      words[n] = n ? w : (w & 0xffff ? (words[0] & 0xffff0000) | w : words[0] | w) >>> 0;
    });
    words.forEach((w, i) => {
      if (w != this.words[i]) {
        this.words[i] = w;
        this.send?.(i, w);
      }
    });
  },
  rumble(bits) {
    const list = this.list();
    let any = false;
    this.ports.slice(0, 4).forEach((index, n) => {
      const pad = list.find(p => p.index == index),
        motor = pad?.vibrationActuator;
      if (!motor?.playEffect) return;
      any ||= n == 0;
      if ((bits >> n) & 1) motor.playEffect('dual-rumble', { duration: 1000, strongMagnitude: 0.9, weakMagnitude: 0.6 }).catch(() => {});
      else motor.reset?.();
    });
    if (!any && settings.haptics && navigator.vibrate) navigator.vibrate(bits & 1 ? 800 : 0);
  },
  keyMap: {
    KeyX: 'a',
    KeyC: 'b',
    KeyZ: 'z',
    Enter: 'start',
    KeyA: 'l',
    KeyS: 'r',
    KeyI: 'cUp',
    KeyK: 'cDown',
    KeyJ: 'cLeft',
    KeyL: 'cRight',
    KeyT: 'up',
    KeyG: 'down',
    KeyF: 'left',
    KeyH: 'right',
  },
  held: new Set(),
  key(event, down) {
    if (event.target.closest?.('input,textarea,select') || event.metaKey || event.ctrlKey) return false;
    const c = event.code;
    if (!this.keyMap[c] && !c.startsWith('Arrow')) return false;
    down ? this.held.add(c) : this.held.delete(c);
    let w = 0;
    for (const k of this.held) if (this.keyMap[k]) w |= 1 << Bits[this.keyMap[k]];
    this.keys =
      (w | stickBits(this.held.has('ArrowRight') - this.held.has('ArrowLeft'), this.held.has('ArrowUp') - this.held.has('ArrowDown'))) >>>
      0;
    return true;
  },
};

// ---- the on-screen controller ----
// Positions are in units of the shorter screen side, measured from a corner. Fingers may slide
// from button to button, and one finger can hold A and B together by resting between them.
const arrow = d =>
  `<path d="${{ up: 'M50 11 61 27H39z', down: 'M50 89 39 73h22z', left: 'M11 50 27 39v22z', right: 'M89 50 73 61V39z' }[d]}"/>`;
class TouchController {
  constructor(root) {
    this.root = root;
    this.fingers = new Map();
    this.editing = false;
    this.parts = {};
    this.mode = 'tall';
    this.unit = 1;
    this.spots = {};
    this.base = {};
    root.innerHTML = `<svg class="trays"><polygon/><circle/></svg>
      <div class="t tab" data-p="l"><span>L</span></div><div class="t tab" data-p="r"><span>R</span></div>
      <div class="t gate" data-p="stick"><svg viewBox="0 0 100 100"><circle cx="50" cy="50" r="50"/>
      <polygon points="50,7 80.4,19.6 93,50 80.4,80.4 50,93 19.6,80.4 7,50 19.6,19.6"/></svg><i></i></div>
      <div class="t cross" data-p="pad"><svg viewBox="0 0 100 100">
      <path class="body"
        d="M37 2h26a6 6 0 0 1 6 6v23h23a6 6 0 0 1 6 6v26a6 6 0 0 1-6 6H69v23a6 6 0 0 1-6 6
          H37a6 6 0 0 1-6-6V69H8a6 6 0 0 1-6-6V37a6 6 0 0 1 6-6h23V8a6 6 0 0 1 6-6z"/>
      <g>${arrow('up') + arrow('down') + arrow('left') + arrow('right')}</g><circle cx="50" cy="50" r="10"/></svg></div>
      <div class="t dome z" data-p="z"><span>Z</span></div><div class="t dome b" data-p="b"><span>B</span></div><div class="t dome a" data-p="a">
      <span>A</span></div>
      <div class="t cees" data-p="c"><b class="cu"></b><b class="cd"></b><b class="cl"></b><b class="cr"></b><em>C</em></div>
      <div class="t start" data-p="start"><span>Start</span></div>`;
    for (const e of root.querySelectorAll('.t')) this.parts[e.dataset.p] = e;
    this.arrows = [...root.querySelectorAll('.cross g path')];
    for (const type of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel']) root.addEventListener(type, e => this[type](e));
    root.addEventListener('contextmenu', e => e.preventDefault());
    root.addEventListener('touchstart', e => e.preventDefault(), { passive: false });
  }
  place(plan) {
    // takes the positions from planLayout
    this.plan = plan;
    this.mode = plan.mode;
    this.unit = plan.u;
    this.spots = plan.spots;
    this.base = plan.base;
    this.root.style.setProperty('--u', plan.u + 'px');
    if (!this.spots.a) return;
    for (const [n, e] of Object.entries(this.parts)) {
      const s = this.spots[n];
      e.style.left = s.x - s.w / 2 + 'px';
      e.style.top = s.y - s.h / 2 + 'px';
      e.style.width = s.w + 'px';
      e.style.height = s.h + 'px';
      e.style.setProperty('--d', Math.min(s.w, s.h) + 'px');
    }
    const [area, ring] = this.root.querySelector('.trays').children,
      { a, b, z, c } = this.spots,
      far = (p, q) => Math.hypot(p.x - q.x, p.y - q.y),
      near = Math.max(far(a, b), far(a, z), far(b, z)) < 130 * plan.u; // moved apart by hand: no tray
    area.style.display = near ? '' : 'none';
    area.setAttribute('points', [z, b, a].map(s => s.x + ',' + s.y).join(' '));
    area.style.strokeWidth = a.w + 14 * plan.u;
    ring.setAttribute('cx', c.x);
    ring.setAttribute('cy', c.y);
    ring.setAttribute('r', c.w / 2 + 6 * plan.u);
  }
  at(e) {
    const box = this.root.getBoundingClientRect();
    return { x: e.clientX - box.left, y: e.clientY - box.top };
  }
  away(p, n) {
    const s = this.spots[n];
    if (s.w == s.h) return Math.hypot(p.x - s.x, p.y - s.y) - s.w / 2;
    return Math.hypot(Math.max(0, Math.abs(p.x - s.x) - s.w / 2), Math.max(0, Math.abs(p.y - s.y) - s.h / 2));
  } // distance to a control's edge
  // Which buttons does this point press? The nearest one wins; between A and B, both.
  hit(p) {
    const s = this.spots,
      u = this.unit,
      reach = 17 * u,
      d = n => this.away(p, n) + (n == 'start' ? 6 * u : 0);
    if (d('a') < 15 * u && d('b') < 15 * u && Math.abs(d('a') - d('b')) < 13 * u) return ['a', 'b'];
    const near = ['a', 'b', 'z', 'l', 'r', 'start', 'c', 'pad'].map(n => [d(n), n]).sort((q, r) => q[0] - r[0])[0];
    if (near[0] > reach) return [];
    if (near[1] != 'c' && near[1] != 'pad') return [near[1]];
    const c = s[near[1]],
      x = ((p.x - c.x) / c.w) * 2,
      y = ((p.y - c.y) / c.w) * 2;
    if (Math.hypot(x, y) < 0.16) return [];
    const names = near[1] == 'c' ? ['cRight', 'cLeft', 'cDown', 'cUp'] : ['right', 'left', 'down', 'up'],
      out = [],
      ax = Math.abs(x),
      ay = Math.abs(y);
    if (ax > ay * 0.45) out.push(x > 0 ? names[0] : names[1]);
    if (ay > ax * 0.45) out.push(y > 0 ? names[2] : names[3]);
    return out;
  }
  pointerdown(e) {
    e.preventDefault();
    try {
      this.root.setPointerCapture(e.pointerId);
    } catch {}
    const p = this.at(e);
    if (this.editing) {
      const near = Object.keys(this.parts)
        .map(n => [this.away(p, n), n])
        .sort((a, b) => a[0] - b[0])[0];
      if (near[0] < 20) {
        this.drag = near[1];
        this.dragFrom = { x: p.x - this.spots[near[1]].x, y: p.y - this.spots[near[1]].y };
        this.onpick?.(near[1]);
      }
      return;
    }
    const s = this.spots.stick,
      off = Math.hypot(p.x - s.x, p.y - s.y),
      onStick = off < s.w * 0.62,
      buttons = onStick ? [] : this.hit(p),
      deck = this.plan.deck,
      free =
        !buttons.length && p.x < this.root.clientWidth * 0.45 && p.y > (deck ? deck.y + 40 * this.unit : this.root.clientHeight * 0.25);
    if (![...this.fingers.values()].some(f => f.stick) && (onStick || (!settings.fixedStick && free))) {
      // the stick comes to the thumb
      const base = settings.fixedStick || off < s.w * 0.2 ? { x: s.x, y: s.y } : { x: p.x, y: p.y };
      this.fingers.set(e.pointerId, { stick: true, base, p });
      this.parts.stick.style.translate = `${base.x - s.x}px ${base.y - s.y}px`;
      this.parts.stick.classList.add('on');
    } else this.fingers.set(e.pointerId, { p, buttons });
    this.update(true);
  }
  pointermove(e) {
    const p = this.at(e);
    if (this.editing) {
      if (this.drag) this.move(this.drag, p.x - this.dragFrom.x, p.y - this.dragFrom.y);
      return;
    }
    const f = this.fingers.get(e.pointerId);
    if (!f) return;
    const last = e.getCoalescedEvents?.().at(-1);
    f.p = last ? this.at(last) : p;
    if (!f.stick) f.buttons = this.hit(f.p);
    this.update(true);
  }
  pointerup(e) {
    if (this.editing) {
      this.drag = null;
      return;
    }
    const f = this.fingers.get(e.pointerId);
    this.fingers.delete(e.pointerId);
    if (f?.stick) {
      this.parts.stick.style.translate = '';
      this.parts.stick.classList.remove('on');
    }
    this.update(false);
  }
  pointercancel(e) {
    this.pointerup(e);
  }
  release() {
    this.fingers.clear();
    this.parts.stick.style.translate = '';
    this.parts.stick.classList.remove('on');
    this.update(false);
  }
  update(feel) {
    let word = 0,
      nub = [0, 0];
    const down = new Set();
    for (const f of this.fingers.values()) {
      if (f.stick) {
        const r = (this.spots.stick?.w || 100) * 0.42;
        let x = (f.p.x - f.base.x) / r,
          y = (f.p.y - f.base.y) / r;
        const m = Math.hypot(x, y);
        if (m > 1) {
          x /= m;
          y /= m;
        }
        nub = [x, y];
        word |= stickBits(x, -y);
      } else
        for (const b of f.buttons) {
          word |= 1 << Bits[b];
          down.add(b);
        }
    }
    this.parts.stick.lastChild.style.translate = `${nub[0] * 34}% ${nub[1] * 34}%`;
    for (const n of ['a', 'b', 'z', 'l', 'r', 'start']) this.parts[n].classList.toggle('on', down.has(n));
    [
      ['cu', 'cUp'],
      ['cd', 'cDown'],
      ['cl', 'cLeft'],
      ['cr', 'cRight'],
    ].forEach(([c, n]) => this.parts.c.querySelector('.' + c).classList.toggle('on', down.has(n)));
    const dx = down.has('right') - down.has('left'),
      dy = down.has('down') - down.has('up');
    this.parts.pad.firstChild.style.transform = dx || dy ? `perspective(300px) rotateY(${dx * 13}deg) rotateX(${-dy * 13}deg)` : '';
    ['up', 'down', 'left', 'right'].forEach((n, i) => this.arrows[i].classList.toggle('on', down.has(n)));
    word >>>= 0;
    if (feel && settings.haptics && word & ~this.word & 0xffff0000) navigator.vibrate?.(8);
    this.word = word;
    Pads.touch = word;
    Pads.poll();
  }
  word = 0;
  // Changes made by hand are kept as offsets from the usual place, so they carry over between screens.
  custom(name) {
    return ((settings.layout[this.mode] ??= {})[name] ??= { dx: 0, dy: 0, k: 1 });
  }
  move(name, x, y) {
    const c = this.custom(name),
      b = this.base[name];
    c.dx = (x - b.x) / this.unit;
    c.dy = (y - b.y) / this.unit;
    this.onchange?.();
  }
  resize(name, factor) {
    const c = this.custom(name);
    c.k = Math.max(0.6, Math.min(1.7, c.k * factor));
    this.onchange?.();
  }
}
