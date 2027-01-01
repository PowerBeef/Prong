// Prong as an app on this computer. A browser really installs it, in a profile of its own that is gone afterwards:
// - it starts in its own window while the website can't be reached
// - files open with a double click, in that window, whatever it is doing
// - a link to a room opens in it as well
// It also opens the downloaded page straight from the disk.
// app.cjs [chrome] [msedge] [lab]    without a name: Chrome and Edge, and on Linux the browser of the other tests
// The browser's own DevTools protocol does what a hand does in the browser's menu and in the folder with the file. On Windows,
// where Edge refuses files that come from the protocol, the file is opened with the very command that Windows has for a double
// click, and the browser's questions are answered as a hand would.
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { execFile, execFileSync, spawn } = require('child_process');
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
const windowsToo = process.platform == 'win32';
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
// Presses a button of the browser's own, not of the page, once it is there. Says its name, or which buttons there were.
const press = (wanted, seconds) =>
  powershell(
    `
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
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
            try {
              $b.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
              $r = $b.Current.BoundingRectangle; Write-Output "pressed $name in <$($window.Current.Name)> $($window.Current.ClassName) parent <$([System.Windows.Automation.TreeWalker]::ControlViewWalker.GetParent($b).Current.Name)> at $($r.X),$($r.Y) $($r.Width)x$($r.Height) off $($b.Current.IsOffscreen) enabled $($b.Current.IsEnabled)"
            } catch { Write-Output "could not press $name" }
            exit
          }
        }
      }
      Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $end)
    Write-Output ('not there, only: ' + (($seen | Select-Object -Unique) -join ', '))`,
    seconds + 60
  );
// The programs that Windows has for such a file. Chrome registers a command with the profile in it, Edge an app package.
function programsFor(ending) {
  const look = (key, ...more) => {
    try {
      return execFileSync('reg', ['query', 'HKCU\\Software\\Classes\\' + key, ...more], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
    } catch {
      return '';
    }
  };
  const programs = [...look(ending + '\\OpenWithProgids').matchAll(/^ {4}(.+?) {4}REG_/gm)].map(m => m[1]);
  return programs.map(program => ({ program, command: look(program + '\\shell\\open\\command', '/ve').match(/REG_(?:EXPAND_)?SZ\s+(.+)/)?.[1].trim() }));
}
// What the desktop does for a double click: Windows opens the file with that program. Says nothing if Windows is content.
const doubleClick = (file, program) =>
  powershell(`
    Add-Type -TypeDefinition '
      using System;
      using System.Runtime.InteropServices;
      public static class Desktop {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        struct Info {
          public int size; public uint mask; public IntPtr window; public string verb; public string file; public string more; public string folder; public int show;
          public IntPtr instance; public IntPtr list; public string program; public IntPtr key; public uint hotKey; public IntPtr icon; public IntPtr process;
        }
        [DllImport("shell32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool ShellExecuteEx(ref Info info);
        public static int Open(string file, string program) {
          Info info = new Info();
          info.size = Marshal.SizeOf(typeof(Info));
          info.mask = 0x1 | 0x100 | 0x400; // with this program, finished on return, no message boxes
          info.file = file;
          info.program = program;
          info.show = 1;
          return ShellExecuteEx(ref info) ? 0 : Marshal.GetLastWin32Error();
        }
      }'
    $code = [Desktop]::Open('${file}', '${program}')
    if ($code) { Write-Output "Windows says $code" }`);

async function test(name) {
  const folder = fs.mkdtempSync(path.join(fs.realpathSync.native(os.tmpdir()), 'prong-app-'));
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
  await context.addInitScript(() => {
    window.launches = [];
    const consume = window.LaunchQueue?.prototype.setConsumer;
    if (consume)
      LaunchQueue.prototype.setConsumer = function (f) {
        return consume.call(this, launch => {
          launches.push([launch.targetURL, launch.files?.length]);
          return f(launch);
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
    if (windowsToo && name == 'msedge') {
      const answer = await press('^Allow$', 20);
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
    let program;
    let shots = 0;
    const launches = async () => (await Promise.all(windows().map(p => p.evaluate(() => window.launches || []).catch(() => [])))).flat();
    const open = async at => {
      if (!windowsToo) return ask('launchFilesInApp', { files: [at] });
      if (!program) {
        const known = programsFor('.z64');
        program = known.find(p => (name == 'msedge' ? p.program.startsWith('AppX') : p.command?.includes(path.basename(folder))))?.program;
        ok('Windows knows Prong for a double click on a game', program, known);
      }
      const before = (await launches()).length;
      const said = [await doubleClick(at, program)];
      // The browser may ask whether the app may open files.
      for (let i = 0; i < 5 && (await launches()).length <= before; i++) said.push(await press('^(Open|Allow)$', 1));
      if (windowsToo) await picture(`${name}-${++shots}-${path.basename(at)[0]}`);
      console.log('     ', path.basename(at), JSON.stringify(said).slice(0, 700), JSON.stringify((await launches()).slice(before)));
    };
    const plays = (p, called) => p.waitForFunction(n => Player.game?.name == n && Player.running && Player.stat?.fps > 0, called, { timeout: 25000 }).then(() => true, () => false);
    const state = p => p.evaluate(() => [Player.game?.name, Player.running, games.map(g => g.name).join(), $('toast').textContent, $('sheet').open && $('sheet').innerText.slice(0, 200)]);

    const hearToasts = p =>
      p.evaluate(() => {
        window.toasts = [];
        new MutationObserver(() => toasts.push($('toast').textContent)).observe($('toast'), { childList: true, characterData: true, subtree: true });
      });
    const told = what => app.waitForFunction(what => toasts.some(t => t.includes(what)), what, { timeout: 20000 }).then(() => true, () => false);
    await hearToasts(app);

    await open(quilt);
    const first = await plays(app, 'Quilt');
    if (windowsToo && !first) await picture(name + '-file-later');
    ok('a double click on a game adds it and plays it', first, [windows().length, await state(app)]);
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
    const refused = await ask('launch', { url: home + '#join-ABCDEF' }).then(() => '', e => e.message); // Edge can wait for a page that is already there
    const joins = await app.waitForFunction(() => /Joining ABCDEF/.test($('sheet').innerText) || $('roomCode')?.value == 'ABCDEF', null, { timeout: 30000 }).then(() => true, () => false);
    ok('a link to a room opens in the same window', joins && windows().length == 1, [refused, await state(app)]);

    // ---- opened by a file ----
    await app.close();
    app = await opened(() => open(robin));
    app = windows().at(-1);
    ok('a double click on a game also opens Prong, and goes on where the game was left', (await plays(app, 'Robin')) && (await app.evaluate(() => Launch.installed())), app && (await state(app)));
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
