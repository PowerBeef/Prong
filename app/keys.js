// ---- the keyboard: two players, and what a computer has keys for ----
// Keys go by their place, so the layout is the same on every keyboard. Settings only hold what someone has changed.
const Moves = { stickUp: 'Stick up', stickDown: 'Stick down', stickLeft: 'Stick left', stickRight: 'Stick right', half: 'Half stick' };
const Does = {
  menu: 'Menu',
  pause: 'Pause',
  fast: 'Fast forward, held',
  save: 'Save state',
  load: 'Load state',
  mute: 'Sound off',
  louder: 'Louder',
  quieter: 'Quieter',
};
const Keys = {
  // who, and what: "1 a" is the first player's A button, "do" is a shortcut
  usual: {
    '1 stickUp': 'ArrowUp',
    '1 stickDown': 'ArrowDown',
    '1 stickLeft': 'ArrowLeft',
    '1 stickRight': 'ArrowRight',
    '1 half': 'ShiftLeft',
    '1 a': 'KeyX',
    '1 b': 'KeyC',
    '1 z': 'KeyZ',
    '1 start': 'Enter',
    '1 l': 'KeyA',
    '1 r': 'KeyS',
    '1 cUp': 'KeyI',
    '1 cDown': 'KeyK',
    '1 cLeft': 'KeyJ',
    '1 cRight': 'KeyL',
    '1 up': 'KeyT',
    '1 down': 'KeyG',
    '1 left': 'KeyF',
    '1 right': 'KeyH',
    'do menu': 'Escape',
    'do pause': 'KeyP',
    'do fast': 'Tab',
    'do save': 'F2',
    'do load': 'F4',
    'do mute': 'KeyM',
    'do louder': 'Equal',
    'do quieter': 'Minus',
  },
  // these do the same as long as nobody gives them something else to do
  also: { NumpadAdd: 'do louder', NumpadSubtract: 'do quieter' },
  names: {
    ArrowUp: '↑',
    ArrowDown: '↓',
    ArrowLeft: '←',
    ArrowRight: '→',
    Escape: 'Esc',
    ShiftLeft: 'Left Shift',
    ShiftRight: 'Right Shift',
    ControlLeft: 'Left Ctrl',
    ControlRight: 'Right Ctrl',
    AltLeft: 'Left Alt',
    AltRight: 'Right Alt',
    CapsLock: 'Caps Lock',
    Minus: '−',
    Equal: '+',
    NumLock: 'Num Lock',
    NumpadEnter: 'Num Enter',
    NumpadAdd: 'Num +',
    NumpadSubtract: 'Num −',
    NumpadMultiply: 'Num ×',
    NumpadDivide: 'Num ÷',
    NumpadDecimal: 'Num .',
    BracketLeft: '[',
    BracketRight: ']',
    Backslash: '\\',
    Semicolon: ';',
    Quote: "'",
    Backquote: '`',
    Comma: ',',
    Period: '.',
    Slash: '/',
  },
  letters: {}, // what is printed on the keys of this keyboard, as far as the browser tells or a key press has shown
  held: new Set(),
  byCode: null,
  at(slot) {
    return settings.keys[slot] ?? this.usual[slot] ?? '';
  },
  slotsOf(who) {
    return Object.keys(who == 'do' ? Does : { ...Moves, ...ButtonNames }).map(what => `${who} ${what}`);
  },
  find(code) {
    if (!this.byCode) {
      this.byCode = { ...this.also };
      for (const slot of ['do', '1', '2'].flatMap(who => this.slotsOf(who))) if (this.at(slot)) this.byCode[this.at(slot)] = slot;
    }
    return this.byCode[code];
  },
  // A key does one thing: what it did before is left without one.
  set(slot, code) {
    for (const other of ['do', '1', '2'].flatMap(who => this.slotsOf(who)))
      if (code && other != slot && this.at(other) == code) settings.keys[other] = '';
    settings.keys[slot] = code;
    this.changed();
  },
  reset(who) {
    for (const slot of this.slotsOf(who)) delete settings.keys[slot];
    // a usual key that the other player or a shortcut has now stays there
    for (const slot of this.slotsOf(who))
      if (['do', '1', '2'].flatMap(w => this.slotsOf(w)).some(other => other != slot && this.at(slot) && this.at(other) == this.at(slot)))
        settings.keys[slot] = '';
    this.changed();
  },
  changed() {
    this.byCode = null;
    this.letGo();
    settings.save();
  },
  label(code) {
    if (!code) return 'None';
    const letter = this.letters[code];
    if (letter && letter != ' ') return letter == '=' ? '+' : letter == '-' ? '−' : letter;
    const [, plain] = /^(?:Key|Digit)(.)$/.exec(code) || [];
    return plain || this.names[code] || code.replace(/^Numpad(\d)$/, 'Num $1').replace(/([a-z])([A-Z])/g, '$1 $2');
  },
  learn(event) {
    if (event.key?.length == 1 && !event.shiftKey && !event.altKey && !event.ctrlKey && !event.metaKey && !/^Numpad/.test(event.code))
      this.letters[event.code] = event.key.toUpperCase();
  },
  press(code, down) {
    if (down) this.held.add(code);
    else if (!this.held.delete(code)) return;
    this.apply();
  },
  letGo() {
    if (!this.held.size) return;
    this.held.clear();
    this.apply();
  },
  apply() {
    const on = new Set([...this.held].map(code => this.find(code)));
    for (const [i, who] of ['1', '2'].entries()) {
      const is = what => on.has(`${who} ${what}`);
      let word = 0;
      for (const name in Bits) if (is(name)) word |= 1 << Bits[name];
      const far = is('half') ? 0.5 : 1;
      word |= stickBits((is('stickRight') - is('stickLeft')) * far, (is('stickUp') - is('stickDown')) * far);
      Pads.keys[i] = word >>> 0;
    }
    if (Pads.keys[1] && !Pads.second) {
      // the second half of the keyboard is plugged in when it is first used, as controllers are
      Pads.second = true;
      Pads.changed?.();
    }
    Pads.poll();
  },
};
navigator.keyboard
  ?.getLayoutMap?.()
  .then(map => {
    for (const [code, letter] of map) Keys.letters[code] = letter.toUpperCase();
  })
  .catch(() => {});
