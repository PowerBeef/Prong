// Online play over a bad connection: every packet late by a changing amount, some never arriving, and both sides pressing
// buttons all the time. Nobody may drift apart. lag.cjs [players] [seconds], with LAT, JIT (ms, one way) and LOSS (share)
const L = require('./lib.cjs');
const B = require('./broker.cjs');
const players = +process.argv[2] || 2;
const seconds = +process.argv[3] || 25;
const line = { late: +(process.env.LAT || 50), jitter: +(process.env.JIT || 15), loss: +(process.env.LOSS || 0.03) };

(async () => {
  const server = await L.serve(L.light());
  const broker = await B.start(8899);
  const browser = await L.launch();
  const pages = [];
  for (let i = 0; i < players; i++) {
    const page = await (await browser.newContext({ viewport: { width: 400, height: 640 } })).newPage();
    L.watch(page, 'P' + (i + 1));
    await page.goto('http://localhost:8123/');
    await page.evaluate(
      ([i, line]) => {
        settings.brokers = ['ws://localhost:8899/'];
        settings.name = 'P' + (i + 1);
        window.apart = 0;
        window.rolled = 0;
        const { desync, out, stat } = Net;
        Net.desync = m => {
          window.apart++;
          desync.call(Net, m);
        };
        Net.out = m => {
          if (m.fast && Math.random() < line.loss) return;
          setTimeout(() => out.call(Net, m), line.late + Math.random() * line.jitter);
        };
        Net.stat = m => {
          window.rolled = m.net?.rolled || window.rolled;
          stat.call(Net, m);
        };
      },
      [i, line]
    );
    pages.push(page);
  }
  const [host, ...guests] = pages;
  await host.click('#playTogether');
  await host.click('[data-do=host]');
  await host.waitForSelector('.code', { timeout: 15000 });
  const code = (await host.textContent('.code')).trim();
  for (const g of guests) {
    await g.click('#playTogether');
    await g.fill('#roomCode', code);
    await g.click('[data-do=join]');
  }
  await host.waitForFunction(n => Net.room.live().filter(p => p.info.game).length == n, players - 1, { timeout: 60000 });
  await host.click('[data-do=go]');
  await Promise.all(pages.map(p => p.waitForFunction(() => Net.playing && Player.running, null, { timeout: 90000 })));
  const frame = p => p.evaluate(() => Engine.call('netFrame'));
  const from = await frame(host);
  for (let i = 0; i < seconds * 3; i++) {
    for (const [j, p] of pages.entries())
      await p.evaluate(
        ([i, j]) => {
          const button = [0x10000000, 0, 0x80000000, 0, 0, 0][(i + j) % 6];
          Pads.send(0, (button | ((((i * 37 + j * 50) % 140) - 70) & 255) << 8 | ((((i * 53 + j * 90) % 140) - 70) & 255)) >>> 0);
        },
        [i, j]
      );
    await host.waitForTimeout(333);
  }
  const played = (await frame(host)) - from;
  let bad = played < seconds * 10;
  for (const p of pages) {
    const s = await p.evaluate(() => ({ apart, rolled, players: Net.order.length, fps: Player.stat.fps, net: Player.stat.net, playing: Net.playing }));
    if (s.apart || !s.playing || s.players != players || !s.rolled) bad = true;
    console.log(JSON.stringify(s));
  }
  console.log(bad ? 'FAIL' : 'ok  ', `${played} fields together in ${seconds} s`);
  await browser.close();
  server.close();
  broker.close();
  process.exit(bad ? 1 : 0);
})().catch(e => {
  console.log('FAIL', String(e.stack || e).slice(0, 900));
  process.exit(1);
});
