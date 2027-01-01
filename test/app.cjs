// Prong as an app on this computer. A browser really installs it, in a profile of its own that is gone afterwards:
// - it starts in its own window while the website can't be reached
// - files open with a double click, in that window, whatever it is doing
// - a link to a room opens in it as well
// It also opens the downloaded page straight from the disk.
// app.cjs [chrome] [msedge] [lab]    without a name: Chrome and Edge, and on Linux the browser of the other tests
// The browser's own DevTools protocol does what a hand does in the browser's menu and in the folder with the file.
// Edge on Windows refuses the part with the file. There, Prong gets the file without the double click, so what Prong does with it
// is tested and what Edge does isn't. The test also opens the file as Windows does, and only tells what came of it.
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { execFileSync, spawn } = require('child_process');
const { pathToFileURL } = require('url');
const { chromium } = require('playwright');
const B = require('./broker.cjs');
const L = require('./lib.cjs');

const Port = 8410;
const Broker = 8411;
const home = `http://localhost:${Port}/Prong/`;
const manifestId = home;
const docs = path.join(__dirname, '../docs');
const Types = { html: 'text/html', js: 'application/javascript', png: 'image/png', webmanifest: 'application/manifest+json' };
const wait = ms => new Promise(done => setTimeout(done, ms));
let bad = 0;
let down = false; // the website and everything else can't be reached
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : JSON.stringify(seen)?.slice(0, 600));
};

// An installed app needs real windows. Linux gets a screen that nobody sees.
async function screen() {
  if (process.platform != 'linux' || process.env.DISPLAY) return null;
  const x = spawn('Xvfb', ['-displayfd', '3', '-screen', '0', '1400x900x24'], { stdio: ['ignore', 'ignore', 'ignore', 'pipe'] });
  const number = await new Promise((done, fail) => {
    x.stdio[3].once('data', d => done(String(d).trim()));
    x.once('error', fail);
    x.once('exit', () => fail(new Error('Xvfb ended')));
  });
  process.env.DISPLAY = ':' + number;
  return x;
}

// What Windows does for a double click on a file of an installed app. Edge may ask first, so Enter answers it after a while.
// Two pictures of the screen show what there was to see. Says how far it got.
async function asWindows(profile, file, arrived) {
  const shell = command => execFileSync('powershell', ['-NoProfile', '-Command', command], { stdio: 'ignore', timeout: 30000 });
  const picture = n => {
    const to = path.join(L.out, `desktop-edge-file-${n}.png`);
    shell(
      `Add-Type -AssemblyName System.Windows.Forms,System.Drawing; $s = [Windows.Forms.SystemInformation]::VirtualScreen; $b = New-Object Drawing.Bitmap $s.Width,$s.Height; ` +
        `[Drawing.Graphics]::FromImage($b).CopyFromScreen($s.Left, $s.Top, 0, 0, $b.Size); $b.Save('${to}')`
    );
  };
  const id = [...crypto.createHash('sha256').update(manifestId).digest().subarray(0, 16)].map(b => String.fromCharCode(97 + (b >> 4), 97 + (b & 15))).join('');
  const edge = [process.env['ProgramFiles(x86)'], process.env.ProgramFiles].map(p => path.join(p || '', 'Microsoft/Edge/Application/msedge.exe')).find(fs.existsSync);
  if (!edge) return 'Edge is somewhere else';
  spawn(edge, [`--user-data-dir=${profile}`, '--profile-directory=Default', `--app-id=${id}`, file], { stdio: 'ignore', detached: true }).unref();
  const comes = async ms => {
    for (let i = 0; i < ms / 500; i++, await wait(500)) if (await arrived()) return true;
    return false;
  };
  if (await comes(10000)) return 'the file arrives';
  picture(1);
  shell(`(New-Object -ComObject WScript.Shell).SendKeys('{ENTER}')`);
  const late = await comes(10000);
  picture(2);
  return late ? 'the file arrives after a question, which Enter answered' : 'the file does not arrive by itself. The pictures of the screen show why';
}

async function test(name) {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'prong-app-'));
  const profile = path.join(folder, 'profile');
  const context = await chromium.launchPersistentContext(profile, {
    headless: false,
    viewport: null,
    ...(name != 'lab' ? { channel: name } : process.env.CHROME ? { executablePath: process.env.CHROME } : { channel: 'chromium' }),
    args: ['--enable-unsafe-webgpu', '--ignore-gpu-blocklist', '--window-size=1300,820', ...(name == 'lab' ? ['--use-webgpu-adapter=swiftshader', '--enable-features=Vulkan'] : [])],
  });
  const errors = [];
  const hear = p => p.on('pageerror', e => errors.push(String(e.stack || e).slice(0, 400)));
  context.pages().forEach(hear);
  context.on('page', hear);
  console.log(`\n${name} ${context.browser()?.version()}`);
  try {
    // ---- in the browser ----
    const tab = context.pages()[0];
    down = false;
    await tab.goto(home);
    await tab.waitForSelector('#play');
    await tab.evaluate(() => navigator.serviceWorker.ready.then(() => true));
    const offered = await tab.waitForFunction(() => !!Launch.offer, null, { timeout: 20000 }).then(() => true, () => false);
    ok('the browser offers to install it, and the library passes that on', offered && /Install Prong/.test(await tab.evaluate(() => $('ready').innerText)), await tab.evaluate(() => $('ready').innerText));
    await tab.evaluate(() => settingsSheet());
    ok('  and so do the settings', await tab.evaluate(() => !!$('sheet').querySelector('[data-do=install]')));
    await tab.evaluate(port => {
      closeSheet();
      settings.brokers = [`ws://localhost:${port}/`];
      return settings.save();
    }, Broker);

    // ---- installed ----
    const steer = await context.newCDPSession(tab);
    const ask = (method, more) => steer.send('PWA.' + method, { manifestId, ...more });
    await ask('install');
    await ask('changeAppUserSettings', { displayMode: 'standalone' }); // what the browser's own question does
    const { fileHandlers } = await ask('getOsAppState');
    const ends = fileHandlers.flatMap(h => h.accepts.flatMap(a => a.fileExtensions)).sort();
    ok('it is installed, with the three kinds of cartridge files', ends.join() == '.n64,.v64,.z64', fileHandlers);

    await tab.goto('about:blank');
    down = true;
    const windows = () => context.pages().filter(p => p.url().startsWith(home));
    const opened = async f => {
      const before = windows().length;
      await f();
      for (let i = 0; i < 60 && windows().length == before; i++) await wait(250);
      const p = windows().at(-1);
      await p?.waitForSelector('#play', { state: 'attached', timeout: 30000 });
      return p;
    };
    let app = await opened(() => ask('launch'));
    const own = await app.evaluate(() => {
      const shown = $('ready').innerText;
      settingsSheet();
      const says = $('sheet').innerText;
      closeSheet();
      return [matchMedia('(display-mode:standalone)').matches, Launch.installed(), /Prong is installed/.test(says), !/Install Prong/.test(says + shown)];
    });
    ok('it starts without a connection, in its own window', own.every(Boolean), own);

    // ---- files ----
    const file = (called, change) => {
      const rom = Buffer.from(fs.readFileSync(path.join(__dirname, '../demo/bumper.z64')));
      change(rom);
      const at = path.join(folder, called);
      fs.writeFileSync(at, rom);
      return at;
    };
    const quilt = file('Quilt (USA).z64', rom => (rom[0x20] = 81));
    const robin = file('Robin.v64', rom => {
      rom[0x20] = 82;
      rom.swap16(); // the other byte order
    });
    const broken = path.join(folder, 'Broken.z64');
    fs.writeFileSync(broken, 'not a game');
    let clicks = true;
    const open = async (...files) => {
      if (clicks)
        try {
          return await ask('launchFilesInApp', { files });
        } catch (error) {
          if (name != 'msedge' || process.platform != 'win32' || !/Failed to launch/.test(error.message)) throw error;
          clicks = false;
          const came = await asWindows(profile, files[0], async () => {
            for (const p of windows()) if (await p.evaluate(() => games.length > 0).catch(() => false)) return true;
          }).catch(e => String(e.message || e).slice(0, 200));
          console.log(`     Edge on Windows refuses a double click from a test. As Windows does it: ${came}`);
          console.log('     From here on, Prong gets the files without one');
          for (const p of windows()) if (p != app) await p.close();
        }
      if (!windows().length) app = await opened(() => ask('launch'));
      const list = files.map(f => [path.basename(f), fs.readFileSync(f).toString('base64')]);
      await app.evaluate(async list => {
        const files = await Promise.all(list.map(async ([name, data]) => new File([await (await fetch('data:;base64,' + data)).arrayBuffer()], name)));
        Launch.open(files).catch(oops);
      }, list);
    };
    const plays = (p, called) => p.waitForFunction(n => Player.game?.name == n && Player.running && Player.stat?.fps > 0, called, { timeout: 120000 }).then(() => true, () => false);
    const state = p => p.evaluate(() => [Player.game?.name, Player.running, games.map(g => g.name).join(), $('toast').textContent, $('sheet').open && $('sheet').innerText.slice(0, 200)]);

    await open(quilt);
    const how = clicks ? 'a double click on a game' : 'being handed a game';
    ok(how + ' adds it and plays it', await plays(app, 'Quilt'), await state(app));
    await app.evaluate(() => menu());
    await app.waitForFunction(() => $('sheet').open && !Player.running);
    await open(quilt);
    ok('  the same one again goes back to the game', (await plays(app, 'Quilt')) && !(await app.evaluate(() => $('sheet').open)), await state(app));
    await open(broken);
    const told = await app.waitForFunction(() => /not a Nintendo 64 cartridge/.test($('toast').textContent), null, { timeout: 20000 }).then(() => true, () => false);
    ok('  a file that is no game says so, and the game goes on', told && (await app.evaluate(() => Player.running && Player.game.name == 'Quilt')), await state(app));
    await open(robin);
    const kept = (await plays(app, 'Robin')) && (await app.evaluate(async () => !!(await momentOf(games.find(g => g.name == 'Quilt')))));
    ok('  another one takes its place, and the moment in the first is kept', kept, await state(app));
    ok('  all in one window', windows().length == 1, windows().length);

    await app.evaluate(() => {
      window.before = Net.room;
      Net.room = { stop() {} };
    });
    await open(quilt);
    await app.waitForFunction(() => /This game goes on/.test($('toast').textContent), null, { timeout: 20000 }).catch(() => {});
    ok('  nobody is taken out of a game with others', await app.evaluate(() => Player.running && Player.game.name == 'Robin' && /Quilt is in your library/.test($('toast').textContent)), await state(app));
    await app.evaluate(() => {
      Net.room = window.before;
    });

    // ---- a link to a room ----
    await ask('launch', { url: home + '#join-ABCDEF' });
    const joins = await app.waitForFunction(() => /Joining ABCDEF/.test($('sheet').innerText) || $('roomCode')?.value == 'ABCDEF', null, { timeout: 30000 }).then(() => true, () => false);
    ok('a link to a room opens in the same window', joins && windows().length == 1, await state(app));

    // ---- opened by a file ----
    await app.close();
    app = await opened(() => open(robin));
    app = windows().at(-1);
    ok(how + ' also opens Prong, and goes on where the game was left', (await plays(app, 'Robin')) && (await app.evaluate(() => Launch.installed())), app && (await state(app)));
    await app.close();

    // ---- from the disk ----
    const disk = path.join(folder, 'My games é', 'Prong.html');
    fs.mkdirSync(path.dirname(disk));
    fs.copyFileSync(L.light(), disk);
    await tab.goto(pathToFileURL(disk).href);
    await tab.click('#play');
    ok('the downloaded page works straight from the disk', await plays(tab, 'Bumper Stars'), await state(tab));
    await tab.evaluate(() => leave());
    await tab.reload();
    await tab.waitForSelector('#play');
    ok('  and remembers the game', (await tab.textContent('#play')) == 'Continue', await tab.textContent('#play'));
    ok('no errors on the page', !errors.length, errors);
  } finally {
    await Promise.race([context.close(), wait(30000)]);
    fs.rmSync(folder, { recursive: true, force: true, maxRetries: 5, retryDelay: 500 });
  }
}

(async () => {
  const page = L.asPhones(fs.readFileSync(L.light(path.join(docs, 'index.html')), 'utf8'));
  const server = http.createServer((q, r) => {
    if (down) return q.socket.destroy();
    const name = q.url.split('?')[0].slice('/Prong/'.length) || 'index.html';
    const file = path.join(docs, name);
    if (!q.url.startsWith('/Prong/') || !fs.existsSync(file)) return r.writeHead(404).end();
    r.writeHead(200, { 'content-type': Types[name.split('.').pop()] || 'text/plain' });
    r.end(name == 'index.html' ? page : fs.readFileSync(file));
  });
  await new Promise(done => server.listen(Port, done));
  const broker = await B.start(Broker);
  const x = await screen();
  const names = process.argv.slice(2);
  for (const name of names.length ? names : process.platform == 'linux' ? ['lab'] : ['chrome', 'msedge'])
    await test(name).catch(error => {
      bad++;
      console.log('FAIL', name, String(error.stack || error).slice(0, 1500));
    });
  x?.kill();
  broker.close();
  server.close();
  process.exit(bad ? 1 : 0);
})();
