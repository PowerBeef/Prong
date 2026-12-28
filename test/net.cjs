const L = require('./lib.cjs'), U = require('./ui.cjs'), B = require('./broker.cjs'); const N = +process.argv[2] || 2, seconds = +process.argv[3] || 12;
(async () => {
  const s = await L.serve(), k = await B.start(8899), b = await L.launch(), pages = [];
  for (let i = 0; i < N; i++) { const c = await b.newContext(L.phone.landscape), p = await c.newPage(); L.watch(p, 'P' + (i + 1)); await p.goto('http://localhost:8123/'); await p.evaluate(i => { settings.brokers = ['ws://localhost:8899/']; settings.name = ['Ana', 'Bilal', 'Chloe', 'Dov'][i]; }, i); pages.push(p); }
  const [host, ...guests] = pages, t0 = Date.now(); await host.tap('#playTogether'); await host.tap('[data-do=host]'); await host.waitForSelector('.code', { timeout: 15000 }); const code = (await host.textContent('.code')).trim(); console.log('code', code, Date.now() - t0, 'ms'); await host.screenshot({ path: L.out + '/n1.png' });
  for (const g of guests) { await g.tap('#playTogether'); await g.fill('#roomCode', code); await g.screenshot({ path: L.out + '/n0.png' }); await g.tap('[data-do=join]'); }
  const t1 = Date.now(); await host.waitForFunction(n => Net.room.live().filter(p => p.info.game).length == n, N - 1, { timeout: 30000 }); console.log('connected after', Date.now() - t1, 'ms'); await host.waitForTimeout(400); await host.screenshot({ path: L.out + '/n2.png' }); await guests[0].screenshot({ path: L.out + '/n3.png' });
  const t2 = Date.now(); await host.tap('[data-do=go]'); await Promise.all(pages.map(p => p.waitForFunction(() => Net.playing && Player.running, null, { timeout: 60000 }))); console.log('playing after', Date.now() - t2, 'ms');
  for (let i = 0; i < seconds; i++) { for (const [j, p] of pages.entries()) await p.evaluate(([i, j]) => { const v = [0x10000000, 0, 0x80000000, 0][i % 4] | ((i * 37 + j * 50) % 140 - 70 & 255) << 8 | ((i * 53 + j * 90) % 140 - 70 & 255); Pads.send(0, v >>> 0); }, [i, j]); await host.waitForTimeout(1000); }
  for (const p of pages) console.log(await p.evaluate(() => JSON.stringify({ stat: Player.stat, hint: document.getElementById('hint').textContent, link: document.getElementById('link').textContent })));
  await Promise.all(pages.slice(0, 2).map((p, i) => U.shot(p, 'n' + (4 + i)))); await b.close(); s.close(); k.close(); process.exit(0);
})().catch(e => { console.log(String(e.stack || e).slice(0, 900)); process.exit(1); });
