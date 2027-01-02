// Which build is which: the report, the one-minute check, moments kept by another build, and rooms where builds differ.
const fs = require('fs');
const path = require('path');
const L = require('./lib.cjs');
const B = require('./broker.cjs');

let bad = 0;
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : seen);
};

(async () => {
  // the same page as another build would have made it: older, and with another engine
  const html = fs.readFileSync(L.light(), 'utf8');
  const build = JSON.parse(/id="build">(.*?)</.exec(html)[1]);
  const other = { ...build, page: '0000000', engine: '1111111', time: '2026-01-01T00:00Z' };
  const old = path.join(L.out, 'older.html');
  fs.writeFileSync(old, html.replace(JSON.stringify(build).replace(/":/g, '": ').replace(/,"/g, ', "'), JSON.stringify(other)));
  const servers = [await L.serve(L.built, 8331), await L.serve(L.light(), 8332), await L.serve(old, 8333)];
  const browser = await L.launch();
  const open = async (port, way = L.phone.portrait) => {
    const context = await browser.newContext(way);
    if (port == 8331) await context.grantPermissions(['clipboard-read', 'clipboard-write']);
    const p = await context.newPage();
    p.on('pageerror', e => {
      bad++;
      console.log('PAGEERROR', String(e.stack || e).slice(0, 400));
    });
    await p.goto(`http://localhost:${port}/`);
    await p.waitForSelector('#play');
    p.runs = () => p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 120000 });
    p.sheet = () => p.evaluate(() => ($('sheet').open ? $('sheet').innerText : ''));
    return p;
  };

  let p = await open(8331);
  await p.evaluate(() => reportSheet());
  ok('the report opens before any game has run', /Play a game for a minute/.test(await p.sheet()));
  await p.tap('#sheet button[value=close]');
  await p.tap('#play');
  await p.runs();
  await p.waitForTimeout(6000);
  await p.tap('#openMenu');
  await p.tap('[data-do=settings]');
  const about = await p.evaluate(() => $('sheetBody').textContent);
  ok('Settings name the build', about.includes(`Prong ${build.version}, built on `) && about.includes(build.page));
  await p.tap('[data-do=report]');
  await p.waitForSelector('[data-do=copy]');
  await p.tap('[data-do=copy]');
  await p.waitForTimeout(500);
  const report = await p.evaluate(() => navigator.clipboard.readText());
  const wanted = ['Prong', 'Browser', 'Graphics', 'Waiting for graphics', 'Engine', 'WebAssembly', 'Sound', 'Screen', 'Storage', 'Offline copy'];
  wanted.push('Game', 'Speed', 'Work for one picture', 'Pictures lost', 'Longest standstill', 'Code translated', 'Processor stops');
  wanted.push('RSP code looked up', 'Waits for the graphics', 'Sent to the graphics', 'Memory', 'Graphics lost');
  const missing = wanted.filter(w => !new RegExp(`^${w}: .*\\w`, 'm').test(report));
  ok('a copied report holds every line', !missing.length && !/undefined|NaN|null/.test(report), missing.join() + report);
  await p.evaluate(() => {
    sheet.closed = null;
    closeSheet();
    return leave();
  });
  await p.evaluate(() => reportSheet());
  await p.tap('[data-do=check]');
  await p.waitForFunction(() => parseFloat($('checkBar')?.style.width) > 2, null, { timeout: 60000 });
  await p.tap('#sheet button[value=close]');
  await p.waitForTimeout(500);
  await p.tap('#play');
  await p.runs();
  ok('the check can be left half way, and a game runs after it', !(await p.evaluate(() => Report.check)));
  await p.evaluate(() => leave());
  await p.evaluate(() => reportSheet());
  await p.tap('[data-do=check]');
  await p.waitForFunction(() => Report.check, null, { timeout: 400000 });
  await p.waitForTimeout(300);
  ok('the one-minute check gives the reference result', /the same as the reference at all 6 stops/.test(await p.sheet()), await p.sheet());
  const wrong = await p.evaluate(() => {
    Report.check.sums[3] ^= 1;
    return Report.checked()[0][1];
  });
  ok('  and tells where a result differs', wrong == 'different at stop 4 of 6', wrong);
  await p.context().close();

  p = await open(8332);
  await p.tap('#play');
  await p.runs();
  await p.evaluate(() => leave());
  const kept = await p.evaluate(async () => {
    const s = await Store.get('states', 'swirlwind:auto');
    await Store.put('states', 'swirlwind:auto', { ...s, states: 'deadbeef' });
    await showLibrary();
    window.loads = [];
    const call = Engine.call;
    Engine.call = function (t, m, x) {
      if (t == 'load') loads.push(!!m.state);
      return call.call(this, t, m, x);
    };
    return s;
  });
  ok('a kept moment knows its build', kept.build == build.page && kept.states == build.states, JSON.stringify([kept.build, kept.states]));
  await p.tap('#more');
  await p.waitForSelector('#sheet[open] [data-do=play]');
  ok('one from another version is recognised before it is opened', /kept by another version of Prong/.test(await p.sheet()));
  await p.evaluate(() => (Player.stat = null));
  await p.tap('[data-do=play]');
  await p.runs();
  const after = await p.evaluate(async () => [String(loads), $('toast').textContent, !!(await Store.get('states', 'swirlwind:old'))]);
  ok('  the game starts without trying it, says so and puts it aside', after[0] == 'false' && /another version/.test(after[1]) && after[2], after.join());
  await p.context().close();

  const broker = await B.start(8899);
  const [host, guest, same] = [await open(8332), await open(8333), await open(8332)];
  for (const [i, q] of [host, guest, same].entries())
    await q.evaluate(i => {
      settings.brokers = ['ws://localhost:8899/'];
      settings.name = ['Ann', 'Bob', 'Cy'][i];
    }, i);
  await host.tap('#playTogether');
  await host.tap('[data-do=host]');
  await host.waitForSelector('.code', { timeout: 15000 });
  const code = (await host.textContent('.code')).trim();
  const join = async q => {
    await q.tap('#playTogether');
    await q.fill('#roomCode', code);
    await q.tap('[data-do=join]');
  };
  await join(guest);
  await host.waitForFunction(() => Net.room.live().some(p => p.info.name), null, { timeout: 60000 });
  await guest.waitForSelector('[data-do=update]', { timeout: 10000 }).catch(() => {});
  ok('the older page is told to update', /Your Prong is older than the one Ann has/.test(await guest.sheet()), await guest.sheet());
  const lobby = await host.sheet();
  ok('the host sees why Bob is not ready, and cannot start', /Bob has an older version/.test(lobby) && (await host.isDisabled('[data-do=go]')), lobby);
  const forced = await host.evaluate(() => Net.start(Net.game).then(() => 'started', e => e.message));
  ok('  not even by force', /Nobody else is ready/.test(forced), forced);
  await host.evaluate(() => Net.room.broadcast({ k: 'start', game: 'swirlwind', order: [Net.room.id, Net.room.live()[0].id], engine: Build.engine }));
  await guest.waitForTimeout(500);
  const refused = await guest.evaluate(() => [Net.playing, $('toast').textContent]);
  ok('  and a start that arrives anyway is refused', !refused[0] && /another version of Prong/.test(refused[1]), refused.join());
  await join(same);
  await host.waitForFunction(() => Net.room.live().filter(p => p.info.game && sameEngine(p)).length == 1, null, { timeout: 60000 });
  await host.tap('[data-do=go]');
  await Promise.all([host, same].map(q => q.waitForFunction(() => Net.playing && Player.running, null, { timeout: 90000 })));
  ok('those with the same build play', (await host.evaluate(() => Net.order.length)) == 2 && !(await guest.evaluate(() => Net.playing)));

  await browser.close();
  broker.close();
  for (const s of servers) s.close();
  process.exit(bad ? 1 : 0);
})().catch(e => {
  console.log('FAIL', String(e.stack || e).slice(0, 900));
  process.exit(1);
});
