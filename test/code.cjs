// Translated code is kept when a game is left, and used at the next start. Code of another build, or damaged code, does no harm.
const L = require('./lib.cjs');

let bad = 0;
const ok = (what, good, seen = '') => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, good ? '' : seen);
};

(async () => {
  await L.serve(L.light());
  const browser = await L.launch();
  const context = await browser.newContext(L.phone.landscape);
  // one session: open the page, play, look at the report, leave
  const session = async (seconds, prepare) => {
    const p = await context.newPage();
    p.on('pageerror', e => {
      bad++;
      console.log('PAGEERROR', String(e.stack || e).slice(0, 400));
    });
    await p.goto('http://localhost:8123/');
    await p.waitForSelector('#play');
    if (prepare) await p.evaluate(prepare);
    await p.evaluate(() => play(Demo));
    await p.waitForFunction(() => Player.running && Player.stat?.fps > 0, null, { timeout: 120000 });
    await p.waitForTimeout(seconds * 1000);
    const report = await p.evaluate(() => Engine.call('report'));
    await p.evaluate(() => leave());
    const kept = await p.evaluate(async () => {
      const code = await Store.get('kv', codeOf(Demo));
      return code && { core: code.core, size: code.data.length, mine: code.core == Build.core };
    });
    await p.close();
    return { report, kept };
  };

  const first = await session(8);
  ok('leaving a game keeps its code', first.kept?.mine && first.kept.size > 10000, JSON.stringify(first.kept));
  ok('the first session had none', first.report.reused === 0, first.report.reused);
  const second = await session(8);
  ok('the second session uses it', second.report.reused > 50, second.report.reused);
  ok('and translates next to nothing again', second.report.translated < first.report.translated / 5, `${first.report.translated} ${second.report.translated}`);

  const other = await session(3, async () => {
    const code = await Store.get('kv', codeOf(Demo));
    await Store.put('kv', codeOf(Demo), { ...code, core: 'another' });
  });
  ok("another build's code isn't touched", other.report.reused === 0, other.report.reused);
  ok('and is replaced', other.kept.mine);

  const broken = await session(3, async () => {
    const code = await Store.get('kv', codeOf(Demo));
    const data = await through(code.data, new DecompressionStream('gzip'));
    crypto.getRandomValues(data.subarray(2000, 40000));
    await Store.put('kv', codeOf(Demo), { ...code, data: await through(data, new CompressionStream('gzip')) });
  });
  ok('damaged code is left alone', broken.report.reused === 0 && broken.report.translated > 50, `${broken.report.reused} ${broken.report.translated}`);
  ok('and replaced as well', broken.kept.mine);
  process.exit(bad ? 1 : 0);
})().catch(error => {
  console.log('FAIL', String(error.stack || error).slice(0, 600));
  process.exit(1);
});
