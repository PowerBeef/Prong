// Prong as an app on this computer. A browser really installs it, in a profile of its own that is gone afterwards:
// - it starts in its own window while the website can't be reached
// - files open with a double click, in that window, whatever it is doing
// - a link to a room opens in it as well
// It also opens the downloaded page straight from the disk.
// app.cjs [chrome] [msedge] [lab]    without a name: Chrome and Edge, and on Linux the browser of the other tests
// The browser's own DevTools protocol does what a hand does in the browser's menu and in the folder with the file. On Windows,
// the test also opens files through the Explorer, as a double click does, and answers the browser's questions. Edge takes
// them no other way there. (Asking Windows to open a file with Prong is not the same: Edge then leaves the file out.)
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { execFile, spawn } = require('child_process');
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

// ---- a hand on Windows ----
const onWindows = process.platform == 'win32';
const powershell = (script, seconds = 60) =>
  new Promise(done => {
    const code = Buffer.from(script, 'utf16le').toString('base64');
    execFile('powershell', ['-NoProfile', '-NonInteractive', '-EncodedCommand', code], { timeout: seconds * 1000 }, (error, said) => done(said.trim() || (error ? 'PowerShell: ' + error.message.slice(-200) : '')));
  });
const picture = called =>
  powershell(`
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $s = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $b = New-Object System.Drawing.Bitmap $s.Width, $s.Height
    [System.Drawing.Graphics]::FromImage($b).CopyFromScreen($s.Left, $s.Top, 0, 0, $b.Size)
    $b.Save('${path.join(L.out, `desktop-${called}.png`)}')`);
// Clicks on a button of the browser's own, not of the page, once it is there. Says its name, or which buttons there were. It has
// to be the mouse, a moment after the question appears: the browsers ignore what could be a mistake or a program.
const press = (wanted, seconds) =>
  powershell(
    `
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    Add-Type -Namespace Hand -Name Mouse -MemberDefinition '
      [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
      [DllImport("user32.dll")] public static extern void mouse_event(uint what, uint x, uint y, uint data, System.UIntPtr more);'
    $element = [System.Windows.Automation.AutomationElement]
    $every = [System.Windows.Automation.Condition]::TrueCondition
    $button = New-Object System.Windows.Automation.PropertyCondition($element::ControlTypeProperty, [System.Windows.Automation.ControlType]::Button)
    $end = (Get-Date).AddSeconds(${seconds})
    do {
      $seen = @()
      foreach ($window in $element::RootElement.FindAll('Children', $every)) {
        if ($window.Current.ClassName -notlike 'Chrome_WidgetWin*') { continue }
        foreach ($b in $window.FindAll('Descendants', $button)) {
          $name = $b.Current.Name
          $seen += $name
          if ($name -match '${wanted}') {
            Start-Sleep -Milliseconds 1200
            $at = $b.Current.BoundingRectangle
            if ($at.IsEmpty) { continue }
            [Hand.Mouse]::SetCursorPos($at.X + $at.Width / 2, $at.Y + $at.Height / 2) | Out-Null
            Start-Sleep -Milliseconds 100
            [Hand.Mouse]::mouse_event(2, 0, 0, 0, [System.UIntPtr]::Zero)
            [Hand.Mouse]::mouse_event(4, 0, 0, 0, [System.UIntPtr]::Zero)
            Start-Sleep -Milliseconds 500
            Write-Output "pressed $name"
            exit
          }
        }
      }
      Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $end)
    Write-Output ('not there, only: ' + (($seen | Select-Object -Unique) -join ', '))`,
    seconds + 60
  );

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
  let uninstall = async () => {};
  const hear = p => p.on('pageerror', e => errors.push(String(e.stack || e).slice(0, 400)));
  context.pages().forEach(hear);
  context.on('page', hear);
  // counts what the browser hands over
  await context.addInitScript(() => {
    window.launches = [];
    const consume = window.LaunchQueue?.prototype.setConsumer;
    if (!consume) return;
    LaunchQueue.prototype.setConsumer = function (take) {
      return consume.call(this, launch => {
        launches.push(launch);
        return take(launch);
      });
    };
  });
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
    uninstall = () => ask('uninstall'); // or Windows would ask which browser's Prong a file is for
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
    // The first time, Edge on Windows asks where it may put the app. That covers a part of Prong until it is answered.
    if (onWindows && name == 'msedge') {
      const answer = await press('^Don.t allow$', 20);
      console.log('     Edge asks where it may put Prong:', answer);
      if (!answer.startsWith('pressed')) await powershell(`(New-Object -ComObject WScript.Shell).SendKeys('{ESC}')`);
      await wait(1000);
      await picture('msedge-asked');
    }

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
    const arrivals = async () => (await Promise.all(windows().map(p => p.evaluate(() => launches.length).catch(() => 0)))).reduce((a, b) => a + b, 0);
    let asked = 0;
    const doubleClick = async at => {
      const before = await arrivals();
      spawn('explorer.exe', [at], { stdio: 'ignore', detached: true }).unref();
      if (!asked++) {
        await wait(5000);
        await picture(name + '-file');
      }
      // the browser asks whether Prong may open the file
      let answer = '';
      for (let i = 0; i < 10 && (await arrivals()) <= before; i++) answer = await press('^Open$', 3);
      if ((await arrivals()) > before) return;
      await picture(`${name}-file-${asked}`);
      console.log('     no file arrives. The browser asks:', answer);
    };
    const open = at => (onWindows && name == 'msedge' ? doubleClick(at) : ask('launchFilesInApp', { files: [at] }));
    const plays = (p, called) => p.waitForFunction(n => Player.game?.name == n && Player.running && Player.stat?.fps > 0, called, { timeout: 120000 }).then(() => true, () => false);
    const state = p => p.evaluate(() => [Player.game?.name, Player.running, games.map(g => g.name).join(), $('toast').textContent, $('sheet').open && $('sheet').innerText.slice(0, 200)]);

    const hearToasts = p =>
      p.evaluate(() => {
        window.toasts = [];
        new MutationObserver(() => toasts.push($('toast').textContent)).observe($('toast'), { childList: true, characterData: true, subtree: true });
      });
    const told = what => app.waitForFunction(what => toasts.some(t => t.includes(what)), what, { timeout: 20000 }).then(() => true, () => false);
    await hearToasts(app);

    await open(quilt);
    ok('a double click on a game adds it and plays it', await plays(app, 'Quilt'), [windows().length, await state(app)]);
    await app.evaluate(() => menu());
    await app.waitForFunction(() => $('sheet').open && !Player.running);
    await open(quilt);
    ok('  the same one again goes back to the game', (await plays(app, 'Quilt')) && !(await app.evaluate(() => $('sheet').open)), await state(app));
    await open(broken);
    ok('  a file that is no game says so, and the game goes on', (await told('not a Nintendo 64 cartridge')) && (await app.evaluate(() => Player.running && Player.game.name == 'Quilt')), await state(app));
    await open(robin);
    const kept = (await plays(app, 'Robin')) && (await app.evaluate(async () => !!(await momentOf(games.find(g => g.name == 'Quilt')))));
    ok('  another one takes its place, and the moment in the first is kept', kept, await state(app));
    ok('  all in one window', windows().length == 1, windows().length);

    await app.evaluate(() => {
      window.before = Net.room;
      Net.room = { stop() {} };
    });
    await open(quilt);
    const heard = (await told('This game goes on')) && (await told('Quilt is in your library'));
    ok('  nobody is taken out of a game with others', heard && (await app.evaluate(() => Player.running && Player.game.name == 'Robin')), await state(app));
    await app.evaluate(() => {
      Net.room = window.before;
    });

    // ---- a link to a room ----
    // Edge on Windows can hold such a link back for half a minute when it comes from the protocol, and then says that it gave up.
    const from = Date.now();
    const sent = ask('launch', { url: home + '#join-ABCDEF' }).catch(() => {});
    const joins = await app.waitForFunction(() => /Joining/.test($('sheet').innerText) || $('roomCode')?.value == 'ABCDEF', null, { timeout: 90000 }).then(() => true, () => false);
    ok('a link to a room opens in the same window', joins && windows().length == 1, await state(app));
    if (Date.now() - from > 10000) console.log(`     after ${Math.round((Date.now() - from) / 1000)} s`);
    await sent;

    // ---- opened by a file ----
    await app.close();
    app = await opened(() => open(robin));
    app = windows().at(-1);
    ok('a double click on a game also opens Prong, and goes on where the game was left', (await plays(app, 'Robin')) && (await app.evaluate(() => Launch.installed())), app && (await state(app)));
    await app.close();
    if (onWindows && name != 'msedge') {
      app = await opened(() => doubleClick(quilt));
      ok('  and so it does from the Explorer', app && (await plays(app, 'Quilt')), app && (await state(app)));
      await app?.close();
    }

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
    await Promise.race([uninstall().catch(() => {}), wait(10000)]);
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
