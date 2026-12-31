#!/usr/bin/env python3
"""Puts the whole app into one HTML file.

pack.py [output] [--page] [--nojspi]   writes dist/prong.html, or the given file
pack.py --site                         writes the same page for GitHub Pages into docs/, with its icons and
                                       manifest as files next to it
--page keeps the engine on the page instead of in a worker, --nojspi does without JSPI. Both are for tests.

Every build has a name. It is made from everything that goes into the page, so the same sources always give the same
file. app/build.json holds the name and when it was first built; it is written here and belongs in the commit.
"""
import base64
import datetime
import gzip
import hashlib
import json
import os
import re
import shutil
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
core = root + '/core/'
address = 'https://powerbeef.github.io/Prong/'
about = 'A Nintendo 64 emulator in one HTML file, with touch controls, controllers and online play. No games included.'
flags = [a for a in sys.argv[1:] if a.startswith('--')]
names = [a for a in sys.argv[1:] if not a.startswith('--')]
site = '--site' in flags
variant = '--page' in flags or '--nojspi' in flags
out = names[0] if names else root + ('/docs/index.html' if site else '/dist/prong.html')


def read(path, mode='r'):
    with open(path, mode, **({} if 'b' in mode else {'encoding': 'utf-8'})) as f:
        return f.read()


def write(path, text):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def b64(data):
    return base64.b64encode(data).decode()


def zipped(data):
    return gzip.compress(data if isinstance(data, bytes) else data.encode(), 9, mtime=0)


def short(*parts):
    h = hashlib.sha256()
    for p in parts:
        h.update(p if isinstance(p, bytes) else p.encode())
    return h.hexdigest()[:7]


def sources(folder, files):
    """Files that share one scope, one after the other, without the lines that only Node needs."""
    text = '\n'.join(read(f'{folder}{n}') for n in files)
    return re.sub(r'\nif\s*\(typeof module[^\n]*|\nmodule\.exports[^\n]*', '', text)


def script(text):
    return text.replace('</script', '<\\/script').replace('<!--', '<\\!--')


# ---- what goes in ----
wasm = read(core + 'out/core.wasm', 'rb')
shaders = read(core + 'rdp/out/shaders.json')
engine = '\n'.join([sources(core, ['gpu.js', 'out/core.js']), sources(here + '/', ['hand.js', 'pace.js', 'worker.js'])])
app = sources(here + '/', [n + '.js' for n in ('store', 'layout', 'pads', 'keys', 'net', 'queue', 'sound', 'main', 'desk', 'steer', 'report', 'together')])
worklet = read(here + '/queue.js') + read(here + '/worklet.js')
demo = read(root + '/demo/bumper.z64', 'rb')
label = read(here + '/icons/demo.webp', 'rb')
licences = read(here + '/licences.txt')
page = read(here + '/index.html')
style = read(here + '/style.css').replace('/*boot*/', 'data:image/svg+xml;base64,' + b64(read(here + '/brand/boot.svg', 'rb')))
logo = read(here + '/brand/logo.svg')
check = read(here + '/check.json')
kind = json.loads(read(core + 'out/about.json'))
if kind['core'] != short(wasm):
    sys.exit('core/out/about.json is about another core.wasm. Run: node core/describe.cjs')

fonts = ''
for family, name, weights in (('unbounded', 'Unbounded', (600,)), ('onest', 'Onest', (400, 500, 600))):
    for w in weights:
        data = b64(read(f'{root}/node_modules/@fontsource/{family}/files/{family}-latin-{w}-normal.woff2', 'rb'))
        fonts += f"@font-face{{font-family:{name};font-weight:{w};font-display:swap;src:url(data:font/woff2;base64,{data}) format('woff2')}}\n"

# ---- its name ----
# "engine" covers everything that decides what a game does. Players need the same one to stay in step.
version = json.loads(read(root + '/package.json'))['version']
build = {
    'version': version,
    'page': short(app, engine, wasm, shaders, worklet, demo, label, licences, page, style, logo, fonts, check, version),
    'engine': short(engine, wasm, shaders),
    **kind,
}
known = here + '/build.json'
last = json.loads(read(known)) if os.path.exists(known) else {}
if last.get('page') == build['page']:
    build['time'] = last['time']
else:
    build['time'] = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%MZ')
    if not variant:
        write(known, json.dumps(build, indent=2) + '\n')

# ---- icons, and how it is installed ----
def icon(src, size, purpose):
    return {'src': src, 'sizes': f'{size}x{size}', 'type': 'image/png', 'purpose': purpose}


def picture(size):
    return 'data:image/png;base64,' + b64(read(f'{here}/icons/{size}.png', 'rb'))


look = {'display': 'fullscreen', 'background_color': '#14151c', 'theme_color': '#14151c'}
if site:
    docs = root + '/docs'
    os.makedirs(docs, exist_ok=True)
    write(docs + '/.nojekyll', '')
    shutil.copy(here + '/sw.js', docs + '/sw.js')
    for n in ('180', '192', '512'):
        shutil.copy(f'{here}/icons/{n}.png', f'{docs}/icon-{n}.png')
    icons = [icon('icon-192.png', 192, 'any'), icon('icon-512.png', 512, 'any maskable')]
    manifest = {'id': '/Prong/', 'name': 'Prong', 'short_name': 'Prong', 'description': about, **look, 'start_url': './', 'scope': './', 'icons': icons}
    write(docs + '/manifest.webmanifest', json.dumps(manifest, indent=1) + '\n')
    head = (
        '<link rel="icon" href="icon-192.png"><link rel="apple-touch-icon" href="icon-180.png"><link rel="manifest" href="manifest.webmanifest">'
        f'<link rel="canonical" href="{address}"><meta property="og:title" content="Prong"><meta property="og:description" content="{about}">'
        f'<meta property="og:url" content="{address}"><meta property="og:type" content="website">'
        f'<meta property="og:image" content="{address}screens.png"><meta name="twitter:card" content="summary_large_image">'
    )
else:
    icons = [icon(picture('192'), 192, 'any'), icon(picture('512'), 512, 'any maskable')]
    manifest = {'name': 'Prong', 'short_name': 'Prong', **look, 'start_url': '.', 'icons': icons}
    head = f'<link rel="icon" href="{picture("192")}"><link rel="apple-touch-icon" href="{picture("180")}">'
    app += f"""
if (location.protocol.startsWith('http')) {{
  const m = {json.dumps(manifest)};
  m.start_url = m.scope = location.href.split(/[#?]/)[0];
  const l = document.createElement('link');
  l.rel = 'manifest';
  l.href = URL.createObjectURL(new Blob([JSON.stringify(m)], {{ type: 'application/manifest+json' }}));
  document.head.append(l);
}}"""


# ---- one file ----
def data(name, text, type='text/plain'):
    return f'<script type="{type}" id="{name}">{text}</script>\n'


parts = {'page': '--page' in flags, 'noJSPI': '--nojspi' in flags}
body = (
    data('build', json.dumps(build), 'application/json')
    + data('engine-parts', json.dumps(parts), 'application/json')
    + data('check-sums', json.dumps(json.loads(check)), 'application/json')
    + data('licences', script(licences))
    + data('worklet', script(worklet))
    + data('core-wasm', b64(zipped(wasm)))
    + data('shaders', b64(zipped(shaders)))
    + data('engine', b64(zipped(engine)))
    + data('demo-label', 'data:image/webp;base64,' + b64(label))
    + data('demo-rom', b64(zipped(demo)))
    + '<script>\n"use strict";\n' + script(app) + '\n</script>'
)
for mark, text in (('<!--icons-->', head), ('/*fonts*/', fonts), ('/*style*/', style), ('<!--logo-->', logo), ('<!--script-->', body)):
    assert mark in page, mark
    page = page.replace(mark, text)
write(out, page)
print(out, round(len(page) / 1e6, 2), 'MB, build', build['page'], 'of', build['time'])
