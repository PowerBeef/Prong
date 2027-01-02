// What the tests share. CHROME picks the browser (default: Playwright's own); VK_DRIVER_FILES can name a software Vulkan driver.
const { chromium } = require('playwright'), http = require('http'), fs = require('fs'), path = require('path'), os = require('os');
const built = exports.built = path.join(__dirname, '../dist/prong.html'), out = exports.out = path.join(__dirname, 'out'); fs.mkdirSync(out, { recursive: true });
// The same page with its heaviest shaders left out, so that a computer without a GPU keeps up. The picture stays black.
const { unpackTight } = require('../app/unpack.js');
// The opposite of app/unpack.js, for the tests alone: byte after byte, without looking for what was there before.
const tight = exports.tight = data => {
  const head = Buffer.alloc(5), out = [], chance = new Uint16Array(0x300).fill(1024), plain = new Uint16Array(1).fill(1024);
  head.writeUInt32BE(data.length, 1);
  let low = 0n, range = 0xffffffff, held = 0, more = 1;
  const shift = () => {
    if (low < 0xff000000n || low > 0xffffffffn) {
      const carry = Number(low >> 32n);
      for (let b = held; more; more--, b = 0xff) out.push((b + carry) & 255);
      held = Number((low >> 24n) & 255n);
    }
    more++;
    low = (low & 0xffffffn) << 8n;
  };
  const bit = (p, i, b) => {
    const bound = (range >>> 11) * p[i];
    if (b) low += BigInt(bound), range -= bound, p[i] -= p[i] >> 5;
    else range = bound, p[i] += (2048 - p[i]) >> 5;
    while (range < 0x1000000) range = (range << 8) >>> 0, shift();
  };
  for (const v of data) {
    bit(plain, 0, 0);
    for (let m = 1, i = 7; i >= 0; i--) bit(chance, m, (v >> i) & 1), m = (m << 1) | ((v >> i) & 1);
  }
  for (let i = 0; i < 5; i++) shift();
  return Buffer.concat([head, Buffer.from(out)]);
};
// The same page with its heaviest shaders left out, so that a computer without a GPU keeps up. The picture stays black.
exports.light = (page = built) => {
  const html = fs.readFileSync(page, 'utf8'), m = html.match(/id="shaders">([^<]*)</), shaders = JSON.parse(Buffer.from(unpackTight(new Uint8Array(Buffer.from(m[1], 'base64'))))), f = path.join(out, 'light.html');
  for (const k of ['ubershader', 'tile_binning_combined', 'span_setup', 'tmem_update', 'vi_filter']) shaders[k] = '@compute @workgroup_size(8,8) fn main() {}';
  fs.writeFileSync(f, html.replace(m[1], tight(Buffer.from(JSON.stringify(shaders))).toString('base64')));
  return f;
};
// Phones run the engine in a worker. A test machine is slow to say whether it can, so it gets more time. WAY=page keeps the engine on the page.
exports.asPhones = html => html.replace('"page": false', process.env.WAY == 'page' ? '"page": true' : '"page": false, "probe": 60000');
exports.serve = (file = process.env.HTML || built, port = 8123) =>
  new Promise(ok => {
    const page = exports.asPhones(fs.readFileSync(file, 'utf8'));
    const s = http.createServer((q, r) => {
      if (q.url.startsWith('/sw.js')) {
        r.writeHead(404);
        return r.end();
      }
      r.writeHead(200, { 'content-type': 'text/html' });
      r.end(page);
    });
    s.listen(port, () => ok(s));
  });
exports.launch = (extra = []) => chromium.launch({ headless: true, ...(process.env.CHROME ? { executablePath: process.env.CHROME } : { channel: 'chromium' }), args: ['--enable-unsafe-webgpu', '--use-webgpu-adapter=swiftshader', '--enable-features=Vulkan', '--use-angle=swiftshader', '--use-vulkan=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required', ...extra] });
exports.phone = { landscape: { viewport: { width: 852, height: 393 }, deviceScaleFactor: 2, hasTouch: true, isMobile: true }, portrait: { viewport: { width: 393, height: 852 }, deviceScaleFactor: 2, hasTouch: true, isMobile: true } };
exports.watch = (page, tag = '') => { page.on('console', m => { const t = m.text(); if (!/software adapter|GPU stall|sw\.js/.test(t)) console.log(tag, m.type(), t.slice(0, 300)); }); page.on('pageerror', e => console.log(tag, 'PAGEERROR', String(e.stack || e).slice(0, 500))); };
// Test machines without a graphics card refresh their screen as slowly as 20 times a second. This gives the engine a
// clock of its own, for tests that have to run in real time. Call it before the first game.
exports.steady = page =>
  page.evaluate(() => {
    const before = window.unpack;
    const clock = 'self.requestAnimationFrame = f => setTimeout(() => f(performance.now()), 8);\n';
    window.unpack = id => (id == 'engine' ? text.encode(clock + untext.decode(before(id))) : before(id));
  });
