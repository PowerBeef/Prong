// temporary: why does Safari's library look black on GitHub's Mac?
const { safari, wait, Port } = require('./desktop.cjs'), L = require('./lib.cjs'), fs = require('fs'), { execFileSync } = require('child_process');
(async () => {
  await L.serve(L.built, Port); const b = await safari(), out = L.out + '/';
  const both = async n => { await wait(1500); fs.writeFileSync(out + `safari-${n}-driver.png`, await b.picture()); try { execFileSync('screencapture', ['-x', out + `safari-${n}-screen.png`]); } catch (e) { console.log('screencapture', String(e)); } };
  await b.open(`http://localhost:${Port}/`); await wait(4000); await both('0-as-it-is');
  console.log(await b.run(() => { const q = s => { const e = document.querySelector(s), c = getComputedStyle(e), r = e.getBoundingClientRect(); return [s, r.x | 0, r.y | 0, r.width | 0, r.height | 0, c.opacity, c.visibility, c.color, c.animationName].join(' '); }; return ['#library', '#slot', '.cart', '.mouth', '#slot strong', '#play', '#ambient'].map(q).concat([matchMedia('(prefers-reduced-transparency:reduce)').matches, matchMedia('(prefers-reduced-motion:reduce)').matches, devicePixelRatio, document.visibilityState, innerWidth, innerHeight]).join('\n'); }));
  const css = (n, text) => b.run(([n, text]) => { document.getElementById('probe')?.remove(); const s = document.createElement('style'); s.id = 'probe'; s.textContent = text; document.head.append(s); }, [n, text]).then(() => both(n));
  await css('1-no-glass', '*{-webkit-backdrop-filter:none!important;backdrop-filter:none!important}');
  await css('2-no-ambient', '#ambient{display:none!important}');
  await css('3-no-shade', '#library::before{display:none!important}');
  await css('4-no-isolation', '#library{isolation:auto!important}');
  await css('5-plain', '*{-webkit-backdrop-filter:none!important;backdrop-filter:none!important}#ambient,#library::before{display:none!important}#library{isolation:auto!important}');
  await b.close(); process.exit(0);
})().catch(e => { console.log('FAIL', e.stack); process.exit(1); });
