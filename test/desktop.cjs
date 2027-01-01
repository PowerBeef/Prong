// The finished page in the browsers that are installed on this computer, in a desktop window. In each of them:
// - the one-minute check gives the reference result, and the screen after it is the same as everywhere else
// - a game starts, its picture gets as far as the window, the keyboard plays it, and Escape opens the menu
// It also says which graphics card drew, how long the drawing programs took to get ready, and how fast it was.
// desktop.cjs [chrome] [msedge] [safari] [lab]    lab is the browser of the other tests; with --write it notes the screen
// Without a name: Chrome and Edge, and Safari on a Mac.
// GitHub's computers have no graphics card. Windows draws with WARP, Microsoft's Direct3D in software, and a Mac with a
// virtual Metal card, so the speed there says nothing. Safari gets no graphics at all on that Mac and doesn't even show
// plain text. So only its scripts are tested there, and how Prong looks in Safari has to be seen on a real Mac.
// GitHub's Windows on ARM can't be used: Direct3D in software crashes there as soon as something is drawn (0xC0000409),
// also outside of a browser, and Chrome's own software renderer brings the whole computer to a halt.
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { pathToFileURL } = require('url');
const { chromium } = require('playwright');
const L = require('./lib.cjs');

const Port = 8400;
const Driver = 8401;
const Window = { width: 1440, height: 900 };
const Minutes = 60000;
const known = path.join(__dirname, 'core/screens.json');
const Names = { chrome: 'Chrome', msedge: 'Edge', safari: 'Safari', lab: 'The lab browser' };
let bad = 0;

// ---- two ways to steer a browser, with the same handles ----

async function playwright(name) {
  const args = ['--enable-unsafe-webgpu', '--ignore-gpu-blocklist', '--autoplay-policy=no-user-gesture-required'];
  const browser = name == 'lab' ? await L.launch() : await chromium.launch({ headless: !process.env.HEADED, channel: name, args });
  const page = await (await browser.newContext({ viewport: Window })).newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(String(e.stack || e).slice(0, 400)));
  page.on('console', m => /error/.test(m.type()) && !/sw\.js|404/.test(m.text() + m.location().url) && errors.push(m.text().slice(0, 400)));
  return {
    version: browser.version(),
    errors,
    open: url => page.goto(url),
    run: (f, arg) => page.evaluate(f, arg),
    click: what => page.click(what),
    key: (code, down) => page.keyboard[down ? 'down' : 'up'](code),
    picture: () => page.screenshot(),
    close: () => browser.close(),
  };
}

// Safari only listens to its own driver, over WebDriver.
async function safari() {
  const driver = spawn('safaridriver', ['-p', String(Driver)], { stdio: 'inherit' });
  const ask = async (method, where, body) => {
    const answer = await fetch(`http://localhost:${Driver}${where}`, { method, body: body && JSON.stringify(body) });
    const { value } = await answer.json();
    if (!answer.ok) throw new Error(`${where}: ${value?.message || answer.status}`);
    return value;
  };
  let session;
  for (let i = 0; !session; i++) {
    await wait(500);
    session = await ask('POST', '/session', { capabilities: { alwaysMatch: { browserName: 'safari' } } }).catch(error => {
      if (i > 20) throw error;
    });
  }
  const at = '/session/' + session.sessionId;
  await ask('POST', at + '/timeouts', { script: 20 * Minutes, pageLoad: Minutes });
  await ask('POST', at + '/window/rect', { x: 0, y: 0, ...Window });
  const run = async (f, arg = null) => {
    const script = `const done = arguments[1];
      Promise.resolve().then(() => (${f})(arguments[0])).then(v => done([v]), e => done([null, String(e.stack || e)]));`;
    const [value, error] = await ask('POST', at + '/execute/async', { script, args: [arg] });
    if (error) throw new Error(error);
    return value;
  };
  const Keys = { KeyX: 'x', Enter: '\ue007', Escape: '\ue00c' };
  return {
    version: session.capabilities.browserVersion,
    errors: [],
    open: url => ask('POST', at + '/url', { url }),
    run,
    async click(what) {
      const element = await ask('POST', at + '/element', { using: 'css selector', value: what });
      await ask('POST', `${at}/element/${Object.values(element)[0]}/click`, {});
    },
    key: (code, down) =>
      ask('POST', at + '/actions', { actions: [{ type: 'key', id: 'keys', actions: [{ type: down ? 'keyDown' : 'keyUp', value: Keys[code] }] }] }),
    picture: async () => Buffer.from(await ask('GET', at + '/screenshot'), 'base64'),
    async close() {
      await ask('DELETE', at).catch(() => {});
      driver.kill();
    },
  };
}

// ---- the test ----

const wait = ms => new Promise(done => setTimeout(done, ms));

async function test(name, b) {
  const ok = (what, good, seen = '') => {
    if (!good) bad++;
    console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : seen);
  };
  const until = async (what, f, minutes = 2) => {
    for (const end = Date.now() + minutes * Minutes; Date.now() < end; await wait(250)) if (await b.run(f)) return true;
    const says = await b.run(() => `${$('toast').textContent} ${$('hint').textContent} ${$('sheet').open ? $('sheet').innerText : ''}`);
    ok(what, false, `not after ${minutes} minutes. The page says: ${says.trim() || 'nothing'} ${b.errors.join('\n')}`);
    return false;
  };
  console.log(`\n${Names[name]} ${b.version}`);
  await b.open(`http://localhost:${Port}/`);
  if (!(await until('the library opens', () => typeof $ == 'function' && !!$('play')))) return;
  const graphics = await b.run(async () => {
    const look = async () => {
      const adapter = await navigator.gpu?.requestAdapter();
      const { vendor, architecture, description } = adapter?.info || {};
      return adapter ? [vendor, architecture, description].filter(Boolean).join(' ') || 'no name given' : '';
    };
    return look().catch(() => '');
  });
  await b.run(() => document.fonts.ready.then(() => true));
  if (graphics) fs.writeFileSync(path.join(L.out, `desktop-${name}-library.png`), await b.picture());
  else {
    ok('a browser other than Safari has graphics', name == 'safari');
    await b.click('#play');
    const says = () => b.run(() => ($('sheet').open ? $('sheet').innerText : ''));
    for (let i = 0; i < 40 && !(await says()); i++) await wait(250);
    ok('the page says that there are no graphics', /WebGPU|graphics/.test(await says()), await says());
    console.log('     no graphics here, so no game was started. The page says:', await says());
    console.log((await b.run(() => Report.device())).map(([what, seen]) => `     ${what}: ${seen}`).join('\n'));
    // The downloaded page, opened from the disk. Only told: nobody has seen yet whether Safari's driver lets that happen.
    const disk = await b
      .open(pathToFileURL(L.built).href)
      .then(() => wait(3000))
      .then(() => b.run(() => `${location.protocol} ${$('play') ? 'the library opens' : 'no library'}`))
      .catch(error => 'not tried: ' + String(error.message || error).slice(0, 200));
    console.log('     From the disk:', disk);
    return;
  }

  // a game, as someone at this computer starts it
  const start = Date.now();
  await b.click('#play');
  if (!(await until('a game starts', () => Player.running && Player.stat?.fps > 0, 5))) return;
  console.log(`     a game runs ${((Date.now() - start) / 1000).toFixed(1)} s after the click`);
  // Where software draws, the picture only gets into a screenshot while the game is not running.
  const far = await until('the game gets past its first screen', () => Engine.call('report').then(r => r.fields > 300), 6);
  await b.run(() => pause());
  await wait(1000);
  const shown = await b.picture();
  fs.writeFileSync(path.join(L.out, `desktop-${name}-game.png`), shown);
  const seen = await b.run(colours, shown.toString('base64'));
  if (name == 'lab') console.log(`     ${seen} colours in the window, but that browser can't take a picture of a game`);
  else ok(`the picture gets as far as the window, with ${seen} colours`, seen > 50);
  if (!far) return;
  await b.run(() => run());
  await b.key('KeyX', true);
  await wait(100);
  const held = await b.run(() => Pads.words[0] >>> 0);
  await b.key('KeyX', false);
  await wait(100);
  ok('X is the button A while it is down', held == 0x80000000 && !(await b.run(() => Pads.words[0])), held);
  await b.key('Escape', true);
  await b.key('Escape', false);
  await wait(500);
  ok('Escape opens the menu', await b.run(() => $('sheet').open && /Back to the game/.test($('sheet').innerText)));
  await b.run(() => {
    sheet.closed = null;
    closeSheet();
    return leave();
  });

  // the one-minute check
  await b.run(() => reportSheet());
  await b.click('[data-do=check]');
  if (!(await until('the one-minute check gets to its end', () => !!Report.check, 12))) return;
  const [says, report, screen] = await b.run(async () => {
    const shot = await Engine.call('shot', { width: 640 });
    let sum = 2166136261;
    for (const v of shot.data) sum = Math.imul(sum ^ v, 16777619);
    return [Report.checked()[0][1], await Report.text(), (sum >>> 0).toString(16)];
  });
  ok(`the one-minute check: ${says}`, /the same as the reference at all/.test(says));
  const write = process.argv.includes('--write');
  if (write) fs.writeFileSync(known, JSON.stringify({ ...JSON.parse(fs.readFileSync(known)), page: screen }, null, 1) + '\n');
  const wanted = JSON.parse(fs.readFileSync(known)).page;
  ok('the screen after it is the same, dot by dot', screen == wanted, `${screen}, not ${wanted}`);
  ok('no errors on the page', !b.errors.length, b.errors.join('\n'));
  const lines = report.split('\n').filter(l => /^(Browser|Graphics|Waiting for|Engine|WebAssembly|Sound|Screen|Speed|Work for|Graphics chip):/.test(l));
  console.log([...new Set(lines)].map(l => '     ' + l).join('\n'));
}

// How many different colours the game's part of a screenshot has. A picture that never arrived has one. The browser reads
// its own screenshot, so nothing else is needed for that.
async function colours(file) {
  const image = await createImageBitmap(await (await fetch('data:image/png;base64,' + file)).blob());
  const canvas = new OffscreenCanvas(image.width, image.height).getContext('2d');
  canvas.drawImage(image, 0, 0);
  const { x, y, width, height } = $('stage').getBoundingClientRect();
  const scale = image.width / innerWidth;
  const { data } = canvas.getImageData(x * scale, y * scale, width * scale, height * scale);
  const seen = new Set();
  for (let at = 0; at < data.length; at += 4 * 97) seen.add((data[at] << 16) | (data[at + 1] << 8) | data[at + 2]);
  return seen.size;
}

(async () => {
  const mac = process.platform == 'darwin';
  const chosen = process.argv.slice(2).filter(a => !a.startsWith('--'));
  const server = await L.serve(L.built, Port);
  for (const name of chosen.length ? chosen : ['chrome', 'msedge', ...(mac ? ['safari'] : [])]) {
    let browser;
    try {
      browser = await (name == 'safari' ? safari() : playwright(name));
      await test(name, browser);
    } catch (error) {
      bad++;
      console.log('FAIL', Names[name], String(error.stack || error).slice(0, 1500));
    }
    await browser?.close();
  }
  server.close();
  process.exit(bad ? 1 : 0);
})();
