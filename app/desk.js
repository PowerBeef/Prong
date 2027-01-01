// ---- what a computer adds: shortcuts, full screen, a pointer that gets out of the way, and the page of the keys ----
const canFull = !isPhone && !!document.fullscreenEnabled;
// Phones and tablets show the keys once one has been pressed: they can have a keyboard too.
const hasKeys = () => !isPhone || !!settings.seen.keyboard;
const savingKeys = () => `${Keys.label(Keys.at('do save'))} and ${Keys.label(Keys.at('do load'))}`;
const keysInShort = () => ['a', 'b', 'start'].map(b => `${ButtonNames[b]} is ${Keys.label(Keys.at('1 ' + b))}`).join(', ');
function tellKeys() {
  if (isPhone || settings.seen.keys || Pads.ports.length) return;
  settings.seen.keys = true;
  settings.save();
  toast(`The arrows move, ${keysInShort()}. ${Keys.label(Keys.at('do menu'))} opens the menu.`);
}

// What is held down, nobody holds any more: the window has lost the keyboard, or a sheet has it now.
function letGo() {
  Keys.letGo();
  if (letGo.fast) fast(false);
  letGo.fast = false;
}
addEventListener('blur', letGo);
document.addEventListener('visibilitychange', letGo);

const Shortcuts = {
  menu: () => menu(),
  async pause() {
    if (Net.playing) return toast('Pausing is off while you play together.');
    if (Player.held) return run();
    if (!Player.running) return;
    await pause();
    Player.held = true;
    $('hint').textContent = `Paused. ${Keys.at('do pause') ? `Press ${Keys.label(Keys.at('do pause'))} or click` : 'Click'} to go on.`;
    stir();
    showBar();
  },
  fast(down) {
    if (down && Player.speed > 1) return; // the button has it on already
    if (down || letGo.fast) fast(down);
    letGo.fast = down && Player.speed > 1;
  },
  async save() {
    if (Net.playing) return toast('Save states are off while you play together.');
    const wrong = await keep('quick');
    if (wrong.state) throw new Error(`This moment couldn't be stored${because(wrong.state)}.`);
    toast(`Saved. ${Keys.label(Keys.at('do load'))} brings you back here.`);
  },
  async load() {
    if (Net.playing) return toast('Save states are off while you play together.');
    const s = await momentOf(Player.game, 'quick');
    if (!s) return toast(`Nothing is saved yet. ${Keys.label(Keys.at('do save'))} does that.`);
    if (!opens(s)) throw new Error('That moment comes from another version of Prong.');
    await Engine.call('loadState', { data: s.data });
    toast(`Back at the moment from ${ago(s.time)}.`);
  },
  mute() {
    Sound.muted = !Sound.muted;
    Sound.volume();
    showBar();
    toast(Sound.muted ? 'Sound off.' : 'Sound on.');
  },
  louder: () => louder(0.1),
  quieter: () => louder(-0.1),
};
function louder(by) {
  settings.volume = Math.round(Math.min(1, Math.max(0, settings.volume + by)) * 20) / 20;
  Sound.muted = false;
  Sound.volume();
  settings.save();
  showBar();
  toast(settings.volume ? `Volume ${Math.round(settings.volume * 100)} %` : 'Sound off.');
}

// A key that a game uses may be Ctrl, Alt or the like itself. Otherwise those are for the browser and the system.
const forBrowser = e => ['ctrl', 'alt', 'meta'].some(m => e[m + 'Key'] && !/^(Control|Alt|Meta)/.test(e.code) && !modifier(m));
const modifier = m => ['Left', 'Right'].some(side => Keys.find({ ctrl: 'Control', alt: 'Alt', meta: 'Meta' }[m] + side));
addEventListener(
  'keydown',
  e => {
    if (!e.code) return;
    Keys.learn(e);
    if (!settings.seen.keyboard) {
      settings.seen.keyboard = true;
      settings.save();
    }
    if (Keys.wanted) {
      e.preventDefault();
      e.stopPropagation();
      if (!e.repeat) Keys.wanted(e);
      return;
    }
    // held down, the key that opens the menu would close it again
    if (e.code == 'Escape' && e.repeat) return e.preventDefault();
    if (e.key == 'Meta') return letGo(); // a Mac doesn't tell when keys go up while Cmd is held
    if ($('player').hidden || $('sheet').open || touch.editing || e.target.closest?.('input,textarea,select')) return;
    if (e.code == 'Enter' && e.altKey && canFull) {
      e.preventDefault();
      if (!e.repeat) fullScreen().catch(oops);
      return;
    }
    const slot = Keys.find(e.code);
    if (!slot || forBrowser(e)) return;
    e.preventDefault(); // Esc too: the same press would close the menu that it opens
    const [who, what] = slot.split(' ');
    if (who != 'do') {
      if (settings.seen.touch) touched(false);
      // what was pressed in a menu isn't meant for the game
      return e.repeat && !Keys.held.has(e.code) ? undefined : Keys.press(e.code, true);
    }
    if (e.repeat && !/louder|quieter/.test(what)) return;
    if (Player.busy && what != 'menu') return;
    Promise.resolve(Shortcuts[what](true)).catch(oops);
  },
  true
);
addEventListener('keyup', e => {
  Keys.press(e.code, false);
  if (Keys.find(e.code) == 'do fast') Shortcuts.fast(false);
});

// ---- full screen ----
// Esc leaves it, unless the browser lets a page keep that key. Then it opens the menu, and holding it leaves.
async function fullScreen() {
  if (document.fullscreenElement) return document.exitFullscreen();
  const page = document.documentElement;
  await page.requestFullscreen({ navigationUI: 'hide', keyboardLock: 'browser' }).catch(() => page.requestFullscreen());
  await navigator.keyboard?.lock?.(['Escape']).catch(() => {});
}
document.addEventListener('fullscreenchange', () => {
  if (!document.fullscreenElement) navigator.keyboard?.unlock?.();
  arrange();
  showBar();
});
$('player').addEventListener('dblclick', e => {
  if (canFull && $('player').classList.contains('docked') && !e.target.closest('#top')) fullScreen().catch(oops);
});

// ---- the bar under the game ----
// It has the buttons that phones have in the corners, and what a computer has room for. Pointing at one shows its key.
$('full').onclick = () => fullScreen().catch(oops);
$('hold').onclick = () => Shortcuts.pause().catch(oops);
$('save').onclick = () => Shortcuts.save().catch(oops);
$('mute').onclick = () => Shortcuts.mute();
$('loud').oninput = () => {
  settings.volume = +$('loud').value;
  Sound.muted = false;
  Sound.volume();
  settings.save();
  showBar();
};
// what keeps the focus would also get the keys that are meant for the game
$('top').addEventListener('click', e => e.target.closest('button')?.blur());
$('loud').onchange = $('loud').onpointerup = () => $('loud').blur();
function showBar() {
  const silent = Sound.muted || !settings.volume,
    full = !!document.fullscreenElement;
  $('player').classList.toggle('online', !!Net.playing);
  $('playing').textContent = Player.game?.name || '';
  $('hold').setAttribute('aria-pressed', !!Player.held);
  $('mute').setAttribute('aria-pressed', silent);
  $('full').setAttribute('aria-pressed', full);
  $('full').hidden = !canFull;
  $('loud').value = silent ? 0 : settings.volume;
  $('loud').style.setProperty('--at', $('loud').value);
  for (const [id, text, key] of [
    ['openMenu', 'Menu', 'menu'],
    ['hold', Player.held ? 'Go on' : 'Pause', 'pause'],
    ['fast', 'Fast forward', 'fast'],
    ['save', 'Save this moment', 'save'],
    ['mute', silent ? 'Sound on' : 'Sound off', 'mute'],
    ['full', full ? 'Leave full screen' : 'Full screen'],
  ]) {
    const b = $(id),
      tip = b.querySelector('.tip') || b.appendChild(Object.assign(document.createElement('span'), { className: 'tip' })),
      name = key ? Keys.at('do ' + key) && Keys.label(Keys.at('do ' + key)) : 'Alt + Enter';
    b.setAttribute('aria-label', text);
    tip.innerHTML = `${text}${name ? `<kbd>${esc(name)}</kbd>` : ''}`;
  }
}

// ---- the pointer, and the bar with it ----
let idle;
function stir() {
  const p = $('player');
  if (p.classList.contains('idle')) showBar();
  p.classList.remove('idle');
  clearTimeout(idle);
  if (!isPhone) idle = setTimeout(() => p.classList.toggle('idle', !Player.held), 2000);
}
$('player').addEventListener('pointermove', stir);
$('player').addEventListener(
  'pointerdown',
  e => {
    const onBar = e.target.closest('#top');
    stir();
    if (!isPhone && e.pointerType == 'touch' && !onBar) touched(true);
    if (Player.held && !onBar) run();
  },
  true
);
// A computer with a touch screen shows the touch controls once someone touches the game, until a key is pressed.
function touched(on) {
  if (!!settings.seen.touch == on || (on && Pads.ports.length)) return;
  settings.seen.touch = on;
  settings.save();
  showPads();
  arrange();
}

// ---- the library on a computer ----
// Wide windows have the last game on the left and the others on the right. The rest is up to the style sheet.
if (!isPhone) {
  document.documentElement.classList.add('desk');
  $('openSettings').before($('addGame').parentElement); // at the top right, and next to each other for the Tab key
  $('openSettings').title = 'Settings';
}
const dropHere = () => `<button class="drop" data-do="add"><svg viewBox="0 0 200 150" aria-hidden="true">
  <path d="M14 42C14 18 25 9 48 8 82 6.5 118 6.5 152 8c23 1 34 10 34 34v92c0 8-5 13-13 13H27c-8 0-13-5-13-13z"/>
  <rect x="33" y="26" width="134" height="100.5" rx="13"/><path d="M100 54v44M78 76h44"/></svg>
  <strong>Drop your cartridge files here</strong>
  <small>The files you made from your cartridges: .z64, .n64, .v64 or .zip. They stay on this computer.</small></button>`;
$('shelf').addEventListener('click', e => e.target.closest('.drop') && pick(addFiles));
function tellReady() {
  if (isPhone) return;
  const seat = p => {
    const n = Pads.ports.indexOf(p.index),
      name = `<b>${esc(Pads.nameOf(p))}</b>`;
    return n < 0 ? `<p><span>${name}: press a button on it</span></p>` : `<p class="on"><span>${name} is player ${n + 1}</span></p>`;
  };
  const list = Pads.list().map(seat).join('') || '<p><span>No controller yet. Connect one and press a button.</span></p>';
  const app = Launch.offer ? '<p><span>Works as an app, too</span><button class="text" data-do="install">Install Prong</button></p>' : '';
  $('ready').innerHTML =
    `<p class="on"><span>Keyboard ready</span><button class="text" data-do="keys">See and change the keys</button></p>${list}${app}`;
}
act($('ready'), { keys: () => keysSheet(null, '1', closeSheet), install: () => Launch.install() });
tellReady();
// Files over the window: it says that they can be let go here.
function dragged(on) {
  $('library').classList.toggle('dropping', on);
}
addEventListener('dragenter', e => [...(e.dataTransfer?.types || [])].includes('Files') && dragged(true));
addEventListener('dragleave', e => !e.relatedTarget && dragged(false)); // out of the window

// ---- see and change the keys ----
// The keys of a usual keyboard, row by row, with their width if it isn't 1. A number is a gap.
const Board = [
  ['Escape', 1, 'F1', 'F2', 'F3', 'F4', 0.5, 'F5', 'F6', 'F7', 'F8', 0.5, 'F9', 'F10', 'F11', 'F12'],
  ['Backquote', ...'1234567890'.split('').map(n => 'Digit' + n), 'Minus', 'Equal', ['Backspace', 2]],
  [['Tab', 1.5], ...'QWERTYUIOP'.split('').map(l => 'Key' + l), 'BracketLeft', 'BracketRight', ['Backslash', 1.5]],
  [['CapsLock', 1.75], ...'ASDFGHJKL'.split('').map(l => 'Key' + l), 'Semicolon', 'Quote', ['Enter', 2.25]],
  [['ShiftLeft', 2.25], ...'ZXCVBNM'.split('').map(l => 'Key' + l), 'Comma', 'Period', 'Slash', ['ShiftRight', 2.75]],
  [['ControlLeft', 1.5], ['AltLeft', 1.5], 1, ['Space', 7], 1, ['AltRight', 1.5], ['ControlRight', 1.5]],
];
// The arrows and the number pad: where each row starts, and its keys.
const Beside = [
  [15.4, 4, [1, 'ArrowUp']],
  [15.4, 5, ['ArrowLeft', 'ArrowDown', 'ArrowRight']],
  [18.8, 1, ['NumLock', 'NumpadDivide', 'NumpadMultiply', 'NumpadSubtract']],
  [18.8, 2, ['Numpad7', 'Numpad8', 'Numpad9', 'NumpadAdd']],
  [18.8, 3, ['Numpad4', 'Numpad5', 'Numpad6']],
  [18.8, 4, ['Numpad1', 'Numpad2', 'Numpad3', 'NumpadEnter']],
  [18.8, 5, [['Numpad0', 2], 'NumpadDecimal']],
];
// Short enough for a key. The colours are those of the console's buttons.
const OnKey = {
  a: ['A', '#2e76f0'],
  b: ['B', '#17a653'],
  start: ['Start', '#dc2f36'],
  cUp: ['C▲', '#f7bd12', 1],
  cDown: ['C▼', '#f7bd12', 1],
  cLeft: ['C◀', '#f7bd12', 1],
  cRight: ['C▶', '#f7bd12', 1],
  stickUp: ['▲', '#e3e7ea', 1],
  stickDown: ['▼', '#e3e7ea', 1],
  stickLeft: ['◀', '#e3e7ea', 1],
  stickRight: ['▶', '#e3e7ea', 1],
  half: ['Half', '#e3e7ea', 1],
  z: ['Z', '#7d868c'],
  l: ['L', '#7d868c'],
  r: ['R', '#7d868c'],
  up: ['+▲', '#59636b'],
  down: ['+▼', '#59636b'],
  left: ['+◀', '#59636b'],
  right: ['+▶', '#59636b'],
  menu: ['Menu', '#8f5fe0'],
  pause: ['Pause', '#8f5fe0'],
  fast: ['Fast', '#8f5fe0'],
  save: ['Save', '#8f5fe0'],
  load: ['Load', '#8f5fe0'],
  mute: ['Mute', '#8f5fe0'],
  louder: ['+', '#8f5fe0'],
  quieter: ['−', '#8f5fe0'],
};
function board(shown, active) {
  const S = 40,
    keys = [];
  const row = (x, y, list) => {
    for (const k of list) {
      const [code, w] = Array.isArray(k) ? k : [k, 1];
      if (typeof code == 'number') x += code;
      else {
        keys.push([code, x, y, w]);
        x += w;
      }
    }
  };
  Board.forEach((list, y) => row(0, y + (y ? 0.25 : 0), list));
  for (const [x, y, list] of Beside) row(x, y + 0.25, list);
  return `<svg class="board" viewBox="-2 -2 916 256" role="img" aria-label="The keyboard, with what each key does">${keys
    .map(([code, x, y, w]) => {
      const slot = Keys.find(code),
        [who, what] = slot?.split(' ') || [],
        [text, colour, dark] = OnKey[what] || [],
        mine = who == shown,
        width = w * S - 4,
        cx = x * S + width / 2,
        name = Keys.label(code).replace(/^(Left|Right|Num) /, '');
      const size = t => (t.length > 5 ? 9.5 : t.length > 3 ? 11 : 14);
      return `<g data-do="key" data-code="${code}" class="${mine ? 'mine' : slot ? 'other' : ''}${slot && slot == active ? ' on' : ''}">
        <rect x="${x * S}" y="${y * S}" width="${width}" height="36" rx="8" ${mine ? `style="fill:${colour}"` : ''}/>
        <text x="${cx}" y="${y * S + (slot ? 14 : 22.5)}" ${mine && dark ? 'class="dark"' : ''}
          font-size="${slot ? Math.min(10.5, size(name)) : size(name)}">${esc(name)}</text>
        ${slot ? `<text x="${cx}" y="${y * S + 28.5}" class="does${mine && dark ? ' dark' : ''}" font-size="${size(text) - 1}">${text}</text>` : ''}</g>`;
    })
    .join('')}</svg>`;
}
function keysSheet(back, who = '1', then = () => controlsSheet(back)) {
  const label = slot => {
    const what = slot.split(' ')[1];
    return Moves[what] || ButtonNames[what] || Does[what];
  };
  let active = null;
  const stop = () => {
    active = Keys.wanted = null;
  };
  const show = () => {
    const slots = Keys.slotsOf(who).filter(s => s != 'do menu'),
      at = $('sheetBody').scrollTop,
      none = who == '2' && slots.every(s => !Keys.at(s));
    const says = active
      ? `Press a key for <b>${label(active)}</b>. ${Keys.label('Escape')} leaves it as it is, Delete takes its key away.`
      : none
        ? 'Two can play on this keyboard. Choose a control below, then press the key for it. The next one follows by itself.'
        : 'Choose a control or a key, then press the new key for it.';
    sheet(
      'Keys',
      `<div class="tabs" role="tablist">${[
        ['1', 'Player 1'],
        ['2', 'Player 2'],
        ['do', 'Shortcuts'],
      ]
        .map(([id, name]) => `<button role="tab" data-do="who" data-id="${id}" aria-selected="${who == id}">${name}</button>`)
        .join('')}</div>
      ${board(who, active)}<p class="says">${says}</p>
      <div class="learn">${slots
        .map(
          s =>
            `<button data-do="pick" data-s="${s}" aria-pressed="${s == active}">${label(s)}<small>${esc(Keys.label(Keys.at(s)))}</small></button>`
        )
        .join('')}</div>
      ${who == 'do' ? '<p>Esc always opens the menu.' : ''}
      ${who == 'do' && canFull ? 'Alt and Enter, or a double click on the game, switch to full screen.' : ''}
      <p></p><div class="two"><button data-do="reset">${who == '2' ? 'Without keys' : 'The usual keys'}</button>
      <button class="accent" data-do="done">Done</button></div>`,
      body =>
        act(body, {
          who: b => {
            stop();
            who = b.dataset.id;
            show();
          },
          pick: b => want(b.dataset.s == active ? null : b.dataset.s),
          key: b => {
            if (active) return give(b.dataset.code);
            const slot = Keys.find(b.dataset.code);
            if (!slot || slot == 'do menu') return;
            who = slot.split(' ')[0];
            want(slot);
          },
          reset: () => {
            stop();
            Keys.reset(who);
            show();
          },
          done: () => {
            sheet.closed = null;
            stop();
            then();
          },
        }),
      () => {
        stop();
        back?.();
      }
    );
    $('sheet').classList.add('wide');
    $('sheetBody').scrollTop = at;
  };
  const want = slot => {
    active = slot;
    Keys.wanted = slot && (e => give(e.code));
    show();
  };
  const give = code => {
    const slot = active,
      list = Keys.slotsOf(who);
    if (code == 'Escape') return want(null);
    Keys.set(slot, code == 'Delete' ? '' : code);
    // someone who sets up a whole player goes from one to the next
    const next = list.slice(list.indexOf(slot) + 1).find(s => !Keys.at(s));
    want(who == '2' && code != 'Delete' && next ? next : null);
  };
  show();
}

// ---- when a computer can't run Prong, or not fast enough ----
function noGraphics(known) {
  // known: the browser has WebGPU, but gives no graphics card
  const ua = navigator.userAgent,
    safari = /Safari\//.test(ua) && !/Chrome\/|CriOS|FxiOS|Android/.test(ua);
  if (isPhone || isApple)
    return new Error(
      known
        ? "This browser doesn't hand out its graphics right now. Close other tabs, or close Prong and open it again."
        : isApple
          ? 'Prong needs iOS 26 or later, because it draws with WebGPU.'
          : 'Prong needs a browser with WebGPU, such as a current Chrome.'
    );
  const advice = known
    ? /Linux/.test(ua)
      ? `Prong draws with WebGPU, and this browser doesn't use this computer's graphics card for that. On Linux, Chrome only does so by itself with
        newer Intel and NVIDIA cards. With others, open chrome://flags, switch on "Unsafe WebGPU Support" and "Vulkan", and start Chrome again.`
      : `Prong draws with WebGPU, and this browser has no graphics card for that. Close other tabs first. If that doesn't help, look in the browser's
        settings, under System, whether it uses graphics acceleration, bring the graphics driver up to date, and start the browser again.`
    : !isSecureContext
      ? 'Prong draws with WebGPU, which browsers only allow on secure pages. Open it from an https address, or as a file on this computer.'
      : safari
        ? 'Prong draws with WebGPU, which Safari only has on macOS 26 and later. Update macOS, or open Prong in Chrome or Edge.'
        : 'Prong draws with WebGPU, which this browser does not have. A current Chrome or Edge has it.';
  return Object.assign(new Error("Prong can't draw here"), { advice: advice.replace(/\s+/g, ' ') });
}
// Windows gives browsers the chip that saves power, whatever a page asks for. If the game waits for that chip and not for
// the processor, a laptop may have a faster one. Said once, and always in the report.
const slowChip = `If this computer has two graphics chips, the browser may use the slower one. In the Windows settings, under System, Display and
  Graphics, add your browser and choose High performance. Then start the browser again.`;
function watchSpeed(m) {
  const waits = /Windows/.test(navigator.userAgent) && Player.speed == 1 && !document.hidden && m.fps < 45 && m.ms < 10 && m.hz > 45;
  watchSpeed.seconds = waits ? (watchSpeed.seconds || 0) + 1 : 0;
  if (watchSpeed.seconds < 12 || Player.slow) return;
  Player.slow = true;
  if (settings.seen.slow || $('sheet').open) return;
  settings.seen.slow = true;
  settings.save();
  toast("The graphics chip can't keep up. What may help is in Settings, under How Prong runs here.");
}
