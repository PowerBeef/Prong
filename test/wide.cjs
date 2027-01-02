// The page in the windows of a computer: twelve sizes in which nothing may overlap or be cut off, the bar under the game,
// files dropped on it, and moving around with the arrow keys and with a controller. Phones only for the last part.
const L = require('./lib.cjs');

let bad = 0;
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : JSON.stringify(seen).slice(0, 700));
};
const Sizes = [
  [1024, 640],
  [1280, 720],
  [1280, 800],
  [1366, 768],
  [1440, 900],
  [1536, 864],
  [1680, 1050],
  [1920, 1080],
  [2560, 1080],
  [2560, 1440],
  [3440, 1440],
  [3840, 2160],
];
// and some that nobody asked for: half a screen, a low one, a tall one, a tiny one
const Odd = [
  [960, 1040],
  [1280, 480],
  [700, 900],
  [500, 420],
];
const Names = ['Comet Rally', 'Lantern Keep', 'Paper Pirates', 'Moss & Machine', 'The Long Way Home from Glass Harbor, Part Two', 'Neon Fjord', 'Dust Runners', 'Tiny Orchestra'];

// Runs in the page. What is wrong with where things are, below the given element.
const look = root => {
  const wrong = [];
  const top = document.querySelector(root);
  const [w, h] = [innerWidth, innerHeight];
  const seen = [...top.querySelectorAll('button,select,input:not([type=file]),textarea,summary,h1,h2,h3,p,strong,small,span,b,dt,dd')].filter(
    e => e.checkVisibility({ opacityProperty: true, visibilityProperty: true }) && !e.closest('.tip,svg')
  );
  const name = e => `${e.tagName.toLowerCase()}${e.id ? '#' + e.id : ''} "${(e.innerText || '').trim().slice(0, 24)}"`;
  const scrolls = e => e.closest('#sheetBody,#library');
  for (const e of seen) {
    const r = e.getBoundingClientRect();
    if (!r.width) continue;
    if (r.left < -0.5 || r.right > w + 0.5) wrong.push(name(e) + ' is out at the side');
    if (!scrolls(e) && (r.top < -0.5 || r.bottom > h + 0.5)) wrong.push(name(e) + ' is out at the top or bottom');
    const cut = getComputedStyle(e);
    if (e.childElementCount == 0 && cut.textOverflow != 'ellipsis' && cut.webkitLineClamp == 'none' && e.innerText?.trim() && cut.display != 'inline')
      if (e.scrollWidth > e.clientWidth + 1 && !e.matches('input,textarea,select')) wrong.push(name(e) + ' has text that is cut off');
  }
  const controls = seen.filter(e => e.matches('button,select,input,textarea,summary'));
  const boxes = controls.map(e => e.getBoundingClientRect());
  for (let i = 0; i < boxes.length; i++)
    for (let j = i + 1; j < boxes.length; j++) {
      const [a, b] = [boxes[i], boxes[j]];
      const [x, y] = [Math.min(a.right, b.right) - Math.max(a.left, b.left), Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top)];
      const over = e => getComputedStyle(e.closest('footer,header,.stay') || e).position;
      // a row of buttons that stays while the rest moves below it is meant to be over it
      if (x > 1 && y > 1 && !/fixed|sticky/.test(over(controls[i]) + over(controls[j]))) wrong.push(`${name(controls[i])} is over ${name(controls[j])}`);
    }
  for (const e of [document.documentElement, document.querySelector('#library'), document.querySelector('#sheetBody')])
    if (e.scrollWidth > e.clientWidth + 1) wrong.push(`${e.id || 'the page'} can be moved sideways`);
  return wrong;
};
// Runs in the page. Which controls the arrow keys never get to, from the first one on.
const unreached = async () => {
  const scope = Steer.scope(),
    all = Steer.stops(scope),
    found = new Set([Steer.first(scope)]),
    left = [...found];
  while (left.length) {
    const from = left.pop();
    for (const way of [[0, 1], [0, -1], [1, 0], [-1, 0]]) {
      from.focus({ preventScroll: true });
      Steer.go(...way);
      if (!found.has(document.activeElement)) {
        found.add(document.activeElement);
        left.push(document.activeElement);
      }
    }
  }
  const lost = all.filter(e => !found.has(e)).map(e => (e.innerText || e.id).slice(0, 30));
  document.activeElement.blur();
  Steer.light(false);
  return lost;
};

(async () => {
  const server = await L.serve(L.light(), 8350);
  const browser = await L.launch();
  const open = async (context = {}, before) => {
    const c = await browser.newContext({ viewport: { width: 1440, height: 900 }, ...context });
    const p = await c.newPage();
    p.on('pageerror', e => {
      bad++;
      console.log('PAGEERROR', String(e.stack || e).slice(0, 400));
    });
    if (before) await p.addInitScript(before);
    await p.goto('http://localhost:8350/');
    await p.waitForSelector('#play');
    p.sheet = () => p.evaluate(() => ($('sheet').open ? $('sheet').querySelector('h2').textContent : ''));
    p.focus = () => p.evaluate(() => {
        const e = document.activeElement;
        return (e.closest('#shelf')?.innerText && e.querySelector('span')?.textContent) || (e.innerText || e.id || e.tagName).trim().split('\n')[0];
      });
    p.fill12 = n =>
      p.evaluate(
        async ([names, n]) => {
          for (let i = 0; i < n; i++) {
            const name = names[i % names.length] + (i < names.length ? '' : ' ' + Math.ceil(i / names.length));
            await Store.put('games', 'g' + i, { id: 'g' + i, name, added: Date.now() - i * 1e6, played: i ? 0 : Date.now() - 4e6 });
          }
          await showLibrary();
        },
        [Names, n]
      );
    return p;
  };

  // ---- every window ----
  let p = await open({ reducedMotion: 'reduce' });
  // with everything that can be there, so also what shows where the browser can install Prong
  await p.evaluate(() => {
    Launch.offer = { prompt: async () => (window.asked = true) };
    tellReady();
  });
  const pages = {
    settings: () => settingsSheet(),
    controls: () => controlsSheet(),
    'the keys': () => keysSheet(),
    'the keys of the second player': () => keysSheet(null, '2'),
    shortcuts: () => keysSheet(null, 'do'),
    'a cartridge': () => gameSheet(games[0]),
    'playing together': () => togetherSheet(),
    'the menu': () => ((Player.game = games[0]), menu()),
    'save states': () => ((Player.game = games[0]), statesSheet()),
  };
  const all = [...Sizes, ...Odd];
  const wrong = {};
  const note = (what, size, list) => list.length && (wrong[what] ??= []).push(`${size.join('x')}: ${[...new Set(list)].slice(0, 4).join('; ')}`);
  const columns = [];
  for (const size of all) {
    await p.setViewportSize({ width: size[0], height: size[1] });
    await p.waitForTimeout(150);
    note('library', size, await p.evaluate(look, '#library'));
  }
  await p.fill12(23);
  for (const size of all) {
    await p.setViewportSize({ width: size[0], height: size[1] });
    await p.waitForTimeout(150);
    note('library', size, await p.evaluate(look, '#library'));
    columns.push(
      await p.evaluate(() => {
        const at = e => document.querySelector(e).getBoundingClientRect();
        const [side, shelf, add, settings, first] = [at('#slot .mouth'), at('#shelf'), at('#addGame'), at('#openSettings'), at('#shelf>button')];
        return {
          beside: side.right < shelf.left && first.top < innerHeight,
          reach: add.top < 90 * (at('#play').height / 56) && add.right < settings.left && settings.right > innerWidth / 2,
        };
      })
    );
    const moved = await p.evaluate(() => {
      $('library').scrollTop = 400;
      const at = e => document.querySelector(e).getBoundingClientRect();
      const good = at('#addGame').top >= 0 && at('#addGame').bottom <= innerHeight && document.elementFromPoint(at('#addGame').left + 30, at('#addGame').top + 20)?.closest('#addGame');
      $('library').scrollTop = 0;
      return !!good;
    });
    if (!moved) note('the buttons after moving down', size, ['are gone']);
  }
  ok('the library fits into 16 windows, empty and full', !wrong.library, wrong.library);
  ok(
    '  two columns from 1000 dots on, with everything important at the top right',
    all.every(([w], i) => (w >= 1000 ? columns[i].beside && columns[i].reach : !columns[i].beside)),
    columns
  );
  ok('  where it stays within reach further down', !wrong['the buttons after moving down'], wrong);
  for (const [name, show] of Object.entries(pages)) {
    for (const size of all) {
      await p.setViewportSize({ width: size[0], height: size[1] });
      await p.evaluate(show);
      await p.waitForFunction(() => $('sheet').open);
      await p.waitForTimeout(60);
      note(name, size, await p.evaluate(look, '#sheet'));
      await p.evaluate(() => {
        sheet.closed = null;
        closeSheet();
      });
    }
    ok(`${name}: nothing overlaps or is cut off in any of them`, !wrong[name], wrong[name]);
  }

  // ---- the arrow keys ----
  await p.setViewportSize({ width: 1440, height: 900 });
  const lost = { library: await p.evaluate(unreached) };
  for (const [name, show] of Object.entries(pages)) {
    await p.evaluate(show);
    await p.waitForFunction(() => $('sheet').open);
    lost[name] = await p.evaluate(unreached);
    await p.evaluate(() => {
      sheet.closed = null;
      closeSheet();
    });
  }
  await p.setViewportSize({ width: 700, height: 900 });
  lost['a narrow library'] = await p.evaluate(unreached);
  await p.setViewportSize({ width: 1440, height: 900 });
  ok('the arrow keys get to every button of the library and of nine pages', Object.values(lost).every(l => !l.length), lost);

  const ring = () => p.evaluate(() => getComputedStyle(document.activeElement).outlineStyle == 'solid' && document.documentElement.classList.contains('steer'));
  await p.keyboard.press('ArrowDown');
  ok('the first press shows where one is', (await p.focus()) == 'Play' && (await ring()), await p.focus());
  await p.keyboard.press('ArrowRight');
  await p.keyboard.press('ArrowRight');
  const third = await p.evaluate(() => !!document.activeElement.closest('#shelf'));
  for (let i = 0; i < 9; i++) await p.keyboard.press('ArrowDown');
  const low = await p.evaluate(() => {
    const r = document.activeElement.getBoundingClientRect();
    return [!!document.activeElement.closest('#shelf'), r.top > 80, r.bottom <= innerHeight, $('library').scrollTop > 0];
  });
  ok('  from there to the cartridges, and down with them', third && low.every(Boolean), [third, low]);
  const chosen = await p.focus();
  await p.keyboard.press('Enter');
  await p.waitForFunction(() => $('sheet').open);
  ok('Enter opens the chosen one', (await p.sheet()) == chosen && (await p.focus()) == 'Play', [await p.sheet(), chosen, await p.focus()]);
  await p.keyboard.press('Escape');
  await p.waitForTimeout(300);
  ok('  Esc goes back to it', (await p.focus()) == chosen, await p.focus());
  await p.mouse.move(700, 500);
  await p.mouse.move(720, 510);
  ok('  the mouse takes the mark away', !(await p.evaluate(() => document.documentElement.classList.contains('steer'))));
  await p.keyboard.press('Home');
  await p.waitForFunction(() => $('library').scrollTop == 0, null, { timeout: 3000 }).catch(() => {});
  await p.keyboard.press('PageDown');
  await p.waitForFunction(() => $('library').scrollTop > 100, null, { timeout: 3000 }).catch(() => {});
  ok('Home and Page Down move the page', (await p.evaluate(() => $('library').scrollTop)) > 100);
  await p.evaluate(() => ($('library').scrollTop = 0));

  await p.click('#openSettings');
  await p.keyboard.press('ArrowDown');
  const first = await p.evaluate(() => document.activeElement.id);
  await p.keyboard.press('ArrowRight');
  const look1 = await p.evaluate(() => settings.filter);
  await p.keyboard.press('ArrowLeft');
  await p.keyboard.press('ArrowDown');
  await p.keyboard.press('ArrowDown');
  const trim = await p.evaluate(() => [document.activeElement.id, settings.trim]);
  await p.keyboard.press('Enter');
  const after = await p.evaluate(() => [settings.filter, settings.trim]);
  ok(
    'in the settings, up and down choose, left and right change, Enter switches',
    first == 'sFilter' && look1 == 'smooth' && trim[0] == 'sTrim' && after[0] == 'sharp' && after[1] == !trim[1],
    [first, look1, trim, after]
  );
  await p.keyboard.press('Enter');
  await p.keyboard.press('Escape');

  // ---- installing, words, and files from outside ----
  await p.click('#ready [data-do=install]');
  const offer = await p.evaluate(() => [window.asked, $('ready').innerText.includes('Install'), Launch.parts()]);
  ok('the button asks the browser to install Prong, once', offer[0] && !offer[1] && offer[2] == '', offer);
  const dock = await p.evaluate(() => {
    Launch.dock = true;
    const parts = Launch.parts();
    Launch.dock = false;
    return parts;
  });
  ok('  Safari has another way, which the settings say', /Add to Dock/.test(dock), dock);
  const words = await p.evaluate(async pages => {
    let said = $('library').innerText;
    for (const show of pages) {
      await (0, eval)(`(${show})`)();
      await new Promise(done => setTimeout(done, 60));
      said += '\n' + $('sheet').innerText;
      sheet.closed = null;
      closeSheet();
    }
    return [Sound.status(), said].join('\n');
  }, Object.values(pages).map(String));
  ok('nobody is told to tap, or about a phone or touch controls', !/\btap|phone|touch|thumb/i.test(words), words.match(/.*(\btap|phone|touch|thumb).*/i)?.[0]);
  await p.click('#shelf>button:nth-child(2)', { button: 'right' });
  await p.waitForFunction(() => $('sheet').open);
  ok('the right mouse button opens a cartridge as well', Names.includes(await p.sheet()), await p.sheet());
  await p.keyboard.press('Escape');
  const dropped = await p.evaluate(async () => {
    const rom = await unpack('demo-rom');
    rom[0x20] = 81; // another name in its header, so it is another game
    const data = new DataTransfer();
    data.items.add(new File([rom], 'Quilt.z64'));
    const send = type => document.body.dispatchEvent(new DragEvent(type, { dataTransfer: data, bubbles: true, cancelable: true }));
    send('dragenter');
    const shown = getComputedStyle($('library'), '::after').content;
    const before = games.length;
    send('drop');
    for (let i = 0; i < 50 && games.length == before; i++) await new Promise(done => setTimeout(done, 100));
    return [shown, games.length - before, $('library').classList.contains('dropping')];
  });
  ok('a file over the window is welcome, and is added when let go', /Let go/.test(dropped[0]) && dropped[1] == 1 && !dropped[2], dropped);
  await p.context().close();

  // ---- the bar ----
  p = await open();
  await p.click('#play');
  await p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 90000 });
  for (const size of all) {
    await p.setViewportSize({ width: size[0], height: size[1] });
    await p.mouse.move(size[0] / 2 + Math.random() * 20, 200);
    await p.waitForTimeout(400);
    const list = await p.evaluate(look, '#bar');
    for (const id of ['openMenu', 'hold', 'full']) {
      await p.hover('#' + id);
      const tip = await p.evaluate(async id => {
        const t = $(id).querySelector('.tip');
        for (let i = 0; i < 40 && getComputedStyle(t).opacity < 0.99; i++) await new Promise(done => setTimeout(done, 50));
        const r = t.getBoundingClientRect();
        return [r.left >= 0 && r.right <= innerWidth && r.top >= 0, getComputedStyle(t).opacity > 0.99];
      }, id);
      if (!tip.every(Boolean)) list.push(`the note at ${id} is out: ${tip}`);
    }
    const shape = await p.evaluate(() => {
      const r = $('stage').getBoundingClientRect();
      return [Math.abs(r.width / r.height - 4 / 3) < 0.01, Math.abs(r.height - innerHeight) < 1 || Math.abs(r.width - innerWidth) < 1];
    });
    if (!shape.every(Boolean)) list.push('the picture does not fill the window in its own shape');
    note('the bar', size, list);
  }
  ok('the bar fits into every window, and the picture fills it', !wrong['the bar'], wrong['the bar']);
  await p.setViewportSize({ width: 1440, height: 900 });
  await p.hover('#fast');
  await p.waitForTimeout(250);
  const tips = await p.evaluate(() => [...document.querySelectorAll('.tip')].map(t => t.textContent).join());
  ok('its buttons say what they do, and their key', tips == 'MenuEsc,PauseP,Fast forwardTab,Save this momentF2,Sound offM,Full screenAlt + Enter', tips);
  await p.click('#hold');
  await p.waitForTimeout(200);
  const held = await p.evaluate(() => [Player.running, $('hint').textContent, $('hold').getAttribute('aria-label')]);
  await p.waitForTimeout(2600);
  const stays = await p.evaluate(() => getComputedStyle($('bar')).opacity);
  await p.click('#hold');
  ok('a pause with the mouse, during which the bar stays', !held[0] && /Press P or click/.test(held[1]) && held[2] == 'Go on' && stays == '1' && (await p.evaluate(() => Player.running)), [held, stays]);
  await p.mouse.move(600, 300);
  await p.waitForTimeout(2700);
  const gone = await p.evaluate(() => [getComputedStyle($('bar')).opacity, getComputedStyle($('player')).cursor]);
  await p.mouse.move(640, 320);
  await p.waitForTimeout(450);
  ok('two seconds without the mouse, and only the game is left', gone.join() == '0,none' && (await p.evaluate(() => getComputedStyle($('bar')).opacity)) == '1', gone);
  await p.click('#save');
  await p.waitForFunction(() => /^Saved/.test($('toast').textContent), null, { timeout: 20000 });
  ok('the save button keeps the moment', await p.evaluate(async () => !!(await Store.get('states', 'swirlwind:quick'))));
  const line = await p.evaluate(() => {
    const r = $('loud').getBoundingClientRect();
    return [r.left, r.width, r.top + r.height / 2];
  });
  await p.mouse.click(line[0] + line[1] / 2, line[2]);
  await p.keyboard.down('ArrowRight');
  await p.waitForTimeout(60);
  const loud = await p.evaluate(() => [settings.volume, Pads.words[0] >>> 0]);
  await p.keyboard.up('ArrowRight');
  await p.click('#mute');
  const mute = await p.evaluate(() => [Sound.muted, $('loud').value, $('mute').getAttribute('aria-label')]);
  await p.click('#mute');
  ok('the volume, after which the arrow keys belong to the game again', Math.abs(loud[0] - 0.5) < 0.06 && loud[1] == 85 << 8, loud);
  ok('  and silence', mute.join() == 'true,0,Sound on' && !(await p.evaluate(() => Sound.muted)), mute);
  const online = await p.evaluate(() => {
    const shown = () => [...$('bar').querySelectorAll('button,input')].filter(e => e.checkVisibility()).map(e => e.id).join();
    Net.playing = true;
    showBar();
    const now = shown();
    Net.playing = false;
    showBar();
    return [now, shown()];
  });
  ok('what does not work while playing together is not there', online[0] == 'openMenu,mute,loud,full' && online[1] == 'openMenu,hold,fast,save,mute,loud,full', online);
  await p.context().close();

  // ---- a controller, on a computer and on a phone ----
  const pad = () => {
    window.pad = {
      index: 0,
      id: 'Xbox Wireless Controller (Vendor: 045e Product: 0b13)',
      mapping: 'standard',
      connected: true,
      axes: [0, 0, 0, 0],
      buttons: Array.from({ length: 17 }, () => ({ pressed: false, value: 0 })),
    };
    navigator.getGamepads = () => [window.pad];
    addEventListener('load', () => dispatchEvent(Object.assign(new Event('gamepadconnected'), { gamepad: window.pad })));
  };
  for (const [where, context] of [
    ['a computer', {}],
    ['a phone', L.phone.portrait],
    ['a phone on its side', L.phone.landscape],
  ]) {
    p = await open(context, pad);
    await p.bringToFront();
    // pressed and let go between two pictures, or held for some time
    const push = async (b, ms) => {
      const set = on => {
        pad.buttons[b] = { pressed: on, value: +on };
        Pads.poll();
        learning?.();
        Steer.poll();
      };
      if (ms) {
        await p.evaluate(b => (pad.buttons[b] = { pressed: true, value: 1 }), b);
        await p.waitForTimeout(ms);
        await p.evaluate(b => (pad.buttons[b] = { pressed: false, value: 0 }), b);
      } else await p.evaluate(`(b => { const set = ${set}; set(true); set(false); })(${b})`);
      await p.waitForTimeout(120);
    };
    const [A, B, View, Go, Up, Down, Right] = [0, 1, 8, 9, 12, 13, 15];
    await p.fill12(24);
    await push(Down);
    const start = await p.focus();
    if (where == 'a computer') {
      ok('the library says who plays with what', /Xbox Wireless Controller is player 1/.test(await p.evaluate(() => $('ready').innerText)), await p.evaluate(() => $('ready').innerText));
      await push(Right);
      await push(Right);
    } else await push(Down);
    for (let i = 0; i < 3; i++) await push(Down);
    const seen = await p.evaluate(() => {
      const r = document.activeElement.getBoundingClientRect();
      const free = document.elementFromPoint(r.left + r.width / 2, r.bottom - 6);
      return [!!document.activeElement.closest('#shelf'), !!free && document.activeElement.contains(free), r.top >= 0];
    });
    ok(`${where}: a controller goes from Play to the cartridges, and none is hidden`, start == 'Play' && seen.every(Boolean), [start, seen]);
    const which = await p.focus();
    await push(A);
    await p.waitForFunction(() => $('sheet').open, null, { timeout: 9000 }).catch(() => {});
    const opened = await p.sheet();
    await push(B);
    await p.waitForFunction(() => !$('sheet').open, null, { timeout: 9000 }).catch(() => {});
    ok('  A opens one, B goes back to it', opened == which && !(await p.sheet()) && (await p.focus()) == which, [opened, which, await p.focus()]);
    await push(Up, 900); // held down, it goes on by itself
    await push(Up, 900);
    ok('  held down, it goes on by itself', !(await p.evaluate(() => document.activeElement.closest('#shelf'))), await p.focus());

    await p.evaluate(async () => {
      for (const g of games) await Store.remove('games', g.id);
      await showLibrary();
      $('play').focus();
    });
    await p.evaluate(() => {
      window.heard = 0;
      const send = Engine.send;
      Engine.send = function (t, m) {
        if (t == 'pad') window.heard |= m.v;
        return send.call(this, t, m);
      };
    });
    await push(A, 500);
    await p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 90000 });
    const early = await p.evaluate(() => window.heard);
    await push(A);
    ok('  it starts a game, which hears it from then on', !early && (await p.evaluate(() => window.heard >>> 31)) == 1, early);
    await push(View);
    await p.waitForFunction(() => $('sheet').open, null, { timeout: 5000 }).catch(() => {});
    await p.evaluate(() => (window.heard = 0));
    const menu = [await p.sheet(), await p.focus()];
    await push(Down);
    const next = await p.focus();
    await push(Up);
    await push(A, 200);
    await p.waitForFunction(() => Player.running, null, { timeout: 9000 }).catch(() => {});
    ok(
      '  its View button opens the menu, and A goes back without a jump in the game',
      menu.join() == 'Swirlwind,Back to the game' && next == 'Save states' && !(await p.sheet()) && !(await p.evaluate(() => window.heard)),
      [menu, next, await p.sheet(), await p.evaluate(() => window.heard)]
    );
    await push(View);
    await p.waitForFunction(() => $('sheet').open, null, { timeout: 9000 }).catch(() => {});
    await push(Go);
    await p.waitForFunction(() => Player.running, null, { timeout: 9000 }).catch(() => {});
    ok('  Start closes it as well', !(await p.sheet()) && (await p.evaluate(() => Player.running)));
    if (where == 'a computer') {
      await p.evaluate(() => learnSheet(0));
      await push(Down);
      await push(A); // the one that was chosen now waits for a button
      const wants = await p.evaluate(() => [learning?.wants(), document.querySelector('.learn [aria-pressed=true]')?.dataset.n]);
      await push(3);
      const given = await p.evaluate(n => settings.pads[pad.id]?.[n], wants[1]);
      ok('  it can assign its own buttons', wants[0] && given?.join() == 'b3', [wants, given]);
    }
    await p.context().close();
  }

  await browser.close();
  server.close();
  process.exit(bad ? 1 : 0);
})().catch(e => {
  console.log('FAIL', String(e.stack || e).slice(0, 900));
  process.exit(1);
});
