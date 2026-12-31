// ---- moving around in the library and the menus, with the arrow keys or a controller ----
// Where to go is a matter of where things are on the screen, so every page has it without doing anything for it.
const Steer = {
  pads: false, // whether a controller is there to be asked
  on: false, // whether someone moves around this way. What is chosen shows then, until the mouse moves
  last: null, // the cartridge that was opened last
  before: new Set(),
  rested: new Set(), // controllers whose stick has been in the middle. A throttle or a pedal may never be there
  next: 0,
  scope: () => ($('sheet').open ? $('sheet') : $('player').hidden ? $('library') : null),
  stops: scope =>
    [...scope.querySelectorAll('button,select,input:not([type=file]),textarea,summary')].filter(e => !e.disabled && e.checkVisibility()),
  light(on) {
    this.on = on;
    document.documentElement.classList.toggle('steer', on);
  },
  to(e) {
    if (!e) return;
    e.focus({ preventScroll: true });
    e.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  },
  first(scope) {
    if (scope == $('library')) return $('play');
    const stops = this.stops($('sheetBody'));
    return stops.find(e => e.matches('.list .accent')) || stops[0] || this.stops(scope)[0];
  },
  // The nearest one that way. Being off to the side counts more than being far.
  go(x, y) {
    const scope = this.scope(),
      stops = this.stops(scope),
      here = document.activeElement;
    this.light(true);
    if (!stops.includes(here)) return this.to(this.first(scope));
    const a = here.getBoundingClientRect(),
      foot = $('addGame').parentElement,
      // on phones it floats over the cartridges, but comes after them
      later = getComputedStyle(foot).position == 'fixed' && !foot.contains(here) ? foot : null,
      apart = (a0, a1, b0, b1) => Math.max(b0 - a1, a0 - b1), // below zero: that much of them is side by side
      far = e => {
        const b = e.getBoundingClientRect(),
          dx = (b.left + b.right - a.left - a.right) / 2,
          dy = (b.top + b.bottom - a.top - a.bottom) / 2,
          wide = apart(a.left, a.right, b.left, b.right),
          high = apart(a.top, a.bottom, b.top, b.bottom),
          [ahead, along, aside, off] = x ? [dx * x, wide, high, dy] : [dy * y, high, wide, dx];
        return ahead < 1 || along < -2 ? Infinity : along + Math.max(0, aside) * 4 + Math.abs(off) * 0.3 + (later?.contains(e) ? 1e5 : 0);
      };
    let best = null,
      least = Infinity;
    for (const e of stops) {
      const d = e == here ? Infinity : far(e);
      if (d < least - 1) [best, least] = [e, d]; // of two that are as near, the first
    }
    this.to(best);
  },
  // One step in a list or on a slider. False if there is nothing to turn.
  turn(e, by) {
    if (e?.type == 'range') {
      const v = +e.value;
      by > 0 ? e.stepUp() : e.stepDown();
      if (+e.value != v) e.dispatchEvent(new Event('input', { bubbles: true }));
    } else if (e?.tagName == 'SELECT') {
      const i = e.selectedIndex + by;
      if (i < 0 || i >= e.options.length) return true;
      e.selectedIndex = i;
      e.dispatchEvent(new Event('change', { bubbles: true }));
    } else return false;
    return true;
  },
  // A page that draws itself again has new buttons. This remembers which one was chosen, and start() finds it.
  place(body) {
    const e = document.activeElement;
    if (!body.contains(e)) return true;
    return { id: e.id, data: JSON.stringify(e.dataset), at: this.stops(body).indexOf(e) };
  },
  start(again) {
    if (!this.on) return;
    if (!again) return this.to(this.first($('sheet')));
    if (again === true) return;
    const stops = this.stops($('sheetBody')),
      same = stops.find(e => (again.id ? e.id == again.id : e.dataset.do && JSON.stringify(e.dataset) == again.data));
    this.to(same || stops[Math.min(again.at, stops.length - 1)]);
  },
  // Back in the library, whose buttons are new as well: on the cartridge that was opened last.
  home(list) {
    if (!this.on || this.scope() != $('library') || document.activeElement != document.body) return;
    this.to($('shelf').querySelector(`[data-i="${list.findIndex(g => g.id == this.last)}"]`) || $('play'));
  },
  // What a controller asks for. The layout is the one that it plays with. A button that no game uses opens the menu.
  asks(pad) {
    const map = Pads.mapFor(pad),
      down = name => (map[name] || []).some(s => Pads.read(pad, s) > 0.45),
      stick = name => (map[name] || []).reduce((v, s) => v + Pads.read(pad, s), 0),
      usual = pad.mapping == 'standard',
      // unless someone has given it to the game
      menu = (map.menu || (usual ? Pads.standard.menu : [])).filter(b => !Object.keys(map).some(n => n != 'menu' && map[n].includes?.(b))),
      asks = [];
    let [x, y] = [stick('x'), stick('y')];
    if (Math.hypot(x, y) < 0.4) this.rested.add(pad.index);
    else if (!this.rested.has(pad.index)) x = y = 0;
    if (down('up') || y < -0.6) asks.push('up');
    if (down('down') || y > 0.6) asks.push('down');
    if (down('left') || x < -0.6) asks.push('left');
    if (down('right') || x > 0.6) asks.push('right');
    if (down('a')) asks.push('ok');
    if (down('b') || (usual && pad.buttons[1]?.pressed)) asks.push('back');
    if (down('start')) asks.push('start');
    if (menu.some(b => Pads.read(pad, b) > 0.45)) asks.push('menu');
    return asks;
  },
  poll(now = performance.now()) {
    const asks = new Set(Pads.list().flatMap(p => this.asks(p))),
      fresh = [...asks].filter(a => !this.before.has(a)),
      ways = { up: [0, -1], down: [0, 1], left: [-1, 0], right: [1, 0] };
    this.before = asks;
    if (document.hidden || (!isPhone && !document.hasFocus()) || learning?.wants()) return;
    const way = Object.keys(ways).find(w => asks.has(w));
    if (!way) this.next = 0;
    else if (fresh.includes(way) || now > this.next) {
      this.next = now + (fresh.includes(way) ? 420 : 110);
      if (this.scope()) this.step(...ways[way]);
    }
    for (const a of fresh) if (!ways[a]) this.press(a);
  },
  step(x, y) {
    if (x && this.on && this.turn(document.activeElement, x)) return;
    this.go(x, y);
  },
  press(what) {
    const scope = this.scope();
    if (!scope) {
      if (what == 'menu' && !Player.busy && !touch.editing) {
        this.light(true);
        menu().catch(oops);
      }
      return;
    }
    const e = document.activeElement,
      inGame = !$('player').hidden;
    if (scope == $('sheet') && (what == 'back' || what == 'menu' || (what == 'start' && inGame))) return $('sheet').close();
    if (what != 'ok' && what != 'start') return;
    if (!this.on || !this.stops(scope).includes(e)) {
      this.light(true);
      return this.to(this.first(scope));
    }
    if (e.tagName == 'SELECT') {
      // a page can't open its list without a hand on a key or the mouse: go through what is in it
      if (e.selectedIndex == e.options.length - 1) e.selectedIndex = -1;
      this.turn(e, 1);
    } else e.click();
  },
};

addEventListener('keydown', e => {
  const scope = Steer.scope(),
    at = document.activeElement,
    [x, y] = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] }[e.code] || [0, 0];
  if (!scope || e.defaultPrevented || Keys.wanted || e.ctrlKey || e.altKey || e.metaKey || e.shiftKey) return;
  const writes = at?.matches('textarea,input:not([type=range],[type=checkbox])');
  if (x || y) {
    if (writes && (x || at.tagName == 'TEXTAREA')) return;
    if (x && at?.type == 'range') return Steer.light(true);
    e.preventDefault();
    if (!(x && at?.tagName == 'SELECT' && Steer.turn(at, x))) Steer.go(x, y);
  } else if (e.code == 'Enter' && at?.type == 'checkbox') at.click();
  else if (e.code == 'Enter' && at?.tagName == 'SELECT') {
    e.preventDefault();
    at.showPicker?.();
  } else if (scope == $('library') && !writes) {
    const page = scope.clientHeight * 0.85,
      by = { PageDown: page, PageUp: -page, Home: -1e6, End: 1e6 }[e.code];
    if (!by) return;
    e.preventDefault();
    scope.scrollBy({ top: by, behavior: matchMedia('(prefers-reduced-motion:reduce)').matches ? 'auto' : 'smooth' });
  }
});
for (const type of ['pointermove', 'pointerdown'])
  addEventListener(type, e => Steer.on && (type == 'pointerdown' || e.movementX || e.movementY) && Steer.light(false), {
    capture: true,
    passive: true,
  });
