// What a player goes through when something breaks: the graphics device is lost, the engine crashes or hangs, a kept
// moment doesn't open, storage refuses. Every case has to end in a game that runs, and in nothing good being lost.
// failures.cjs [name ...] with the names below
const L = require('./lib.cjs'), B = require('./broker.cjs'), only = process.argv.slice(2); let bad = 0;
// What a group says comes out at its end, since a group may have to be repeated.
let lines = [];
const say = (...words) => lines.push(words.join(' '));
const flush = (before = '') => (lines.forEach(line => console.log(before + line)), (lines = []));
process.on('SIGTERM', () => (flush(), process.exit(1)));
const ok = (what, good, seen = '') => { if (!good) bad++; say(good ? 'ok  ' : 'FAIL', what, good ? '' : seen); };
// A test browser whose graphics are made of software now and then gives a page no more after it lost a device: no adapter,
// an error, or no answer. That is no fault of the page, so the saboteur below watches for it, and a group that failed is
// repeated then with another browser.
let refused = false;
// goes in front of the engine's source, so that a test can break things from outside, in a worker as well as on the page
const saboteur = `{ const wire = new BroadcastChannel('sabotage'), devices = [], ask = GPUAdapter.prototype.requestDevice, find = GPU.prototype.requestAdapter; let trap = false, jam = false, deny = 0;
  const watch = async answer => { const refuse = () => wire.postMessage({ refused: true }), timer = setTimeout(refuse, 8000); try { const it = await answer; if (!it) refuse(); return it; } catch (e) { refuse(); throw e; } finally { clearTimeout(timer); } };
  GPUAdapter.prototype.requestDevice = async function (...a) { const d = await watch(ask.apply(this, a)); devices.push(d); return d; }; GPU.prototype.requestAdapter = function (...a) { return deny > 0 ? (deny--, Promise.resolve(null)) : watch(find.apply(this, a)); };
  const wrap = globalThis.promisingBefore ??= WebAssembly.promising; if (wrap) WebAssembly.promising = f => { const g = wrap(f); return (...a) => { if (trap) { trap = false; return Promise.reject(new WebAssembly.RuntimeError('memory access out of bounds')); } return jam ? new Promise(() => {}) : g(...a); }; };
  wire.onmessage = e => { const m = e.data; if ('deny' in m) deny = m.deny; if (m.trap) trap = true; if (m.jam) jam = true; if (m.lose) devices.at(-1).destroy(); while (m.spin); }; }\n`;
(async () => {
  const servers = { built: await L.serve(L.built, 8301), light: await L.serve(L.light(), 8302) }, launch = () => L.launch(); let b = await launch();
  const open = async (way, page = 'light') => {
    const c = await b.newContext(L.phone.portrait), p = await c.newPage(); p.on('pageerror', e => { bad++; say('PAGEERROR', String(e.stack || e).slice(0, 400)); });
    await p.goto(`http://localhost:${page == 'built' ? 8301 : 8302}/`); await p.waitForSelector('#play');
    await p.evaluate(([way, saboteur]) => { Engine.probe = async () => way == 'worker'; const o = window.unpack; window.unpack = id => id == 'engine' ? text.encode(saboteur + untext.decode(o(id))) : o(id); window.said = []; const t = $('toast'); new MutationObserver(() => said.push(t.textContent)).observe(t, { childList: true, characterData: true, subtree: true }); }, [way, saboteur]);
    await p.exposeFunction('refused', () => (refused = true));
    await p.evaluate(() => { window.wire = new BroadcastChannel('sabotage'); wire.onmessage = e => e.data.refused && window.refused(); });
    p.breakIt = m => p.evaluate(m => wire.postMessage(m), m);
    p.see = () => p.evaluate(() => ({ playing: Player.running, library: !$('library').hidden, sheet: $('sheet').open ? $('sheet').querySelector('h2').textContent : '', hint: $('hint').textContent, said: said.join(' | '), play: $('play')?.textContent }));
    p.start = async () => { await p.evaluate(() => { Player.stat = null; said.length = 0; }); await p.tap('#play'); await p.runs(); }; p.runs = () => p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 120000 });
    p.home = () => p.evaluate(() => leave()).then(() => p.waitForTimeout(400)); p.kept = k => p.evaluate(async k => { const s = await Store.get('states', 'swirlwind:' + k); return s ? s.time : 0; }, k);
    return p;
  };
  const shot = p => p.evaluate(async () => { const t = await Engine.call('shot', { width: 64 }); return t ? t.data.reduce((a, v, i) => i % 4 == 3 ? a : a + v, 0) / (t.data.length * .75) : 0; });
  // breaks something, if told what, and waits until there is a picture after that. Returns how long it took.
  const picture = (p, harm) => p.evaluate(async harm => {
    const t = performance.now(), wait = ms => { if (Engine.broken || performance.now() - t > 60000) throw new Error('no picture: ' + JSON.stringify([Player.running, $('hint').textContent, $('sheet').open && $('sheetBody').textContent, Player.stat, Engine.broken])); return new Promise(r => setTimeout(r, ms)); }; if (harm) { let back = false; const o = Engine.on.graphics; Engine.on.graphics = m => { back = m.state == 'back'; o(m); }; wire.postMessage(harm); while (!back) await wait(20); Engine.on.graphics = o; harm = Math.round(performance.now() - t); }
    for (;;) { const s = await Engine.call('shot', { width: 32 }); if (s?.data.some((v, i) => i % 4 != 3 && v > 60)) return [harm, Math.round(performance.now() - t)]; await wait(30); }
  }, harm);
  const cases = {
    async lost() { // with the real renderer, since it is the picture that has to come back
      for (const way of ['worker', 'page']) {
        const p = await open(way, 'built'); await p.start(); await picture(p); const before = await shot(p);
        for (const [what, deny] of [['at once', 0], ['at the third try', 2]]) {
          const [back, seen] = await picture(p, { deny, lose: true });
          const s = await p.see(); ok(`${way}: new graphics ${what} after ${back} ms, a picture after ${seen} ms`, back < 25000 && s.playing && !s.sheet && !s.hint, JSON.stringify(s));
        }
        await p.tap('#openMenu'); await p.waitForTimeout(300); await p.breakIt({ lose: true }); await p.waitForTimeout(2500); await p.tap('[data-do=resume]'); await p.waitForTimeout(3000); ok(`${way}: lost behind the menu, and there again afterwards`, await shot(p) > before / 3, await shot(p));
        await p.home(); ok(`${way}: leaving still keeps the moment`, (await p.see()).play == 'Continue' && await p.kept('auto')); await p.start(); await p.waitForTimeout(2500); ok(`${way}: the next game has a picture`, await shot(p) > before / 3, await shot(p)); await p.context().close();
      }
      const p = await open('worker'); await p.start(); await p.breakIt({ deny: 99, lose: true }); await p.waitForFunction(() => /Bringing/.test($('hint').textContent)); await p.waitForTimeout(3500); const t = Date.now(); await p.tap('#openMenu'); await p.tap('[data-do=leave]'); await p.waitForFunction(() => !$('library').hidden, null, { timeout: 30000 }); ok(`graphics that stay away: leaving meanwhile takes ${Date.now() - t} ms and keeps the moment`, Date.now() - t < 4000 && await p.kept('auto')); await p.breakIt({ deny: 0 }); await p.start(); await p.breakIt({ deny: 99, lose: true }); await p.waitForSelector('#sheet[open] [data-do=again]', { timeout: 60000 }).catch(() => {}); let s = await p.see(); ok('  waiting it out, the game says so and keeps the moment', s.sheet == 'The game stopped' && await p.kept('auto') && /This moment is kept/.test(await p.textContent('#sheetBody')), JSON.stringify(s)); await p.breakIt({ deny: 0 }); await p.evaluate(() => { Player.stat = null; }); await p.tap('[data-do=again]'); await p.runs(); ok('  and goes on once they are back', true); await p.context().close();
    },
    async online() { // the picture in memory differs after a loss, so whoever had it gets the host's copy, and the host hands out its own
      const k = await B.start(8899), a = await open('page'), c = await open('page'); for (const [i, p] of [a, c].entries()) await p.evaluate(i => { settings.brokers = ['ws://localhost:8899/']; settings.name = 'P' + (i + 1); window.mends = window.apart = 0; const e = Net.enter, d = Net.desync; Net.enter = function (...a) { window.mends++; Player.stat = null; return e.apply(Net, a); }; Net.desync = function (m) { if (m.reason == 'checksum') window.apart++; return d.call(Net, m); }; }, i);
      await a.tap('#playTogether'); await a.tap('[data-do=host]'); await a.waitForSelector('.code', { timeout: 15000 }); const code = (await a.textContent('.code')).trim(); await c.tap('#playTogether'); await c.fill('#roomCode', code); await c.tap('[data-do=join]'); await a.waitForFunction(() => Net.room.live().filter(p => p.info.game).length == 1, null, { timeout: 30000 }); await a.tap('[data-do=go]');
      const both = n => Promise.all([a, c].map(p => p.waitForFunction(n => Net.playing && Player.running && window.mends == n && Player.stat?.net?.frame > 90, n, { timeout: 60000 }))); await both(1);
      // twice in a row, so that packets of a round that lasted a few frames arrive in the next one
      for (const [i, wait] of [[2, 200], [3, 60]]) { await a.evaluate(() => { Net.mending = false; Net.mend(); }); await a.waitForFunction(i => window.mends == i && Player.running && Player.stat, i, { timeout: 30000 }).catch(() => {}); await a.waitForTimeout(wait); } await both(3).catch(() => {}); ok('started again twice: nothing of the round before counts', await a.evaluate(() => apart) + await c.evaluate(() => apart) == 0 && await c.evaluate(() => mends) == 3, JSON.stringify([await a.evaluate(() => [mends, apart]), await c.evaluate(() => [mends, apart])]));
      for (const [i, p, who] of [[4, c, 'the guest'], [5, a, 'the host']]) { await p.breakIt({ lose: true }); await both(i).catch(() => {}); const s = [await a.see(), await c.see()]; ok(`${who} loses the graphics online: both play on in step`, s.every(s => s.playing && !s.sheet && !s.hint) && await a.evaluate(() => window.mends) == i, JSON.stringify(s)); }
      await c.breakIt({ trap: true }); await c.waitForSelector('#sheet[open] [data-do=join]', { timeout: 8000 }).catch(() => {}); ok('the engine of the guest crashes: the way back into the room is offered', (await c.see()).sheet == 'The game stopped', JSON.stringify(await c.see())); await a.waitForTimeout(1500); await a.evaluate(() => { sheet.closed = null; closeSheet(); }); await a.context().close(); await c.context().close(); k.close();
    },
    async hang() {
      for (const [way, how] of [['worker', { spin: true }], ['worker', { jam: true }], ['page', { jam: true }]]) {
        const what = `${way}, ${how.spin ? 'in an endless loop' : 'waiting for ever'}`, p = await open(way); await p.start(); await p.waitForTimeout(500); await p.breakIt(how); await p.waitForTimeout(300); const t = Date.now(); await p.tap('#openMenu'); await p.waitForSelector('#sheet[open] [data-do=leave]', { timeout: 9000 }); await p.tap('[data-do=leave]');
        await p.waitForFunction(() => !$('library').hidden, null, { timeout: 30000 }).catch(() => {}); const ms = Date.now() - t; let s = await p.see(); ok(`${what}: back in the library after ${(ms / 1000).toFixed(1)} s`, s.library && ms < 8000, JSON.stringify(s)); await p.start(); ok('  and the next game runs', (await p.see()).playing); await p.context().close();
      }
      const p = await open('worker'); await p.start(); await p.home(); await p.start(); await p.breakIt({ spin: true }); await p.waitForSelector('#sheet[open] [data-do=again]', { timeout: 20000 }).catch(() => {}); ok('nobody touches anything: the game says that it stopped', (await p.see()).sheet == 'The game stopped', JSON.stringify(await p.see())); await p.evaluate(() => { Player.stat = null; }); await p.tap('[data-do=again]'); await p.runs(); ok('  and goes on from the last kept moment', true); await p.context().close();
    },
    async moment() {
      const p = await open('page'), other = f => p.evaluate(async f => { const s = await Store.get('states', 'swirlwind:auto'), raw = await through(new Uint8Array(s.data), new DecompressionStream('gzip')); await Store.put('states', 'swirlwind:auto', { ...s, data: await new Function('raw', 'pack', 'return (' + f + ')(raw, pack)')(raw, d => through(d, new CompressionStream('gzip'))) }); }, String(f));
      await p.start(); await p.waitForTimeout(800); await p.home(); ok('a moment is kept', (await p.see()).play == 'Continue');
      for (const [what, f, words] of [['from another version', (raw, pack) => { const d = new DataView(raw.buffer); d.setUint32(8, d.getUint32(8, true) + 8, true); const g = new Uint8Array(raw.length + 8); g.set(raw); return pack(g); }, /another version/], ['cut short', (raw, pack) => pack(raw.slice(0, 5000000)), /can't be opened/], ['no longer readable', () => new Uint8Array([1, 2, 3, 4]), /can't be opened/]]) {
        await other(f); await p.start(); await p.waitForTimeout(300); const s = await p.see(); ok(`${what}: the game starts and says why`, s.playing && words.test(s.said), JSON.stringify(s)); ok('  the old moment is put aside', await p.kept('old') && !await p.kept('auto')); await p.waitForTimeout(600); await p.home(); await p.start(); ok('  and the next Continue works', !(await p.see()).said, (await p.see()).said); await p.waitForTimeout(500); await p.home();
      }
      await p.evaluate(() => { settings.expansion = false; }); const frame = () => p.evaluate(() => Engine.call('netChecksum')); await p.start(); ok('made with the Expansion Pak, opened without', !(await p.see()).said && await frame(), (await p.see()).said); await p.home();
      const first = await p.kept('auto'); await p.evaluate(() => play(Demo)); await p.waitForTimeout(1200); await p.evaluate(async () => { await pause(); await keep(); await keep(); run(); }); await p.home(); ok('starting over leaves the moment before as an earlier one', await p.kept('earlier') == first && await p.kept('auto') > first); await p.tap('#more'); await p.waitForSelector('[data-do=earlier]', { timeout: 3000 }); await p.evaluate(() => { Player.stat = null; }); await p.tap('[data-do=earlier]'); await p.runs(); ok('  and it can be played', !(await p.see()).said); await p.context().close();
    },
    async taps() { // every sheet is the same element on the page, and must not answer for the ones before it
      const p = await open('page'), names = () => p.evaluate(async () => (await Store.all('games')).map(g => g.name).join()); await p.evaluate(async () => { for (const n of ['A', 'B', 'C']) { await Store.put('games', n, { id: n, name: n, added: 1, played: 0 }); await Store.put('saves', n, { eeprom: new Uint8Array(8) }); } await showLibrary(); }); const sheetOf = async n => { await p.evaluate(n => gameSheet(games.find(g => g.id == n)), n); await p.waitForSelector('#sheet[open] [data-do=remove]'); };
      await sheetOf('A'); await p.tap('[data-do=remove]'); await p.tap('[data-do=no]'); await p.waitForTimeout(200); await sheetOf('B'); await p.tap('[data-do=remove]'); await p.tap('[data-do=yes]'); await p.waitForTimeout(500); ok('removing one game after keeping another removes only the one', await names() == 'A,C' && await p.evaluate(async () => (await Store.keys('saves')).join()) == 'A,C', await names());
      await p.evaluate(() => { window.played = []; window.play = async g => { played.push(g.name); }; }); await sheetOf('A'); await p.tap('#sheet button[value=close]'); await p.waitForTimeout(200); await sheetOf('C'); await p.tap('[data-do=play]'); await p.waitForTimeout(300); ok('and Play starts one game', await p.evaluate(() => played.join()) == 'C', await p.evaluate(() => played.join())); await p.context().close();
    },
    async crash() {
      for (const way of ['worker', 'page']) {
        const p = await open(way); await p.start(); await p.waitForTimeout(500); await p.home(); const good = await p.kept('auto'); await p.start(); await p.waitForTimeout(300); await p.breakIt({ trap: true }); await p.waitForSelector('#sheet[open] [data-do=again]', { timeout: 5000 }).catch(() => {}); ok(`${way}: a crash says so`, (await p.see()).sheet == 'The game stopped', JSON.stringify(await p.see()));
        await p.tap('#sheet button[value=close]'); await p.waitForTimeout(300); await p.tap('#openMenu'); await p.waitForTimeout(500); ok('  the menu offers the ways back', (await p.see()).sheet == 'The game stopped'); await p.tap('[data-do=leave]'); await p.waitForFunction(() => !$('library').hidden, null, { timeout: 5000 }); ok('  leaving keeps the last good moment', await p.kept('auto') == good && (await p.see()).play == 'Continue'); await p.start(); ok('  and it goes on from there', !(await p.see()).said); await p.context().close();
      }
    },
    async storage() {
      const p = await open('page'), refuse = list => p.evaluate(list => { window.real ??= Store.once; Store.once = function (s, mode, w) { return mode == 'readwrite' && list.includes(s) ? Promise.reject(new DOMException('The quota has been exceeded.', 'QuotaExceededError')) : real.call(this, s, mode, w); }; }, list);
      const saved = () => p.evaluate(() => { const c = Engine.call; Engine.call = function (t, m, x) { return t == 'saves' ? Promise.resolve({ eeprom: new Uint8Array(512).fill(7) }) : c.call(this, t, m, x); }; });
      await p.start(); await saved(); await refuse(['saves']); await p.evaluate(() => Engine.on.saves({ saves: { eeprom: new Uint8Array(512).fill(7) } })); await p.waitForTimeout(200); ok('refused during play: said at once', /didn't store/.test((await p.see()).said)); await p.evaluate(() => leave()); await p.waitForTimeout(500);
      let s = await p.see(), body = await p.textContent('#sheetBody'); ok('refused on leaving: said, and nothing is called safe', s.sheet == 'Not stored' && /storage is full/.test(body) && !/safe/.test(body + s.said), JSON.stringify(s) + body); ok('  the exact moment is kept all the same', await p.kept('auto'));
      const [file] = await Promise.all([p.waitForEvent('download', { timeout: 8000 }).catch(() => null), p.tap('[data-do=file]')]); const j = file && JSON.parse(require('fs').readFileSync(await file.path(), 'utf8')); ok('  what the game saved can go into a file', j?.prong == 1 && Buffer.from(j.saves.eeprom, 'base64').every(v => v == 7) && /saves\.json$/.test(file.suggestedFilename()));
      await p.tap('[data-do=again]'); await p.waitForTimeout(300); ok('  trying again says when it fails', /didn't work either/.test((await p.see()).said)); await refuse([]); await p.tap('[data-do=again]'); await p.waitForTimeout(400); ok('  and stores it once there is room', !(await p.see()).sheet && await p.evaluate(async () => (await Store.get('saves', 'swirlwind')).eeprom[0]) == 7);
      const viaViewer = answer => p.evaluate(async answer => { said.length = 0; saver = null; window.claude = { use: async () => answer == 'none' ? null : { save: async f => { window.handed = f; if (answer != 'saved') throw { code: answer, message: 'why' }; } } }; await exportSaves(Demo, { eeprom: new Uint8Array(4) }).catch(oops); await new Promise(r => setTimeout(r, 50)); const r = [window.handed?.filename, window.handed && JSON.parse(handed.data).id, said.join()]; window.handed = null; delete window.claude; saver = null; return r.join('|'); }, answer);
      ok("in Claude's viewer, its own way of saving is used", await viaViewer('saved') == 'Swirlwind saves.json|swirlwind|' && await viaViewer('declined') == 'Swirlwind saves.json|swirlwind|' && /wasn't saved/.test(await viaViewer('unavailable')) && /own web address/.test(await viaViewer('none')));
      const good = await p.kept('auto'); await p.start(); await saved(); await refuse(['states']); await p.evaluate(() => { said.length = 0; return leave(); }); await p.waitForTimeout(300); s = await p.see(); ok('only the moment refused: said, with where Continue goes', /couldn't be kept.*storage is full.*Continue goes back/.test(s.said) && !s.sheet && await p.kept('auto') == good, JSON.stringify(s)); await p.context().close();
    },
  };
  const attempt = async (name, run) => {
    for (let left = 6; ; left--) {
      const before = bad;
      let failure;
      refused = false;
      await run().catch(e => (failure = e));
      if (failure) bad++, say('FAIL', name, String(failure.stack || failure).slice(0, 700));
      if (bad == before || !refused || !left) return flush();
      bad = before;
      flush('     before that: ');
      console.log('     the browser gave no more graphics: once more with a new one');
      await b.close();
      b = await launch();
    }
  };
  for (const [name, run] of Object.entries(cases)) {
    if (only.length && !only.includes(name)) continue;
    const start = Date.now();
    await attempt(name, run);
    console.log(`     ${name} ${((Date.now() - start) / 1000).toFixed(0)} s`);
  }
  await b.close(); process.exit(bad ? 1 : 0);
})().catch(e => { console.log('FAIL', String(e.stack || e).slice(0, 900)); process.exit(1); });
