// What phones and tablets show, with two builds of the page, dot by dot: phones.cjs before.html [after.html] [filter]
// For changes that are meant for computers only. The build before it: git show HEAD:dist/prong.html > before.html
// Each device, both ways round, shows the library, the menus and the controls. What differs is written to test/out/phones.
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { chromium } = require('playwright');
const L = require('./lib.cjs');
const { cases } = require('./plan.cjs');

const [before, after = L.built, filter = ''] = process.argv.slice(2);
if (!before) {
  console.log('phones.cjs before.html [after.html] [filter]');
  process.exit(1);
}
const folder = path.join(L.out, 'phones');

// The colours in a screenshot: a PNG file with eight bits a colour, as browsers write it.
function colours(png) {
  const [w, h, each] = [png.readUInt32BE(16), png.readUInt32BE(20), png[25] == 6 ? 4 : 3];
  const parts = [];
  for (let at = 8; at < png.length; at += 12 + png.readUInt32BE(at))
    if (png.toString('latin1', at + 4, at + 8) == 'IDAT') parts.push(png.subarray(at + 8, at + 8 + png.readUInt32BE(at)));
  const raw = zlib.inflateSync(Buffer.concat(parts));
  const row = w * each;
  const out = Buffer.alloc(row * h);
  for (let y = 0; y < h; y++) {
    const way = raw[y * (row + 1)];
    for (let x = 0; x < row; x++) {
      const at = y * row + x;
      const left = x < each ? 0 : out[at - each];
      const up = y ? out[at - row] : 0;
      const corner = y && x >= each ? out[at - row - each] : 0;
      let guess = 0;
      if (way == 1) guess = left;
      else if (way == 2) guess = up;
      else if (way == 3) guess = (left + up) >> 1;
      else if (way == 4) {
        const [a, b, c] = [Math.abs(up - corner), Math.abs(left - corner), Math.abs(left + up - 2 * corner)];
        guess = a <= b && a <= c ? left : b <= c ? up : corner;
      }
      out[at] = raw[y * (row + 1) + 1 + x] + guess;
    }
  }
  return out;
}
const Names = ['Paper Garden', 'Wave Patrol', 'Tin Knight', 'Night Bus', 'Orbit Bakery', 'The Long Way Home from Glass Harbor', 'Snow Relay', 'Moss & Copper'];

// Every one runs in the page. The first ones are drawn on all devices, the others on one of each kind.
const close = () => {
  sheet.closed = null;
  closeSheet();
};
const Everywhere = {
  'library, empty': () => {},
  'library, full': async names => {
    const c = document.createElement('canvas');
    [c.width, c.height] = [64, 48];
    const x = c.getContext('2d');
    x.fillStyle = '#c33';
    x.fillRect(0, 0, 64, 48);
    x.fillStyle = '#fd6';
    x.fillRect(12, 8, 26, 26);
    for (const [i, name] of names.entries())
      await Store.put('games', 'g' + i, { id: 'g' + i, name, added: Date.now() - i * 1e6, played: i ? 0 : Date.now() - 4e6, label: i % 3 ? null : c.toDataURL() });
    await showLibrary();
  },
  'library, further down': () => ($('library').scrollTop = 400),
  controls: () => {
    $('library').scrollTop = 0;
    Player.game = games[0];
    showPlayer();
  },
  'a controller': () => {
    settings.touch = 'never';
    showPads();
    arrange();
    $('link').textContent = '48 ms';
  },
};
const Menus = {
  'the hint': () => {
    settings.touch = 'auto';
    $('link').textContent = '';
    showPads();
    arrange();
    $('hint').classList.add('boot');
    document.documentElement.style.setProperty('--boot', 'none'); // it moves
    $('hint').textContent = 'Preparing the graphics. The first start takes a little longer.';
  },
  menu: () => {
    $('hint').textContent = '';
    $('hint').classList.remove('boot');
    return menu();
  },
  'save states': () => statesSheet(),
  'moving the controls': () => {
    close();
    editTouch();
  },
  'a message in the game': () => {
    document.querySelector('[data-do=done]').click();
    toast('Fast forward is off while you play together.');
    clearTimeout(toastTimer);
  },
  'a message in the library': () => {
    hidePlayer();
    toast('A new version of Prong is ready. It starts the next time you open it.');
    clearTimeout(toastTimer);
  },
  settings: () => {
    $('toast').hidePopover();
    settingsSheet();
  },
  'settings, further down': () => ($('sheetBody').scrollTop = 420),
  'settings, the end': () => ($('sheetBody').scrollTop = 9999),
  'the controls page': () => controlsSheet(),
  'the controls page, with a keyboard and controllers': () => {
    settings.seen.keyboard = true;
    const pad = (index, id) => ({ index, id, connected: true, mapping: 'standard', axes: [0, 0, 0, 0], buttons: Array.from({ length: 17 }, () => ({ pressed: false, value: 0 })) });
    navigator.getGamepads = () => [pad(0, 'Xbox Wireless Controller (Vendor: 045e Product: 0b13)'), pad(1, 'DualSense (Vendor: 054c Product: 0ce6)')];
    controlsSheet();
  },
  'assigning buttons': () => learnSheet(0),
  'the keys': () => keysSheet(),
  'a cartridge': () => {
    learning = null;
    gameSheet(games[0]);
  },
  'removing it': () => document.querySelector('[data-do=remove]').click(),
  'renaming it': async () => {
    gameSheet(games[5]);
    await new Promise(done => setTimeout(done, 150));
    document.querySelector('[data-do=rename]').click();
  },
  'playing together': () => togetherSheet(),
  'a room': () => {
    const room = {
      id: 'x',
      host: true,
      info: { game: 'g0', host: true, seats: ['x', 'y', 'z', 'q'] },
      live: () => ['Marie', 'Sam', 'Leo'].map((name, i) => ({ id: 'yzq'[i], info: { name, game: 'g0' } })),
    };
    Net.game = games[0];
    sheet(
      'Your room',
      `<p>Tell your friends this code or send them the link.</p><div class="code">K7PX2M</div><p></p><button style="width:100%">Send the link</button>
      ${people(room)}<div class="stay"><button class="accent join">Start with 4 players</button></div>`
    );
  },
  'a file that stays away': () => unreadable({ file: { name: 'game.z64' }, tried: ['NotReadableError'] }),
};
const kinds = /^(iPhone SE 3|iPhone 17 \/ Pro|Galaxy S24\/S25|Fold inner \(large\)|iPad 11|iPad Pro 13)( side(, cutout left)?)?$/;

(async () => {
  fs.rmSync(folder, { recursive: true, force: true });
  fs.mkdirSync(folder, { recursive: true });
  const servers = [await L.serve(before, 8361), await L.serve(after, 8362)];
  // no graphics card: nothing is played, and this way every picture is drawn alike
  const browser = await chromium.launch({ headless: true, ...(process.env.CHROME ? { executablePath: process.env.CHROME } : {}), args: ['--disable-gpu'] });
  const open = async (c, port) => {
    const context = await browser.newContext({
      viewport: { width: c.w, height: c.h },
      deviceScaleFactor: kinds.test(c.n) ? 1.5 : 1,
      hasTouch: true,
      isMobile: true,
      reducedMotion: 'reduce',
    });
    const p = await context.newPage();
    p.on('pageerror', e => {
      bad++;
      console.log('PAGEERROR', c.n, port, String(e).slice(0, 300));
    });
    const i = c.inset;
    await (await context.newCDPSession(p)).send('Emulation.setSafeAreaInsetsOverride', {
      insets: { top: i.top || 0, right: i.right || 0, bottom: i.bottom || 0, left: i.left || 0 },
    });
    await p.goto(`http://localhost:${port}/`);
    await p.waitForSelector('#play');
    await p.evaluate(
      ([cut, close]) => {
        cutoutSide = () => cut;
        window.close = (0, eval)(`(${close})`);
        return document.fonts.ready;
      },
      [c.cut, String(close)]
    );
    return p;
  };
  let bad = 0,
    count = 0,
    most = 0;
  const one = async c => {
    const pages = [await open(c, 8361), await open(c, 8362)];
    for (const [name, change] of Object.entries({ ...Everywhere, ...(kinds.test(c.n) ? Menus : {}) })) {
      const shoot = p => p.screenshot({ animations: 'disabled', caret: 'hide' });
      const [a, b] = await Promise.all(
        pages.map(async p => {
          await p.evaluate(change, Names);
          await p.waitForTimeout(120);
          return shoot(p);
        })
      );
      const far = (a, b) => {
        if (a.equals(b)) return [0, 0];
        const [x, y] = [colours(a), colours(b)];
        if (x.length != y.length) return [255, x.length];
        let [worst, dots] = [0, 0];
        for (let i = 0; i < x.length; i++) {
          const d = Math.abs(x[i] - y[i]);
          if (d > 2) dots++;
          if (d > worst) worst = d;
        }
        return [worst, dots];
      };
      let [worst, dots] = far(a, b);
      // The blurred light behind the glass isn't always drawn in the same way. Another picture tells it from a change.
      for (let again = 0; differs(worst, dots) && again < 3; again++) {
        await new Promise(done => setTimeout(done, 400));
        const [a, b] = await Promise.all(pages.map(shoot));
        [worst, dots] = far(a, b);
      }
      count++;
      most = Math.max(most, worst);
      if (!differs(worst, dots)) continue;
      bad++;
      const file = `${c.n} ${name}`.replace(/[^\w]+/g, '-');
      fs.writeFileSync(path.join(folder, file + '-before.png'), await shoot(pages[0]));
      fs.writeFileSync(path.join(folder, file + '-after.png'), await shoot(pages[1]));
      console.log('FAIL', `${c.n} ${c.w}x${c.h}: ${name} differs by up to ${worst}, in ${dots} values`);
    }
    for (const p of pages) await p.context().close();
  };
  // a few dots in the blurred glass come out one way or the other, even with the same build
  const differs = (worst, dots) => worst > 24 || dots > 400;
  const list = cases.filter(c => c.n.includes(filter));
  await Promise.all([0, 1].map(async () => { while (list.length) await one(list.shift()); }));
  console.log(bad ? `${bad} of ${count} screens differ` : `ok   ${count} screens are the same, up to ${most} of 255 in a colour`);
  await browser.close();
  servers.forEach(s => s.close());
  process.exit(bad ? 1 : 0);
})().catch(e => {
  console.log('FAIL', String(e.stack || e).slice(0, 900));
  process.exit(1);
});
