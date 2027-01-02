// A computer: the keyboard with its shortcuts and its second player, full screen, the pointer, N64-style controllers and
// what someone reads whose browser has no graphics.
const L = require('./lib.cjs');

let bad = 0;
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : JSON.stringify(seen));
};
const Window = { width: 1440, height: 900 };
const Windows = 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Safari/537.36';
const Linux = 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Safari/537.36';
const Safari = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.2 Safari/605.1.15';
const [A, B, Z, Start, L_, R_] = [31, 30, 29, 28, 21, 20].map(n => (1 << n) >>> 0);
const names = 'a b z start l r cUp cDown cLeft cRight up down left right'.split(' ');

(async () => {
  const server = await L.serve(L.light(), 8340);
  const browser = await L.launch();
  const open = async (context = {}, before) => {
    const c = await browser.newContext({ viewport: Window, ...context });
    const p = await c.newPage();
    p.on('pageerror', e => {
      bad++;
      console.log('PAGEERROR', String(e.stack || e).slice(0, 400));
    });
    if (before) await p.addInitScript(before);
    await p.goto('http://localhost:8340/');
    await p.waitForSelector('#play');
    p.play = async () => {
      await p.click('#play');
      await p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 90000 });
    };
    p.words = () => p.evaluate(() => Pads.words.map(w => w >>> 0));
    p.says = () => p.evaluate(() => $('toast').textContent);
    p.sheet = () => p.evaluate(() => ($('sheet').open ? $('sheet').innerText : ''));
    p.tapKey = async (key, ms = 60) => {
      await p.keyboard.down(key);
      await p.waitForTimeout(ms);
      await p.keyboard.up(key);
      await p.waitForTimeout(60);
    };
    return p;
  };

  // ---- playing with the keyboard ----
  let p = await open();
  await p.play();
  ok('the first game says which keys to use', /X.*C.*Enter.*Esc opens the menu/.test(await p.says()), await p.says());
  for (const [key, bit] of [['KeyX', A], ['KeyC', B], ['KeyZ', Z], ['Enter', Start], ['KeyA', L_], ['KeyS', R_]]) {
    await p.keyboard.down(key);
    const down = (await p.words())[0];
    await p.keyboard.up(key);
    ok(`${key} is held as long as it is down`, down == bit && !(await p.words())[0], down);
  }
  const stick = async () => ((await p.words())[0] << 24) >> 24;
  await p.keyboard.down('ArrowUp');
  const far = await stick();
  await p.keyboard.down('Shift');
  const half = await stick();
  await p.keyboard.up('Shift');
  ok('Shift pushes the stick half way', far == 85 && half > 35 && half < 50 && (await stick()) == 85, [far, half]);
  await p.evaluate(() => dispatchEvent(new Event('blur')));
  ok('nothing stays pressed when the window loses the keyboard', !(await p.words())[0], await p.words());
  await p.keyboard.up('ArrowUp');

  await p.keyboard.down('KeyX');
  await p.keyboard.down('Escape');
  await p.waitForTimeout(300);
  await p.keyboard.down('Escape'); // the same press, repeated
  await p.waitForTimeout(300);
  ok('Esc opens the menu, which stays, also while the key is held', /Back to the game/.test(await p.sheet()));
  ok('  the game waits, and has let go of its keys', !(await p.evaluate(() => Player.running)) && !(await p.words())[0]);
  await p.keyboard.up('Escape');
  await p.keyboard.up('KeyX');
  await p.tapKey('Escape');
  await p.waitForTimeout(300);
  ok('Esc closes it again, and the game goes on', !(await p.sheet()) && (await p.evaluate(() => Player.running)));

  await p.tapKey('KeyP');
  await p.waitForTimeout(200);
  const hint = await p.evaluate(() => [Player.running, $('hint').textContent]);
  ok('P pauses and says so', !hint[0] && hint[1] == 'Paused. Press P or click to go on.', hint);
  await p.tapKey('KeyP');
  ok('  and goes on', await p.evaluate(() => Player.running && !$('hint').textContent));
  await p.tapKey('KeyP');
  await p.waitForTimeout(200);
  await p.mouse.click(700, 500);
  ok('  as a click on the picture does', await p.evaluate(() => Player.running));

  await p.keyboard.down('Tab');
  await p.waitForTimeout(100);
  const quick = await p.evaluate(() => Player.speed);
  await p.keyboard.up('Tab');
  ok('Tab is fast forward while it is held', quick == 3 && (await p.evaluate(() => Player.speed)) == 1, quick);
  await p.click('#fast');
  await p.tapKey('Tab');
  await p.keyboard.press('Space');
  ok('  and leaves the button alone, which the space bar does not press', (await p.evaluate(() => Player.speed)) == 3);
  await p.click('#fast');

  await p.tapKey('F4');
  ok('F4 without a saved moment says so', /Nothing is saved yet. F2/.test(await p.says()), await p.says());
  await p.tapKey('F2');
  await p.waitForFunction(() => /^Saved/.test($('toast').textContent), null, { timeout: 20000 });
  const kept = await p.evaluate(async () => (await Store.get('states', 'swirlwind:quick')).time);
  await p.waitForTimeout(1500);
  await p.evaluate(() => {
    const call = Engine.call;
    Engine.call = function (t, m, x) {
      if (t == 'loadState') window.loaded = m.data.length ?? m.data.byteLength;
      return call.call(this, t, m, x);
    };
  });
  await p.tapKey('F4');
  await p.waitForFunction(() => /^Back at/.test($('toast').textContent), null, { timeout: 20000 });
  ok('F2 keeps the moment while the game runs, and F4 goes back to it', kept && (await p.evaluate(() => window.loaded > 1000 && Player.running)));
  await p.tapKey('Escape');
  await p.click('[data-do=states]');
  await p.waitForTimeout(300);
  ok('  it has its place among the save states', /F2 and F4/.test(await p.sheet()), await p.sheet());
  await p.click('#sheet button[value=close]');

  await p.tapKey('KeyM');
  const off = [await p.says(), await p.evaluate(() => Sound.muted)];
  await p.tapKey('KeyM');
  await p.tapKey('Minus');
  await p.tapKey('Minus');
  await p.tapKey('NumpadAdd');
  ok('M, + and − are for the sound', off.join() == 'Sound off.,true' && (await p.says()) == 'Volume 90 %' && !(await p.evaluate(() => Sound.muted)), [off, await p.says()]);

  // ---- full screen and the pointer ----
  const full = () => p.evaluate(() => !!document.fullscreenElement);
  await p.keyboard.down('Alt');
  await p.keyboard.press('Enter');
  await p.keyboard.up('Alt');
  await p.waitForTimeout(500);
  ok('Alt and Enter fill the screen, and are no Start', (await full()) && !(await p.words())[0]);
  await p.mouse.dblclick(720, 450);
  await p.waitForTimeout(500);
  ok('a double click leaves it', !(await full()));
  await p.click('#full');
  await p.waitForTimeout(500);
  ok('its button fills the screen', (await full()) && (await p.getAttribute('#full', 'aria-label')) == 'Leave full screen');
  await p.click('#full');
  await p.waitForTimeout(300);
  const seen = () => p.evaluate(() => [getComputedStyle($('player')).cursor, getComputedStyle($('bar')).opacity]);
  await p.mouse.move(600, 400);
  const awake = await seen();
  await p.waitForTimeout(2600);
  const asleep = await seen();
  await p.mouse.move(620, 420);
  await p.waitForTimeout(400);
  const again = await seen();
  ok('the pointer and the buttons go after two seconds, and come back', awake[0] == 'auto' && asleep.join() == 'none,0' && again.join() == 'auto,1', [awake, asleep, again]);

  // ---- changing keys, and a second player ----
  await p.tapKey('Escape');
  await p.click('[data-do=controls]');
  await p.click('#sheet [data-do=keys]');
  await p.click('[data-s="1 a"]');
  ok('the page of the keys asks for one', /Press a key for A/.test(await p.sheet()), await p.sheet());
  await p.keyboard.press('KeyS');
  await p.waitForTimeout(100);
  ok('  gives it, and takes it from where it was', (await p.evaluate(() => [Keys.at('1 a'), Keys.at('1 r'), Keys.find('KeyX')].join())) == 'KeyS,,');
  await p.click('[data-code=KeyC]');
  await p.keyboard.press('Escape');
  await p.waitForTimeout(100);
  ok('  Esc leaves a key as it is, and the page open', (await p.evaluate(() => Keys.at('1 b'))) == 'KeyC' && /Shortcuts/.test(await p.sheet()));
  await p.screenshot({ path: L.out + '/keys.png' });
  await p.click('[data-do=who][data-id="2"]');
  await p.click('[data-s="2 stickUp"]');
  const second = 'Numpad8 Numpad5 Numpad4 Numpad6 Numpad0 KeyB KeyN ShiftRight ControlRight Numpad7 Numpad9 KeyU KeyO KeyY Comma F5 F6 F7 F8'.split(' ');
  for (const key of second) await p.keyboard.press(key);
  const set = await p.evaluate(() => Keys.slotsOf('2').map(s => Keys.at(s)));
  ok('a second player is set up one key after the other', set.length == 19 && set.every(Boolean) && new Set(set).size == 19, set);
  await p.screenshot({ path: L.out + '/keys2.png' });
  await p.evaluate(() => {
    window.ports = [];
    const call = Engine.call;
    Engine.call = function (t, m, x) {
      if (t == 'ports') ports.push(m.value.join(''));
      return call.call(this, t, m, x);
    };
  });
  await p.click('#sheet button[value=close]');
  await p.waitForTimeout(300);
  const one = await p.evaluate(() => portKinds().join(''));
  await p.keyboard.down('ArrowUp');
  await p.keyboard.down('Numpad8');
  await p.keyboard.down('KeyB');
  const both = await p.words();
  for (const key of ['ArrowUp', 'Numpad8', 'KeyB']) await p.keyboard.up(key);
  ok('both play at once', both[0] == 85 && both[1] == A + 85, both);
  ok('  the second controller is plugged in when it is first used', one == '1000' && (await p.evaluate(() => ports.join())) == '1100', one);
  await p.reload();
  await p.waitForSelector('#play');
  ok('the keys are kept', (await p.evaluate(() => Keys.at('1 a') + Keys.at('2 stickUp'))) == 'KeySNumpad8');
  await p.evaluate(() => {
    Keys.reset('2');
    Keys.reset('1');
  });
  ok('  and the usual ones come back', (await p.evaluate(() => [Keys.at('1 a'), Keys.at('1 r'), Keys.at('2 a')].join())) == 'KeyX,KeyS,');

  // ---- a laptop with a touch screen, and one with a slow graphics chip ----
  const laptop = await open({ hasTouch: true, userAgent: Windows }, () => {
    // its mouse comes first, so it is no phone
    const match = matchMedia;
    window.matchMedia = q => (q == '(pointer:coarse)' ? { matches: false } : match(q));
  });
  await laptop.play();
  await laptop.mouse.move(700, 500);
  await laptop.tap('#hold');
  await laptop.waitForTimeout(200);
  const byFinger = await laptop.evaluate(() => [Player.running, $('player').classList.contains('docked')]);
  await laptop.tap('#hold');
  ok('a finger on the bar only presses its button', byFinger.join() == 'false,true' && (await laptop.evaluate(() => Player.running)), byFinger);
  const shown = () => laptop.evaluate(() => !$('player').classList.contains('pad'));
  const before = await shown();
  await laptop.touchscreen.tap(700, 400);
  await laptop.waitForTimeout(200);
  const touched = await shown();
  await laptop.tapKey('KeyX');
  ok('a finger on the game brings the touch controls, a key takes them away', !before && touched && !(await shown()), [before, touched]);
  const told = await laptop.evaluate(async () => {
    const slow = { fps: 30, ms: 4, hz: 60, sent: 0 };
    watchSpeed.seconds = 0;
    Player.slow = settings.seen.slow = false; // this one may really be slow
    for (let i = 0; i < 11; i++) watchSpeed(slow);
    const early = !!Player.slow;
    watchSpeed({ ...slow, fps: 60 });
    for (let i = 0; i < 12; i++) watchSpeed(slow);
    const says = $('toast').textContent;
    await leave();
    await reportSheet();
    return [early, says, $('sheet').innerText];
  });
  ok('a graphics chip that stays too slow is mentioned once', !told[0] && /How Prong runs here/.test(told[1]), told);
  ok('  with what helps in the report', /choose High performance/.test(told[2]));
  await laptop.context().close();

  // ---- the largest screen ----
  await p.setViewportSize({ width: 3840, height: 2160 });
  await p.play();
  await p.waitForTimeout(800);
  ok('a 4K screen gets every line', (await p.evaluate(() => arrange.last)) == '2880x2160', await p.evaluate(() => arrange.last));
  await p.context().close();

  // ---- Nintendo's controller for the Switch, as Chrome hands it over ----
  for (const [system, userAgent, numbers] of [
    ['Windows', Windows, { a: 1, b: 0, z: 6, start: 9, l: 4, r: 5, cUp: 2, cDown: 7, cLeft: 3, cRight: 8 }],
    ['Linux', Linux, { a: 0, b: 1, z: 8, start: 11, l: 6, r: 7, cUp: 10, cDown: 3, cLeft: 4, cRight: 2 }],
  ]) {
    p = await open({ userAgent });
    const right = await p.evaluate(
      ([numbers, linux, names]) => {
        const hat = k => (2 * k) / 7 - 1;
        const pad = (window.pad = {
          index: 0,
          id: 'N64 Controller (Vendor: 057e Product: 2019)',
          mapping: '',
          connected: true,
          axes: linux ? [0, 0, 0, 0] : [0, 0, 0, 0, 0, 0, 0, 0, 0, hat(8)],
          buttons: Array.from({ length: 14 }, () => ({ pressed: false, value: 0 })),
        });
        navigator.getGamepads = () => [pad];
        Pads.poll();
        const quiet = !Pads.ports.length && !Pads.word(pad);
        const wrong = names.filter(name => {
          const cross = { up: [0, -1, 0], right: [2, 0, 1], down: [4, 1, 0], left: [6, 0, -1] }[name];
          if (!cross) pad.buttons[numbers[name]] = { pressed: true, value: 1 };
          else if (linux) pad.axes.splice(2, 2, cross[2], cross[1]);
          else pad.axes[9] = hat(cross[0]);
          const word = Pads.word(pad);
          if (!cross) pad.buttons[numbers[name]] = { pressed: false, value: 0 };
          else if (linux) pad.axes.splice(2, 2, 0, 0);
          else pad.axes[9] = hat(8);
          return word != (1 << Bits[name]) >>> 0;
        });
        pad.axes[1] = -0.7;
        const top = (Pads.word(pad) << 24) >> 24;
        pad.axes[1] = -0.35;
        const middle = (Pads.word(pad) << 24) >> 24;
        pad.axes[1] = 0;
        return { quiet, wrong, top, middle };
      },
      [numbers, system == 'Linux', names]
    );
    ok(`Nintendo's N64 controller on ${system}: all 14 controls are right`, !right.wrong.length, right.wrong);
    ok('  its stick gets all the way, though the numbers do not', right.top == 85 && right.middle > 35 && right.middle < 55, right);
    ok('  and it is nobody before it is touched', right.quiet);
    if (system == 'Windows') {
      await p.evaluate(() => {
        pad.id = 'Some Controller (Vendor: 1234 Product: 5678)';
        pad.buttons[3] = { pressed: true, value: 1 };
      });
      await p.waitForFunction(() => (Pads.poll(), Pads.ports.length));
      await p.evaluate(() => {
        pad.buttons[3] = { pressed: false, value: 0 };
        learnSheet(0);
      });
      await p.click('[data-n=up]');
      for (const [name, k] of [['up', 0], ['down', 4], ['left', 6], ['right', 2]]) {
        // at rest until the page has seen it, then pressed until the page has taken it
        await p.evaluate(() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(done, 30)))));
        await p.evaluate(k => (pad.axes[9] = (2 * k) / 7 - 1), k);
        await p.waitForFunction(n => settings.pads[pad.id]?.[n].length == 1, name, { timeout: 5000 }).catch(() => {});
        await p.evaluate(() => (pad.axes[9] = 9 / 7));
      }
      const heard = await p.evaluate(() => ['up', 'down', 'left', 'right'].map(n => settings.pads[pad.id][n].join()).join());
      ok('"Assign buttons" hears a D-pad that is one number', heard == 'hu,hd,hl,hr', heard);
    }
    await p.context().close();
  }

  // ---- no graphics ----
  const none = () => Object.defineProperty(Navigator.prototype, 'gpu', { get: () => undefined });
  const refused = () => {
    GPU.prototype.requestAdapter = async () => null;
    window.Worker = function () {
      throw new Error('none');
    };
  };
  for (const [who, userAgent, before, wanted] of [
    ['Safari before macOS 26', Safari, none, /only has on macOS 26 and later/],
    ['Chrome on Linux with a card it refuses', Linux, refused, /Unsafe WebGPU Support/],
    ['Chrome on Windows without a card', Windows, refused, /graphics acceleration/],
    ['a browser without WebGPU', Windows, none, /A current Chrome or Edge has it/],
  ]) {
    p = await open({ userAgent }, before);
    await p.click('#play');
    await p.waitForFunction(() => $('sheet').open, null, { timeout: 20000 }).catch(() => {});
    ok(`${who} says what helps`, wanted.test(await p.sheet()), await p.sheet());
    await p.context().close();
  }
  p = await open({ userAgent: Windows + ' Edg/159.0.0.0' });
  ok('Edge is called Edge in the report', (await p.evaluate(() => Report.browser())) == 'Edge 159.0.0.0, Windows', await p.evaluate(() => Report.browser()));

  await browser.close();
  server.close();
  process.exit(bad ? 1 : 0);
})().catch(e => {
  console.log('FAIL', String(e.stack || e).slice(0, 900));
  process.exit(1);
});
