const L = require('./lib.cjs'), fs = require('fs');
// draws the engine's own copy of the picture over the canvas, because this software-GPU browser can't show WebGPU canvases
const overlay = p => p.evaluate(async () => { const s = await Engine.call('shot'); if (!s) return; let o = document.getElementById('ov'); if (!o) { o = document.createElement('canvas'); o.id = 'ov'; document.getElementById('stage').append(o); } o.width = s.width; o.height = s.height; const q = document.getElementById('screen').getBoundingClientRect(), st = document.getElementById('stage').getBoundingClientRect(); o.style.cssText = `position:absolute;left:${q.left - st.left}px;top:${q.top - st.top}px;width:${q.width}px;height:${q.height}px`; o.getContext('2d').putImageData(new ImageData(s.data, s.width, s.height), 0, 0); });
exports.shot = async (p, name) => { await overlay(p).catch(e => console.log('overlay', String(e).slice(0, 200))); await p.screenshot({ path: `${L.out}/${name}.png` }); };
if (require.main == module) (async () => {
  const s = await L.serve(), b = await L.launch(), c = await b.newContext(L.phone[process.argv[2] || 'landscape']), p = await c.newPage(); L.watch(p);
  await p.goto('http://localhost:8123/'); await p.waitForTimeout(400); await p.tap('#play'); await p.waitForFunction(() => Player.running && Player.stat, null, { timeout: 30000 }); await p.waitForTimeout(2500); await exports.shot(p, 'g1');
  const st = await p.evaluate(() => { const r = document.querySelector('[data-p=start]')?.getBoundingClientRect(); return r && [r.x + r.width / 2, r.y + r.height / 2]; }); console.log('start at', st);
  const cdp = await c.newCDPSession(p), touch = (type, pts) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: pts.map(([x, y, id = 0]) => ({ x, y, id })) });
  await touch('touchStart', [st]); await p.waitForTimeout(250); await touch('touchEnd', []); await p.waitForTimeout(9000); await exports.shot(p, 'g2');
  await touch('touchStart', [[110, 260, 1]]); for (let i = 0; i < 6; i++) { await touch('touchMove', [[110 + i * 9, 260 - i * 6, 1]]); await p.waitForTimeout(60); } await p.waitForTimeout(900); await p.screenshot({ path: L.out + '/g3.png' }); console.log('pad', await p.evaluate(() => JSON.stringify([Player.stat, touch.word?.toString(16)]))); await touch('touchEnd', []); await exports.shot(p, 'g4');
  await b.close(); s.close();
})().catch(e => { console.log(String(e).slice(0, 900)); process.exit(1); });
