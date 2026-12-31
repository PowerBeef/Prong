// temporary: why does Safari's library look black on GitHub's Mac?
const { safari, wait, Port } = require('./desktop.cjs'), L = require('./lib.cjs'), fs = require('fs'), http = require('http');
(async () => {
  await L.serve(L.built, Port); const out = L.out + '/';
  const pages = {
    plain: '<body style="background:#0d0e15;color:#fff"><h1>Plain text</h1><button>Button</button>',
    scroller: '<body style="background:#0d0e15;color:#fff;height:100vh;margin:0;overflow:hidden"><div style="height:100%;overflow:auto"><h1>In a scroller</h1><button>Button</button><div style="height:3000px;background:linear-gradient(red,blue)">long</div></div>',
    layer: '<body style="background:#0d0e15;color:#fff"><div style="will-change:transform"><h1>In a layer of its own</h1><button>Button</button></div>',
    canvas: '<body style="background:#0d0e15;color:#fff"><canvas width=300 height=200 id=c></canvas><script>const x=c.getContext("2d");x.fillStyle="lime";x.fillRect(0,0,300,200)</script><h1>2D canvas above</h1>',
    blur: '<body style="background:#0d0e15;color:#fff"><div style="width:300px;height:200px;background:orange;filter:blur(20px)"></div><h1>Blur above</h1>',
    glass: '<body style="background:linear-gradient(90deg,red,blue);color:#fff"><div style="width:300px;height:200px;-webkit-backdrop-filter:blur(20px);background:rgb(255 255 255/.2)">glass</div>',
  };
  http.createServer((q, r) => { r.writeHead(200, { 'content-type': 'text/html' }); r.end('<!doctype html>' + (pages[q.url.slice(1)] || '')); }).listen(8402);
  const b = await safari(), shot = async n => { await wait(1200); fs.writeFileSync(out + `safari-${n}.png`, await b.picture()); };
  for (const n in pages) { await b.open('http://localhost:8402/' + n); await shot('a-' + n); }
  await b.open(`http://localhost:${Port}/`); await wait(3000); await shot('b0-prong');
  const css = (n, text) => b.run(text => { document.getElementById('probe')?.remove(); const s = document.createElement('style'); s.id = 'probe'; s.textContent = text; document.head.append(s); }, text).then(() => shot(n));
  await css('b1-noscroll', '#library{overflow:visible!important}');
  await css('b2-static', '#library{overflow:visible!important;position:static!important;isolation:auto!important;height:auto!important}');
  await css('b3-nofilters', '*{filter:none!important;-webkit-backdrop-filter:none!important;backdrop-filter:none!important}');
  await css('b4-nomask', '*::before,*::after{content:none!important}');
  await css('b5-all', '*{filter:none!important;-webkit-backdrop-filter:none!important;backdrop-filter:none!important}*::before,*::after{content:none!important}#ambient{display:none!important}#library{overflow:visible!important;isolation:auto!important}');
  await b.run(() => { document.querySelector('style').disabled = true; for (const s of document.styleSheets) s.disabled = true; }); await shot('c-nostyle');
  await b.close(); process.exit(0);
})().catch(e => { console.log('FAIL', e.stack); process.exit(1); });
