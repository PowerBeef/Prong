// Packs the page again and compares it with the one in the repository: dist/, docs/ and app/build.json have to belong to
// the sources next to them. Compressed parts are compared by what is in them, since every zlib packs a little differently.
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { execFileSync } = require('child_process');

const root = path.join(__dirname, '..');
const files = ['app/build.json', 'dist/prong.html', 'docs/index.html', 'docs/sw.js', 'docs/manifest.webmanifest'];
const read = () => files.map(f => fs.readFileSync(path.join(root, f), 'utf8'));
const unzipped = text =>
  text.replace(/(id="(?:core-wasm|shaders|engine|demo-rom)">)([^<]+)/g, (_, tag, data) => tag + zlib.gunzipSync(Buffer.from(data, 'base64')).toString('latin1'));

const before = read();
let after;
try {
  for (const site of [[], ['--site']]) execFileSync('python3', [path.join(root, 'app/pack.py'), ...site], { stdio: ['ignore', 'ignore', 'inherit'] });
  after = read();
} finally {
  files.forEach((f, i) => fs.writeFileSync(path.join(root, f), before[i]));
}
const stale = files.filter((f, i) => unzipped(before[i]) != unzipped(after[i]));
for (const f of stale) console.log('FAIL', f, 'is not what the sources make. Run: npm run build');
if (!stale.length) console.log('ok   the page belongs to its sources, build', JSON.parse(before[0]).page);
process.exit(stale.length ? 1 : 0);
