// ---- the page: library, player, sheets ----
const $ = id => document.getElementById(id),
  esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const ago = t => {
  const m = (Date.now() - t) / 60000;
  return m < 2
    ? 'just now'
    : m < 60
      ? `${Math.round(m)} minutes ago`
      : m < 1440
        ? (h => (h == 1 ? 'an hour ago' : `${h} hours ago`))(Math.round(m / 60))
        : m < 2880
          ? 'yesterday'
          : `${Math.round(m / 1440)} days ago`;
};
let toastTimer;
const toast = message => {
  // above everything, open sheets included
  const t = $('toast');
  t.textContent = message;
  try {
    if (t.matches(':popover-open')) t.hidePopover();
    t.showPopover();
  } catch {}
  t.classList.add('on');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => {
    t.classList.remove('on');
    try {
      t.hidePopover();
    } catch {}
  }, 4200);
};
const oops = error => {
  console.error(error);
  if (error?.advice) return sheet(error.message, `<p class="lead">${esc(error.advice)}</p>`);
  toast(error?.message || String(error));
};
const isPhone = matchMedia('(pointer:coarse)').matches,
  isApple = /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.userAgent.includes('Macintosh') && navigator.maxTouchPoints > 1),
  hasTouch = isPhone || navigator.maxTouchPoints > 0;
// what this is called, and what people do with a button on it
const device = isPhone ? 'phone' : 'computer',
  Click = isPhone ? 'Tap' : 'Click';

function sheet(title, html, bind, closed) {
  const d = $('sheet'),
    body = $('sheetBody'),
    again = d.open && d.querySelector('h2').textContent == title && Steer.place(body);
  if (!d.open) letGo();
  d.classList.remove('wide');
  d.querySelector('h2').textContent = title;
  body.innerHTML = html;
  body.onclick = null;
  body.scrollTop = 0;
  sheet.closed = closed;
  bind?.(body);
  if (!d.open) {
    d.showModal();
    d.querySelector('h2').focus({ preventScroll: true });
  }
  Steer.start(again);
  return body;
}
$('sheet').addEventListener('close', () => {
  const f = sheet.closed;
  sheet.closed = null;
  f?.();
});
$('sheet').addEventListener('click', e => {
  if (e.target == $('sheet')) $('sheet').close();
});
const closeSheet = () => $('sheet').open && $('sheet').close();
// What the buttons of the open sheet do. The body stays the same element for every sheet, so this takes the place of what was there:
// listeners that add up would also answer for sheets closed long ago.
const act = (body, map) =>
  (body.onclick = e => {
    const b = e.target.closest('[data-do]');
    if (b && map[b.dataset.do]) Promise.resolve(map[b.dataset.do](b)).catch(oops);
  });

// A cartridge of clear plastic. Its label is the last thing you saw in the game, or stripes made from its name.
const Inks = [
  ['#1b1f5e', '#ff5d5d', '#ff9f45', '#ffd64f'],
  ['#0c3a44', '#12a594', '#7bdcb5', '#f7e27a'],
  ['#34125f', '#8f43ee', '#ff5fa2', '#ffb25e'],
  ['#0b2a63', '#2f7bff', '#5fd0ff', '#eaf4ff'],
  ['#4a0f22', '#f0384a', '#ff8a5c', '#ffd9a8'],
  ['#0f3322', '#1fae5c', '#a8e06a', '#fff0a6'],
  ['#20214a', '#6d7cff', '#c77dff', '#ff9ecb'],
  ['#3d1d08', '#ff7b1c', '#ffc23d', '#fff0cc'],
];
const inksOf = game => {
  let h = 2166136261;
  for (const c of game.id) h = Math.imul(h ^ c.charCodeAt(0), 16777619);
  h = (h ^ (h >>> 13)) >>> 0;
  return [Inks[h % 8], (h >>> 3) % 4];
};
function cartridge(game, bare) {
  // bare: without the name, for the big one that has it underneath
  const clip = 'l' + Math.random().toString(36).slice(2, 9);
  let art;
  if (game.label) art = `<image href="${esc(game.label)}" x="33" y="26" width="134" height="100.5" preserveAspectRatio="xMidYMid slice"/>`;
  else {
    const [[bg, ...ink], kind] = inksOf(game),
      rings = (x, y, r, w) =>
        ink.map((c, i) => `<circle cx="${x}" cy="${y}" r="${r - i * w}" fill="none" stroke="${c}" stroke-width="${w * 0.74}"/>`).join('');
    const shapes = [
      () => rings(150, 44, 58, 15),
      () =>
        ink
          .map((c, i) => `<path d="M${76 + i * 21} 140L${142 + i * 21} 10" stroke="${c}" stroke-width="14" stroke-linecap="round"/>`)
          .join(''),
      () =>
        ink
          .map(
            (c, i) =>
              `<path d="M20 ${52 + i * 15}C60 ${22 + i * 15} 84 ${92 + i * 15} 180 ${34 + i * 15}" stroke="${c}" stroke-width="10.5" fill="none"/>`
          )
          .join(''),
      () => rings(100, 116, 76, 17),
    ][kind]();
    const lines = [''];
    for (const w of game.name.split(' ')) {
      if ((lines.at(-1) + ' ' + w).length > 14 && lines.at(-1)) lines.push('');
      lines[lines.length - 1] = (lines.at(-1) + ' ' + w).trim();
    }
    const shown = bare ? [] : lines.slice(0, 3);
    art =
      `<rect x="33" y="26" width="134" height="101" fill="${bg}"/>${shapes}<rect x="33" y="26" width="134" height="101" fill="url(#ct)"/>` +
      shown
        .map(
          (l, i) =>
            `<text x="43" y="${117 - (shown.length - 1 - i) * 14.5}" font-family="Unbounded,sans-serif" font-weight="600" letter-spacing="-.4"
              font-size="${l.length > 14 ? 9.5 : 12}" fill="#fff" stroke="${bg}" stroke-opacity=".6" stroke-width="3" stroke-linejoin="round"
              paint-order="stroke">${esc(l.slice(0, 18))}</text>`
        )
        .join('');
  }
  const body = 'M14 42C14 18 25 9 48 8 82 6.5 118 6.5 152 8c23 1 34 10 34 34v92c0 8-5 13-13 13H27c-8 0-13-5-13-13z';
  return `<svg class="cart" viewBox="0 0 200 150" aria-hidden="true"><defs><clipPath id="${clip}">
  <rect x="33" y="26" width="134" height="100.5" rx="13"/></clipPath></defs><path d="${body}" fill="url(#cb)"/>
  <path d="M23.5 60v62M176.5 60v62" stroke="#000" stroke-opacity=".2" stroke-width="3.5" stroke-linecap="round"/>
  <path d="M24.5 60v62M177.5 60v62" stroke="#fff" stroke-opacity=".2" stroke-linecap="round"/>
    <g clip-path="url(#${clip})">${art}<rect x="33" y="26" width="134" height="101" fill="url(#cs)"/></g>
    <rect x="32.5" y="25.5" width="135" height="101.5" rx="13.5" fill="none" stroke="#000" stroke-opacity=".28"/>
    <path d="${body}" fill="none" stroke="url(#cr)" stroke-width="1.1"/></svg>`;
}
// The light behind the glass: the top game's label, reduced to a handful of dots and blown up again.
function glowOf(game) {
  const c = $('ambient').getContext('2d'),
    fill = () => {
      const [[bg, ...ink]] = inksOf(game),
        dots = [
          [4, 3, 9, ink[0]],
          [21, 4, 8, ink[1]],
          [6, 15, 9, bg],
          [20, 14, 8, ink[0]],
          [12, 8, 5, ink[2]],
        ];
      c.fillStyle = bg;
      c.fillRect(0, 0, 24, 18);
      for (const [x, y, r, k] of dots) {
        const g = c.createRadialGradient(x, y, 0, x, y, r);
        g.addColorStop(0, k);
        g.addColorStop(1, k + '00');
        c.fillStyle = g;
        c.fillRect(0, 0, 24, 18);
      }
    };
  $('ambient').style.setProperty('--sat', game.label ? 2.2 : 1.35);
  if (!game.label) return fill();
  const im = new Image();
  im.onload = () => {
    const t = document.createElement('canvas');
    t.width = 5;
    t.height = 4;
    const d = t.getContext('2d');
    d.imageSmoothingQuality = 'high';
    d.drawImage(im, 0, 0, 5, 4);
    c.imageSmoothingQuality = 'high';
    c.drawImage(t, 0.4, 0.4, 4.2, 3.2, 0, 0, 24, 18);
  };
  im.onerror = fill;
  im.src = game.label;
}

// ---- library ----
let games = [];
async function showLibrary() {
  games = ((await Store.all('games').catch(() => [])) || []).sort((a, b) => (b.played || b.added) - (a.played || a.added));
  const list = [...games];
  if (!list.some(g => g.id == Demo.id)) list.push(Demo);
  const first = list[0],
    resume = first && (await momentOf(first).then(m => m && opens(m)));
  const lastTime = first.id == Demo.id ? 'A small game to try the controls with, for one to four players' : 'Ready to play';
  glowOf(first);
  $('slot').innerHTML = `${cartridge(first, true)}<div class="mouth">
      <strong>${esc(first.name)}</strong><small>${first.played ? 'Last played ' + ago(first.played) : lastTime}</small>
      <div class="row"><button class="accent" id="play">${resume ? 'Continue' : 'Play'}</button><button id="more">More</button></div></div>`;
  $('slot').querySelector('.cart').onclick = $('play').onclick = () => play(first, { resume: 'auto' }).catch(oops);
  $('more').onclick = () => gameSheet(first);
  if (!isPhone) $('slot').querySelector('.cart').oncontextmenu = e => (e.preventDefault(), gameSheet(first));
  $('shelf').innerHTML = list
    .slice(1)
    .map((g, i) => `<button data-i="${i + 1}">${cartridge(g)}<span>${esc(g.name)}</span></button>`)
    .join('');
  for (const b of $('shelf').querySelectorAll('button')) {
    b.onclick = () => gameSheet(list[b.dataset.i]);
    if (!isPhone) b.oncontextmenu = e => (e.preventDefault(), b.onclick());
  }
  if (!games.length)
    $('shelf').innerHTML = isPhone
      ? '<p class="hint">Your own cartridges go here. Add the files you made from them (.z64, .n64, .v64 or .zip). They stay on this device.</p>'
      : dropHere();
  Steer.home(list);
}
function gameSheet(game) {
  Steer.last = game.id;
  Promise.all([momentOf(game), momentOf(game, 'earlier')])
    .then(all => {
      const [auto, earlier] = all.map(m => (m && opens(m) ? m : null)),
        foreign = all.find(m => m && !opens(m)),
        own = game.id != Demo.id;
      sheet(
        game.name,
        `${foreign ? `<p class="lead">The moment from ${ago(foreign.time)} was kept by another version of Prong and doesn't open in this one.</p>` : ''}
          <div class="list"><button class="accent" data-do="play">${auto ? `Continue from ${ago(auto.time)}` : 'Play'}</button>
          ${earlier ? `<button data-do="earlier">An earlier moment, from ${ago(earlier.time)}</button>` : ''}
          ${auto ? '<button data-do="fresh">Start from the title screen</button>' : ''}
          <button data-do="together">Play together online</button></div>
      ${
        own
          ? `<h3>This cartridge</h3><div class="list"><button data-do="rename">Rename</button>
      <button data-do="export">Save its game data to a file</button><button data-do="import">Load game data from a file</button>
      <button data-do="remove">Remove from this device</button></div>`
          : ''
      }`,
        body =>
          act(body, {
            play: () => {
              closeSheet();
              return play(game, { resume: 'auto' });
            },
            earlier: () => {
              closeSheet();
              return play(game, { resume: 'earlier' });
            },
            fresh: () => {
              closeSheet();
              return play(game, {});
            },
            together: () => togetherSheet(game),
            rename: () =>
              sheet(
                'Rename',
                `<input class="field" id="newName" value="${esc(game.name)}" maxlength="60"><p></p><button class="accent" data-do="ok">Save name</button>`,
                b =>
                  act(b, {
                    async ok() {
                      game.name = $('newName').value.trim() || game.name;
                      await Store.put('games', game.id, game);
                      closeSheet();
                      showLibrary();
                    },
                  })
              ),
            async export() {
              const saves = Unstored.get(game.id) ?? (await Store.get('saves', game.id));
              if (!saves) return toast('This game has not saved anything yet.');
              return exportSaves(game, saves);
            },
            import: () =>
              pick(async file => {
                await importSaves(game, file);
                toast('Game data loaded. The next start uses it.');
              }),
            remove: () =>
              sheet(
                `Remove ${game.name}?`,
                `<p class="lead">The cartridge file, its saves and its save states are deleted from this device. This can't be undone.</p>
                  <div class="two"><button data-do="no">Keep it</button><button class="accent stop" data-do="yes">Remove</button></div>`,
                b =>
                  act(b, {
                    no: closeSheet,
                    async yes() {
                      Unstored.delete(game.id);
                      for (const s of ['games', 'roms', 'saves']) await Store.remove(s, game.id);
                      await Store.remove('kv', codeOf(game));
                      await Store.remove('kv', drawingOf(game));
                      for (const k of ['auto', 'earlier', 'old', 'quick', 1, 2, 3]) await Store.remove('states', game.id + ':' + k);
                      closeSheet();
                      showLibrary();
                      toast('Removed.');
                    },
                  })
              ),
          })
      );
    })
    .catch(oops);
}
base64url.to8 = bytes => {
  let s = '';
  for (let i = 0; i < bytes.length; i += 8192) s += String.fromCharCode(...bytes.subarray(i, i + 8192));
  return btoa(s);
};
base64url.from8 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
function exportSaves(game, saves) {
  return download(
    JSON.stringify({
      prong: 1,
      game: game.name,
      id: game.id,
      saves: Object.fromEntries(Object.entries(saves).map(([k, v]) => [k, base64url.to8(v)])),
    }),
    game.name + ' saves.json'
  );
}
async function importSaves(game, file) {
  const bytes = await bytesOf(file),
    saves = (await Store.get('saves', game.id)) || {};
  if (bytes[0] == 123) {
    const j = JSON.parse(untext.decode(bytes));
    if (!j.prong) throw new Error('This file holds no game data.');
    if (j.id != game.id) throw new Error(`This is game data for ${j.game}.`);
    for (const [k, v] of Object.entries(j.saves)) saves[k] = base64url.from8(v);
  } else {
    const kind = /\.eep$/i.test(file.name)
      ? 'eeprom'
      : /\.sra$/i.test(file.name)
        ? 'ram'
        : /\.fla$/i.test(file.name)
          ? 'flash'
          : /\.(mpk|pak)$/i.test(file.name)
            ? 'pak1'
            : null;
    if (!kind) throw new Error('Use a file saved by Prong, or one that ends in .eep, .sra, .fla or .mpk.');
    saves[kind] = bytes;
  }
  await Store.put('saves', game.id, saves);
  Unstored.delete(game.id);
  await Store.remove('states', game.id + ':auto');
}
// Claude's artifact viewer blocks the usual ways and has its own, which asks the player first.
let saver;
const viewerSaves = () => (saver ??= Promise.race([window.claude.use('downloads').catch(() => null), wait4(5000)]));
if (window.claude?.use) viewerSaves();
async function download(text, name) {
  if (window.claude?.use) {
    const files = await viewerSaves();
    if (!files) {
      saver = null;
      throw new Error("Files can't be saved from this page. Open Prong from its own web address for that.");
    }
    return files.save({ filename: name, data: text }).catch(error => {
      if (error?.code != 'declined') throw new Error("The file wasn't saved. " + (error?.message || ''));
    });
  }
  const file = new File([text], name, { type: 'application/json' });
  if (isPhone && navigator.canShare?.({ files: [file] }))
    return navigator.share({ files: [file] }).catch(error => {
      if (error.name != 'AbortError') throw new Error("The file wasn't saved. " + error.message);
    });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(file);
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}
let picked;
function pick(f) {
  picked = f;
  const input = $('file');
  input.value = '';
  input.multiple = f == addFiles;
  input.click();
}
$('file').onchange = async e => {
  const list = [...e.target.files];
  try {
    if (picked == addFiles) await addFiles(list);
    else for (const f of list) await picked(f);
  } catch (error) {
    oops(error);
  }
};
function unreadable({ file, tried }) {
  const advice = isApple && isPhone ? 'In the Files app, copy it to On My iPhone' : 'Download it to this device';
  sheet(
    "That file couldn't be read",
    `<p class="lead">Your ${device} didn't hand over ${esc(file.name)}. Usually it is still in
      ${isApple ? 'iCloud' : 'an online drive'} and not on the ${device} itself, or it was moved after you picked it.</p>
      <p class="lead">${advice}, then choose it again.</p>
      <button class="accent" data-do="again" style="width:100%">Choose the file again</button><p></p><details><summary>Details</summary>
      <pre>${esc(tried.join('\n'))}</pre></details>`,
    body =>
      act(body, {
        again: () => {
          closeSheet();
          pick(addFiles);
        },
      })
  );
}
async function addFiles(files, quiet = false) {
  const added = [];
  let lost;
  for (const f of files) {
    try {
      toast(`Reading ${f.name}`);
      added.push(...(await Cart.add(f)));
    } catch (error) {
      if (error.tried) lost = error;
      oops(error);
    }
  }
  if (lost) unreadable(lost);
  if (added.length) {
    if (!quiet) toast(added.length == 1 ? 'Cartridge added.' : `${added.length} cartridges added.`);
    await showLibrary();
  }
  return added;
}
addEventListener('dragover', e => e.preventDefault());
addEventListener('drop', e => {
  e.preventDefault();
  dragged(false);
  if ($('player').hidden) addFiles([...e.dataTransfer.files]);
});

// ---- the engine: a worker, or this thread where workers can't draw ----
const Engine = {
  turn: 0,
  broken: false,
  waiting: new Map(),
  limits: { stop: 5, saves: 5, ping: 5, saveState: 7, code: 7, init: 90, other: 30 }, // how many seconds without a sign of life mean that it hangs
  async start() {
    const turn = this.turn,
      hear = m => {
        if (turn == this.turn) this.message(m);
      };
    return (this.ready ??= (async () => {
      if (!navigator.gpu) throw noGraphics(false);
      const parts = JSON.parse(document.getElementById('engine-parts').textContent),
        wasm = await unpack('core-wasm'),
        shaders = JSON.parse(untext.decode(await unpack('shaders'))),
        source = untext.decode(await unpack('engine'));
      this.next = 1;
      let audio = null;
      try {
        audio = await Sound.start();
      } catch (error) {
        console.warn('no sound', error);
        toast('This browser gives no sound.');
      }
      const canvas = $('screen');
      let result;
      const boot = async worker => {
        if (worker) {
          const url = URL.createObjectURL(
            new Blob(
              [
                source +
                  `
const page = { postMessage: (m, t) => self.postMessage(m, t), navigator: self.navigator };
page.requestAnimationFrame = self.requestAnimationFrame?.bind(self);
const hear = emulatorMain(page);
self.onmessage = e => hear(e.data);`,
              ],
              { type: 'text/javascript' }
            )
          );
          this.worker = new Worker(url);
          this.worker.onmessage = e => hear(e.data);
          this.worker.onerror = e => hear({ t: 'error', message: e.message });
          this.post = (m, t) => this.worker.postMessage(m, t || []);
        } else {
          const run = new Function(source + '\nreturn emulatorMain;')()({
            postMessage: m => queueMicrotask(() => hear(m)),
            navigator,
            requestAnimationFrame: requestAnimationFrame.bind(window),
          });
          this.post = m => run(m);
        }
        this.pulse = setInterval(() => this.beat(), 500);
        const view = worker ? canvas.transferControlToOffscreen() : canvas;
        return this.call(
          'init',
          { canvas: view, wasm, shaders, audioPort: audio, noJSPI: parts.noJSPI },
          worker ? [view, ...(audio ? [audio] : [])] : []
        );
      };
      const canWork = 'transferControlToOffscreen' in canvas && !parts.page && (await this.probe(parts.probe));
      result = await boot(canWork);
      this.info = { ...result, worker: canWork };
      return this;
    })().catch(error => {
      if (turn == this.turn) this.restart();
      throw /adapter/.test(error.message) ? noGraphics(true) : error;
    }));
  },
  // Lets go of an engine that has failed or doesn't answer, so that the next start makes a new one.
  restart() {
    this.turn++;
    try {
      if (this.worker) this.worker.terminate();
      else this.post?.({ t: 'quit' });
    } catch {}
    this.giveUp(new Error('The engine was started again.'));
    this.ready = this.worker = this.post = this.info = Player.stat = null;
    this.broken = false;
    clearInterval(this.pulse);
    Sound.drop();
    const old = $('screen');
    old.replaceWith(old.cloneNode());
    arrange.last = null; // a canvas can only be handed over once
  },
  giveUp(error) {
    const all = [...this.waiting.values()];
    this.waiting.clear();
    for (const w of all) w.fail(error);
  },
  // Twice a second. Counting beats instead of time leaves out what the page has slept through.
  beat() {
    this.quiet++;
    let hangs = false;
    for (const w of this.waiting.values()) if (--w.left <= 0) hangs = true;
    if (hangs) this.message({ t: 'error', message: "The engine doesn't answer any more." });
    // it reports every second while a game runs
    else if (this.quiet == 10 && Player.running && !document.hidden) this.call('ping').catch(() => {});
  },
  // Asks a small worker whether workers can draw here. Phones answer at once.
  probe(limit = 3000) {
    const look = async () => {
      try {
        const adapter = await navigator.gpu.requestAdapter();
        postMessage(!!adapter && 'OffscreenCanvas' in self && !!new OffscreenCanvas(1, 1).getContext('webgpu'));
      } catch {
        postMessage(false);
      }
    };
    return new Promise(done => {
      try {
        const w = new Worker(URL.createObjectURL(new Blob([`(${look})()`])));
        w.onmessage = e => {
          w.terminate();
          done(e.data);
        };
        w.onerror = () => done(false);
        setTimeout(() => done(false), limit);
      } catch {
        done(false);
      }
    });
  },
  call(t, m = {}, transfer) {
    return new Promise((done, fail) => {
      if (!this.post || this.broken) return fail(new Error('The engine is not running.'));
      const id = this.next++,
        limit = 2 * (this.limits[t] || this.limits.other);
      this.waiting.set(id, { done, fail, limit, left: limit });
      this.post({ ...m, t, id }, transfer);
    });
  },
  send(t, m) {
    this.post?.({ ...m, t });
  },
  message(m) {
    this.quiet = 0;
    for (const w of this.waiting.values()) w.left = w.limit;
    if (m.t == 'error' && !m.whole) {
      this.broken = true;
      this.giveUp(new Error(m.message));
    }
    if (m.t != 'reply') return this.on[m.t]?.(m);
    const w = this.waiting.get(m.id);
    this.waiting.delete(m.id);
    m.e ? w?.fail(new Error(m.e)) : w?.done(m.r);
    if (m.broken) this.message({ t: 'error', message: m.e });
  },
};
async function unpack(id) {
  const s = document.getElementById(id).textContent,
    raw = base64url.from8(s.trim());
  return through(raw, new DecompressionStream('gzip'));
}

// ---- playing ----
const Player = { game: null, running: false, speed: 1 };
// Kept moments of a game: "auto" is the newest, "earlier" the last one of the time before, "old" one that could not be opened.
const momentOf = (game, slot = 'auto') => Store.get('states', game.id + ':' + slot).catch(() => null);
const Unstored = new Map(); // what a game saved and this device refused to store: tried again, and offered as a file
const touch = new TouchController($('touch'));
Pads.send = (i, v) => Engine.send('pad', { i, v });
// A game's code as this build of the core translated it, from one session to the next.
const codeOf = game => 'code:' + game.id;
// The versions of the drawing program that it needs. They are compiled again each time, so any build can use the list.
const drawingOf = game => 'drawing:' + game.id;
async function loadGame(game, { state, saves, ports, clock, region } = {}) {
  const rom = game.id == Demo.id ? await unpack('demo-rom') : await Cart.rom(game.id),
    kept = await Store.get('kv', codeOf(game)).catch(() => null),
    drawing = await Store.get('kv', drawingOf(game)).catch(() => null);
  const info = await Engine.call('load', {
    rom,
    state,
    saves: saves ?? Unstored.get(game.id) ?? (await Store.get('saves', game.id)),
    ports,
    clock,
    region,
    expansion: settings.expansion,
    code: kept?.core == Build.core ? kept.data : null,
    drawing,
  });
  Player.game = game;
  Player.info = info;
  Player.kept = false;
  return info;
}
async function play(game, { resume } = {}) {
  // resume: which kept moment to go on from
  Player.busy = true;
  showPlayer();
  $('hint').classList.add('boot');
  $('hint').textContent = Engine.ready && !Engine.broken ? 'Starting' : 'Preparing the graphics. The first start takes a little longer.';
  let moment = resume ? await momentOf(game, resume) : null,
    info,
    trouble = null;
  if (moment && !opens(moment)) {
    trouble = 'version';
    await setAside(game, resume);
    moment = null;
  }
  try {
    for (;;) {
      try {
        if (Engine.broken) Engine.restart();
        await Engine.start();
        Player.borrowed = false;
        await configure();
        info = await loadGame(game, { state: moment?.data, ports: portKinds() });
        break;
      } catch (error) {
        if (!moment || !Engine.broken) throw error;
        console.error('moment', error);
        await setAside(game, resume);
        moment = null;
        trouble = 'damaged';
      } // the moment itself brings the engine down: go without it
    }
    if (info.trouble) {
      trouble = info.trouble;
      await setAside(game, resume);
    }
    if (game.id != Demo.id) {
      game.played = Date.now();
      await Store.put('games', game.id, game).catch(() => {});
    } else Demo.played = Date.now();
    $('hint').textContent = '';
    run();
    if (trouble)
      toast(
        `The moment you left at ${trouble == 'version' ? 'comes from another version of Prong' : "can't be opened any more"}, ` +
          'so the game starts from its title screen.'
      );
    else tellKeys();
  } catch (error) {
    $('hint').textContent = '';
    hidePlayer();
    throw error;
  } finally {
    $('hint').classList.remove('boot');
    Player.busy = false;
  }
}
// A moment that doesn't open here is kept under another name: a later version may still read it.
async function setAside(game, slot) {
  const moment = await momentOf(game, slot);
  if (moment)
    await Store.put('states', game.id + ':old', moment)
      .then(() => Store.remove('states', game.id + ':' + slot))
      .catch(error => console.error('set aside', error));
}
const portKinds = () => [0, 1, 2, 3].map(i => (i < Math.max(Pads.second ? 2 : 1, Pads.ports.length) ? 1 : 0));
Pads.changed = () => {
  showPads();
  arrange();
  tellReady();
  if (Player.running && !Net.room) Engine.call('ports', { value: portKinds() }).catch(oops);
};
async function configure() {
  if (Engine.post) await Engine.call('video', { value: { filter: settings.filter, trim: settings.trim } });
  arrange();
}
function run() {
  if (Engine.broken) return stopped();
  if (Player.held) $('hint').textContent = '';
  Player.held = false;
  Player.running = true;
  stir();
  showBar();
  Engine.send('visible', { value: true });
  Engine.call('start').catch(() => {});
  wakeLock(true);
}
async function pause() {
  if (!Player.running) return;
  Player.running = false;
  touch.release();
  wakeLock(false);
  await Engine.call('stop').catch(() => {});
}
let lockHeld;
async function wakeLock(on) {
  try {
    if (on) lockHeld ??= await navigator.wakeLock?.request('screen');
    else {
      await lockHeld?.release();
      lockHeld = null;
    }
  } catch {
    lockHeld = null;
  }
}
const jpeg = shot => {
  if (!shot) return null;
  const c = document.createElement('canvas');
  c.width = shot.width;
  c.height = shot.height;
  c.getContext('2d').putImageData(new ImageData(shot.data, shot.width, shot.height), 0, 0);
  return c.toDataURL('image/jpeg', 0.82);
};
// What the game itself saved and the exact moment are stored apart, so that one failing doesn't cost the other.
// Returns what went wrong with each. An engine that has failed has nothing worth keeping, and what was there stays.
async function keep(slot = 'auto') {
  const game = Player.game,
    wrong = {};
  if (!game || Net.playing || Player.borrowed) return wrong;
  if (Engine.broken) return { state: new Error('The game had stopped.') };
  try {
    await storeSaves(await Engine.call('saves'));
  } catch (error) {
    console.error('saves', error);
    wrong.saves = error;
  }
  try {
    const s = await Engine.call('saveState'),
      shot = jpeg(s.shot),
      moment = { data: s.data, shot, time: Date.now(), build: Build.page, states: Build.states };
    if (slot == 'auto') {
      const aside = !Player.kept;
      Player.kept = true;
      await Store.moment(game.id, moment, aside).catch(error => {
        if (aside) Player.kept = false;
        throw error;
      });
    } else await Store.put('states', game.id + ':' + slot, moment);
    // a black screen makes a poor label
    const lit = s.shot && s.shot.data.reduce((sum, v, i) => (i % 4 == 3 ? sum : sum + v), 0) / (s.shot.data.length * 0.75) > 14;
    if (shot && lit && game.id != Demo.id) {
      game.label = shot;
      await Store.put('games', game.id, game).catch(() => {});
    }
  } catch (error) {
    console.error('state', error);
    wrong.state = error;
  }
  // last, and nothing to worry about if it fails: it only saves time
  if (slot == 'auto')
    try {
      const data = await Engine.call('code');
      if (data) await Store.put('kv', codeOf(game), { core: Build.core, data });
      const drawing = await Engine.call('drawing');
      if (drawing.length) await Store.put('kv', drawingOf(game), drawing);
    } catch (error) {
      console.warn('code', error);
    }
  return wrong;
}
async function storeSaves(saves) {
  const game = Player.game;
  if (!game || Player.borrowed || !Object.keys(saves).length) return;
  try {
    await Store.put('saves', game.id, saves);
    Unstored.delete(game.id);
  } catch (error) {
    error.first = !Unstored.has(game.id);
    Unstored.set(game.id, saves);
    throw error;
  }
}
const because = error => (isFull(error) ? `, because this ${device}'s storage is full` : '');
async function leave() {
  const game = Player.game,
    slow = setTimeout(() => {
      $('hint').textContent = 'Keeping this moment';
    }, 800);
  let wrong = {};
  const told = Engine.broken;
  Player.busy = true;
  Player.resume = false;
  try {
    await pause();
    if (Net.room) Net.leave();
    wrong = await keep();
    if (Engine.broken) Engine.restart();
  } finally {
    clearTimeout(slow);
    $('hint').textContent = '';
    Player.busy = false;
  }
  Player.game = null;
  hidePlayer();
  if (game && Unstored.has(game.id)) return unstored(game, wrong.saves);
  if (wrong.state && !told) {
    const auto = await momentOf(game);
    toast(
      `This moment couldn't be kept${because(wrong.state)}. ` +
        (auto ? `Continue goes back to the one from ${ago(auto.time)}.` : 'The game will start from its title screen.')
    );
  }
}
function unstored(game, error) {
  // the only copy is the one in memory
  sheet(
    'Not stored',
    `<p class="lead">This ${device} didn't store what ${esc(game.name)} has saved${because(error)}. It is gone once Prong closes, unless you keep
      it in a file${isFull(error) ? ', or free some space and try again' : ''}.</p>
      <div class="list"><button class="accent" data-do="file">Save the game's data to a file</button>
      <button data-do="again">Try to store it again</button></div>`,
    body =>
      act(body, {
        file: () => exportSaves(game, Unstored.get(game.id)),
        async again() {
          await Store.put('saves', game.id, Unstored.get(game.id)).catch(error => {
            throw new Error(`That didn't work either${because(error)}.`);
          });
          Unstored.delete(game.id);
          closeSheet();
          toast('Stored.');
        },
      })
  );
}
// The game can't go on: the core failed, the engine hangs, or the graphics stay away. Nothing broken is kept, so what
// was there before is still good.
async function stopped(m = Player.trouble || {}) {
  const game = Player.game,
    code = Net.room && !Net.room.host && Net.room.code;
  Player.trouble = m;
  Player.resume = false;
  if (Net.room) Net.leave();
  if (!game) return;
  const wrong = m.whole && !Engine.broken ? await keep() : null;
  // in case that is what went wrong
  if (!m.whole) Store.remove('kv', codeOf(game)).catch(() => {});
  Store.remove('kv', drawingOf(game)).catch(() => {});
  Engine.broken = true;
  $('hint').textContent = 'The game stopped.';
  const auto = await momentOf(game);
  if (Player.game != game) return;
  sheet(
    'The game stopped',
    `<p class="lead">${m.whole ? `This ${device}'s graphics stopped working and didn't come back.` : "Prong ran into a problem and can't go on from here."}
      ${wrong && !wrong.state && !Player.borrowed ? 'This moment is kept.' : ''}</p>
      <div class="list">${code ? '<button class="accent" data-do="join">Join the room again</button>' : ''}${
        auto
          ? `<button ${code ? '' : 'class="accent"'}
      data-do="again">Continue from ${ago(auto.time)}</button>`
          : ''
      }
      <button ${code || auto ? '' : 'class="accent"'} data-do="fresh">Start from the title screen</button>
      <button data-do="leave">Back to the library</button></div><details><summary>Details</summary><pre>${esc(m.message || '')}</pre></details>`,
    body =>
      act(body, {
        join: () => {
          closeSheet();
          return leave().then(() => joinRoom(code));
        },
        again: () => {
          closeSheet();
          return play(game, { resume: 'auto' });
        },
        fresh: () => {
          closeSheet();
          return play(game);
        },
        leave: () => {
          closeSheet();
          return leave();
        },
      })
  );
}
function showPlayer() {
  Sound.open();
  $('library').hidden = true;
  $('player').hidden = false;
  showPads();
  arrange();
  const orient = screen.orientation;
  if (isPhone && !isApple && document.documentElement.requestFullscreen)
    document.documentElement
      .requestFullscreen()
      .then(() => orient?.unlock?.())
      .catch(() => {});
}
let newer = false;
const tellNewer = () => {
  if (newer && $('player').hidden) {
    newer = false;
    toast('A new version of Prong is ready. It starts the next time you open it.');
  }
};
function hidePlayer() {
  setTimeout(tellNewer, 4500);
  Player.held = Pads.second = false;
  Sound.close();
  $('player').hidden = true;
  $('library').hidden = false;
  wakeLock(false);
  if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
  showLibrary();
}
function showPads() {
  const pad = Pads.ports.length > 0;
  $('player').classList.toggle(
    'pad',
    settings.touch == 'never' || (settings.touch == 'auto' && (pad || (!isPhone && !settings.seen.touch)))
  );
}

const insets = () => {
  const p = document.createElement('i');
  p.style.cssText =
    'position:fixed;visibility:hidden;padding:' + ['top', 'right', 'bottom', 'left'].map(s => `env(safe-area-inset-${s},0px)`).join(' ');
  document.body.append(p);
  const c = getComputedStyle(p),
    n = v => parseFloat(v) || 0,
    r = { top: n(c.paddingTop), right: n(c.paddingRight), bottom: n(c.paddingBottom), left: n(c.paddingLeft) };
  p.remove();
  return r;
};
function cutoutSide(i) {
  // iPhones report the same inset on both sides, so ask which way the phone is turned
  if (i.left > i.right + 8) return 'left';
  if (i.right > i.left + 8) return 'right';
  if (Math.max(i.left, i.right) < 24) return 'none';
  const a = window.orientation ?? screen.orientation?.angle;
  return a == 90 ? 'left' : a == -90 || a == 270 ? 'right' : 'both';
}
function arrange() {
  const player = $('player');
  if (player.hidden) return;
  const w = player.clientWidth,
    h = player.clientHeight,
    inset = insets(),
    ratio = settings.aspect == 'fill' ? 16 / 9 : 4 / 3,
    pads = !player.classList.contains('pad'),
    bar = !isPhone && !pads,
    at = { w, h, inset, cut: cutoutSide(inset), ratio, pads, size: settings.size, bar };
  let plan = planLayout(at);
  if (settings.layout[plan.mode]) plan = planLayout({ ...at, custom: settings.layout[plan.mode] });
  player.classList.toggle('deck', !!plan.deck);
  player.classList.toggle('over', plan.over);
  player.classList.toggle('docked', bar);
  if (bar) showBar();
  player.dataset.mode = plan.mode;
  $('touch').style.setProperty('--fade', plan.over ? settings.fade : 1);
  if (plan.deck) $('deck').style.top = plan.deck.y + 'px';
  touch.place(plan);
  for (const [id, n] of [
    ['openMenu', 'menu'],
    ['fast', 'fast'],
  ]) {
    const s = plan.spots[n],
      e = $(id).style;
    $(id).hidden = !s && !bar;
    if (!s) {
      $(id).removeAttribute('style');
      continue;
    }
    e.left = s.x - s.w / 2 + 'px';
    e.top = s.y - s.h / 2 + 'px';
    e.width = s.w + 'px';
    e.height = s.h + 'px';
  }
  const { x, y, w: pw, h: ph } = plan.picture,
    link = $('link').style,
    a = plan.spots.menu;
  if (plan.deck) {
    link.left = w / 2 + 'px';
    link.top = a.y + a.h / 2 + 5 + 'px';
  } else {
    link.left = x + pw / 2 + 'px';
    link.top = Math.max(y, inset.top) + 6 + 'px';
  }
  const stage = $('stage').style;
  stage.left = x + 'px';
  stage.top = y + 'px';
  stage.width = pw + 'px';
  stage.height = ph + 'px';
  const dpr = Math.min(devicePixelRatio || 1, 3),
    cw = Math.min(isPhone ? 1920 : 2880, Math.round(pw * dpr)), // as sharp as a 4K screen at full height
    ch = Math.round(cw / ratio),
    key = cw + 'x' + ch;
  if (Engine.post && key != arrange.last) {
    arrange.last = key;
    Engine.call('size', { value: [cw, ch] }).catch(() => {});
  }
}
touch.onchange = arrange;
new ResizeObserver(() => arrange()).observe($('player'));
addEventListener('orientationchange', () => {
  arrange();
  setTimeout(arrange, 350);
});
addEventListener('resize', arrange);
document.addEventListener('visibilitychange', async () => {
  if (document.hidden) {
    if (Player.running && !Net.playing) {
      await pause();
      Player.resume = true;
      await keep();
    }
  } else if (Player.resume && !$('sheet').open) {
    Player.resume = false;
    Sound.unlock();
    run();
    if (Unstored.has(Player.game?.id)) warnUnstored();
  }
});
function poll() {
  requestAnimationFrame(poll);
  if (!$('player').hidden || learning || Steer.pads) Pads.poll();
  learning?.();
  if (Steer.pads) Steer.poll();
}
let learning = null;
addEventListener('gamepadconnected', e => {
  Steer.pads = true;
  tellReady();
  toast(`${Pads.nameOf(e.gamepad)} connected. Press a button to use it.`);
});
addEventListener('gamepaddisconnected', () => {
  Steer.pads = Pads.list().length > 0;
  Steer.rested.clear();
  Pads.poll();
  tellReady();
});
const warnUnstored = () => toast(`This ${device} didn't store what the game has saved. Prong tries again when you leave the game.`);
Engine.on = {
  saves: m =>
    storeSaves(m.saves).catch(error => {
      console.error('saves', error);
      if (error.first) warnUnstored();
    }),
  rumble: m => Pads.rumble(m.bits),
  stat: m => {
    Player.stat = m;
    watchSpeed(m);
    Sound.watch(m.sent);
    Net.stat?.(m);
  },
  error: m => {
    console.error(m.message);
    Player.running = false;
    touch.release();
    wakeLock(false);
    Player.trouble = m;
    if (!Player.busy) stopped(m);
  },
  graphics: m => {
    const h = $('hint'),
      text = 'Bringing the picture back';
    if (m.state == 'lost') {
      if (!h.textContent) h.textContent = text;
    } else if (h.textContent == text) h.textContent = '';
  },
  net: m => Net.out(m),
  desync: m => Net.desync(m),
  waiting: m => Net.waiting(m),
};

// ---- menu during play ----
$('openMenu').onclick = () => menu().catch(oops);
function fast(on = Player.speed == 1) {
  if (Net.playing) return on && toast('Fast forward is off while you play together.');
  if (on == Player.speed > 1) return;
  Player.speed = on ? 3 : 1;
  $('fast').setAttribute('aria-pressed', on);
  Engine.call('speed', { value: Player.speed }).catch(() => {});
}
$('fast').onclick = () => fast();
async function menu() {
  if (Engine.broken && Player.game) return stopped();
  const online = Net.playing;
  if (!online) pause();
  const back = () => {
    if (!online && Player.game && !Player.running) run();
  };
  const inFull = !!document.fullscreenElement,
    key = text => (isPhone ? '' : `<small>${esc(text)}</small>`),
    alone = `<button data-do="states">Save states${key(savingKeys())}</button><button data-do="together">Play together online</button>
      <button data-do="reset">Restart the game</button>`;
  sheet(
    Player.game?.name || 'Menu',
    `<div class="list pair">
      <button class="accent" data-do="resume">Back to the game</button>${online ? '' : alone}
      <button data-do="controls">Controls</button><button data-do="settings">Settings</button>
      ${canFull ? `<button data-do="full">${inFull ? 'Leave full screen' : 'Full screen'}${key('Alt + Enter')}</button>` : ''}
      <button data-do="leave">${online ? 'Leave the room' : 'Back to the library'}</button></div>`,
    body =>
      act(body, {
        resume: closeSheet,
        states: () => statesSheet(back),
        together: () => togetherSheet(Player.game),
        async reset() {
          await Engine.call('reset');
          closeSheet();
        },
        controls: () => controlsSheet(back),
        settings: () => settingsSheet(back),
        full: () => {
          closeSheet();
          return fullScreen();
        },
        leave: () => {
          sheet.closed = null;
          closeSheet();
          return leave();
        },
      }),
    back
  );
}
async function statesSheet(back) {
  const game = Player.game,
    slots = [1, 2, 3, ...(hasKeys() || (await momentOf(game, 'quick')) ? ['quick'] : [])],
    keys = savingKeys(),
    states = Object.fromEntries(await Promise.all(slots.map(async k => [k, await Store.get('states', game.id + ':' + k)])));
  const body = sheet(
    'Save states',
    `<p>A save state keeps the exact moment. The game's own saves are kept as well, by themselves.</p>
      <div class="states">${slots
        .map(k => [k, states[k]])
        .map(
          ([k, s]) => `<figure>${
            s?.shot
              ? `<img class="empty" style="object-fit:cover" src="${s.shot}"
      alt="">`
              : '<span class="empty">Empty</span>'
          }
      <figcaption>${s ? ago(s.time) : k == 'quick' ? '' : 'Slot ' + k}${s && !opens(s) ? ', from another version' : ''}${
        k == 'quick' ? `${s ? ', ' : ''}${keys}` : ''
      }</figcaption>
      <div class="two"><button data-do="save" data-k="${k}">Save</button>
      <button data-do="load" data-k="${k}" ${s && opens(s) ? '' : 'disabled'}>Load</button></div></figure>`
        )
        .join('')}</div>`,
    null,
    back
  );
  act(body, {
    async save(b) {
      const wrong = await keep(b.dataset.k);
      if (wrong.state) throw new Error(`This moment couldn't be stored${because(wrong.state)}.`);
      toast(wrong.saves ? "The moment is stored, but the game's own saves are not." : 'Saved.');
      statesSheet(back);
    },
    async load(b) {
      await Engine.call('loadState', { data: states[b.dataset.k].data });
      closeSheet();
    },
  });
}

// ---- controls ----
function controlsSheet(back) {
  const list = Pads.list(),
    seat = p => (Pads.ports.includes(p.index) ? 'Player ' + (Pads.ports.indexOf(p.index) + 1) : 'Press a button on it'),
    keyboard = hasKeys()
      ? `<h3>Keyboard</h3><div class="list"><button data-do="keys"><span>See and change the keys</span><small>${esc(keysInShort())}</small></button></div>`
      : '';
  sheet(
    'Controls',
    `${isPhone ? '' : keyboard}<h3>Controllers</h3>${
      list.length
        ? `<div class="list">${list
            .map(
              p => `<button data-do="map" data-i="${p.index}">
      <span>${esc(Pads.nameOf(p))}</span><small>${seat(p)}</small></button>`
            )
            .join('')}
      </div>`
        : `<p>Connect a controller by Bluetooth or cable and press a button on it. It is picked up by itself${
            hasTouch ? ', and the touch controls step aside' : ''
          }.</p>`
    }
    ${hasTouch || settings.touch != 'auto' ? touchParts() : ''}
    ${isPhone ? keyboard : ''}`,
    body => {
      if ($('sTouch')) {
        bindSetting('sTouch', 'touch', () => {
          showPads();
          arrange();
        });
        bindSetting('sSize', 'size', arrange);
        bindSetting('sFade', 'fade', arrange);
        bindSetting('sFixed', 'fixedStick');
        if (navigator.vibrate) bindSetting('sHaptics', 'haptics');
      }
      act(body, {
        map: b => learnSheet(+b.dataset.i, back),
        keys: () => keysSheet(back),
        edit: () => {
          sheet.closed = null;
          closeSheet();
          editTouch(back);
        },
      });
    },
    back
  );
}
const touchParts = () => `<h3>Touch controls</h3>
    <div class="set"><span>Show them</span><select id="sTouch"><option value="auto">When no controller is used</option>
    <option value="always">Always</option><option value="never">Never</option></select></div>
    <div class="set"><span>Size</span><input type="range" id="sSize" min="0.75" max="1.15" step="0.05"></div><div class="set">
    <span>Visibility over the picture</span><input type="range" id="sFade" min="0.2" max="1" step="0.05"></div>
    <div class="set"><span>Keep the stick in one place<small>Otherwise it appears under your thumb</small></span>
    <input class="switch" type="checkbox" id="sFixed"></div>
    ${navigator.vibrate ? '<div class="set"><span>Vibrate on press</span><input class="switch" type="checkbox" id="sHaptics"></div>' : ''}
    ${$('player').hidden ? '' : '<p></p><button data-do="edit" style="width:100%">Move the controls</button>'}`;
function editTouch(back) {
  $('player').classList.remove('pad');
  arrange();
  touch.editing = true;
  $('touch').classList.add('editing');
  $('edit').hidden = false;
  $('top').hidden = true;
  let chosen = 'a';
  touch.onpick = n => (chosen = n);
  $('edit').onclick = e => {
    const d = e.target.dataset.do;
    if (d == 'smaller') touch.resize(chosen, 0.92);
    if (d == 'larger') touch.resize(chosen, 1.08);
    if (d == 'reset') {
      delete settings.layout[touch.mode];
      arrange();
    }
    if (d == 'done') {
      touch.editing = false;
      $('touch').classList.remove('editing');
      $('edit').hidden = true;
      $('top').hidden = false;
      settings.save();
      showPads();
      arrange();
      back?.();
    }
  };
}
function learnSheet(index, back) {
  // press-to-assign, for controllers the browser doesn't lay out itself
  const pad = () => Pads.list().find(p => p.index == index),
    names = [...Object.keys(ButtonNames), 'x', 'y'],
    label = n => ButtonNames[n] || (n == 'x' ? 'Stick right' : 'Stick down'),
    ways = { hu: 'D-pad up', hd: 'D-pad down', hl: 'D-pad left', hr: 'D-pad right' },
    source = s => ways[s] || (s[0] == 'b' ? 'Button ' : 'Axis ') + s.slice(1),
    sources = n =>
      (Pads.mapFor(pad())[n] || [])
        .filter(s => !ways[s] || pad().mapping != 'standard')
        .map(source)
        .join(', ') || 'Not set';
  let active = null,
    rest = pad().axes.slice();
  const show = () =>
    sheet(
      'Assign buttons',
      `<p>${Click} a control, then press it on your controller.</p>
        <div class="learn">${names
          .map(
            n => `<button data-do="pick" data-n="${n}"
        aria-pressed="${active == n}">${label(n)}<small>${sources(n)}</small></button>`
          )
          .join('')}
        </div><p></p><div class="two"><button data-do="reset">Use the usual layout</button><button class="accent" data-do="done">Done</button></div>`,
      body =>
        act(body, {
          pick: b => {
            active = b.dataset.n;
            rest = pad().axes.slice();
            show();
          },
          reset: () => {
            delete settings.pads[pad().id];
            settings.save();
            show();
          },
          done: () => {
            sheet.closed = null;
            learning = null;
            controlsSheet(back);
          },
        }),
      () => {
        learning = null;
        back?.();
      }
    );
  let quiet = false;
  learning = () => {
    const p = pad();
    if (!p || !active) return;
    const hat = Pads.hat(p),
      way = hat && (hat.x && hat.y ? '' : hat.y ? (hat.y < 0 ? 'hu' : 'hd') : hat.x < 0 ? 'hl' : 'hr'),
      b = p.buttons.findIndex(b => b.pressed),
      // a D-pad that is one number is no axis, whatever it rests at
      real = v => Math.abs(v) < 1.01,
      a = hat ? -1 : p.axes.findIndex((v, i) => real(v) && real(rest[i] || 0) && Math.abs(v - (rest[i] || 0)) > 0.6 && Math.abs(v) > 0.6);
    if (b < 0 && a < 0 && !hat) {
      quiet = true;
      return;
    }
    if (!quiet || way == '') return;
    quiet = false;
    const analog = active == 'x' || active == 'y';
    if (analog && a < 0) return;
    const pressed = analog ? 'a' + a : b >= 0 ? 'b' + b : way || 'a' + a + (p.axes[a] > 0 ? '+' : '-');
    settings.pads[p.id] ??= structuredClone(Pads.mapFor(p));
    settings.pads[p.id][active] = [pressed];
    settings.save();
    active = names[names.indexOf(active) + 1] || null;
    show();
  };
  learning.wants = () => !!active;
  show();
}
function bindSetting(id, key, then) {
  const e = $(id),
    box = e.type == 'checkbox';
  box ? (e.checked = settings[key]) : (e.value = settings[key]);
  e.addEventListener(e.type == 'range' ? 'input' : 'change', () => {
    settings[key] = box ? e.checked : e.type == 'range' ? +e.value : e.value;
    settings.save();
    then?.();
  });
}

// ---- settings ----
const Shells = [
  ['charcoal', 'Charcoal', '#3f424b'],
  ['lagoon', 'Lagoon', '#0e7d86'],
  ['tangerine', 'Tangerine', '#e2610f'],
  ['plum', 'Plum', '#6d3f9c'],
  ['fern', 'Fern', '#2c8a43'],
  ['cherry', 'Cherry', '#b3242f'],
];
function paint() {
  if (!settings.dark || !Shells.some(s => s[0] == settings.shell)) {
    settings.shell = 'charcoal';
    settings.dark = true;
    settings.save();
  }
  document.documentElement.dataset.shell = settings.shell;
}
function settingsSheet(back) {
  const s = Player.stat;
  sheet(
    'Settings',
    `<div ${hasTouch ? '' : 'hidden'}><h3>Colour of the controls</h3>
      <div class="swatches">${Shells.map(
        ([id, name, c]) => `<button class="swatch" data-do="shell" data-id="${id}" style="--c:${c}"
      aria-label="${name}" aria-pressed="${settings.shell == id}"></button>`
      ).join('')}
      </div></div>
    <h3>Picture</h3><div class="set"><span>Look</span><select id="sFilter"><option value="sharp">Sharp pixels</option>
    <option value="smooth">Smooth</option><option value="scanlines">Television lines</option></select></div><div class="set"><span>Shape</span>
    <select id="sAspect"><option value="4:3">As it was (4:3)</option><option value="fill">Stretched (16:9)</option></select></div><div class="set">
    <span>Hide the black edge<small>Televisions covered it</small></span><input class="switch" type="checkbox" id="sTrim"></div>
    <h3>Sound</h3><div class="set"><span>Volume</span><input type="range" id="sVolume" min="0" max="1" step="0.05"></div><p>${Sound.status()}</p>
    <h3>Console</h3><div class="set"><span>Expansion Pak<small>Extra memory. Applies at the next start</small></span>
    <input class="switch" type="checkbox" id="sExpansion"></div>
    <h3>Playing together</h3><div class="set"><span>Your name</span><input type="text" id="sName" maxlength="16" placeholder="Player"></div>
    <div class="set"><span>Input delay<small>More delay means fewer corrections on slow connections</small></span><select id="sDelay">
    <option value="auto">Automatic</option>${[0, 1, 2, 3, 4, 5, 6].map(n => `<option value="${n}">${n} frame${n == 1 ? '' : 's'}</option>`).join('')}
    </select></div>
    <details><summary>Relay server</summary>
    <p>Some ${isPhone ? 'mobile ' : ''}networks block direct connections. If you have a TURN server, players can meet through it. Write its
    address, user name and password with spaces between them.</p>
    <input class="field" id="sRelay" placeholder="turn:example.org:3478 name password" autocapitalize="off" autocomplete="off" spellcheck="false"></details>
    ${Launch.parts()}
    <h3>More</h3><div class="list"><button data-do="controls">Controls</button>
    <button data-do="backup">Save a backup, without the cartridge files</button><button data-do="restore">Load a backup</button>
    <button data-do="report">How Prong runs here</button></div>
    ${s && Player.game ? `<p>${s.fps.toFixed(1)} pictures a second, ${s.ms.toFixed(1)} ms of work each. Display ${s.hz.toFixed(0)} Hz.</p>` : ''}
    <details><summary>About and licences</summary>
    <p>Prong ${Build.version}, built on ${builtOn(Build.time)}. Build ${Build.page}, engine ${Build.engine}.</p>
    <p>It runs a WebAssembly build of the ares Nintendo 64 core, with paraLLEl-RDP's renderer translated to WebGPU. It contains no
    games and no console firmware. It is not connected with Nintendo.</p>
    <pre>${esc(document.getElementById('licences').textContent.trim())}</pre></details>`,
    body => {
      bindSetting('sFilter', 'filter', configure);
      bindSetting('sAspect', 'aspect', arrange);
      bindSetting('sTrim', 'trim', configure);
      bindSetting('sVolume', 'volume', () => Sound.volume());
      bindSetting('sExpansion', 'expansion');
      bindSetting('sName', 'name', () => Net.room?.tell());
      bindSetting('sDelay', 'delay');
      bindSetting('sRelay', 'relay');
      act(body, {
        shell: b => {
          settings.shell = b.dataset.id;
          settings.save();
          paint();
          for (const s of body.querySelectorAll('.swatch')) s.setAttribute('aria-pressed', s == b);
        },
        controls: () => controlsSheet(back),
        install: () => Launch.install(),
        backup,
        restore: () => pick(restore),
        report: () => reportSheet(back),
      });
    },
    back
  );
}
async function backup() {
  const out = { prongBackup: 1, settings: {}, saves: {}, states: {}, games: await Store.all('games') };
  for (const [k, v] of Object.entries(settings)) if (typeof v != 'function') out.settings[k] = v;
  for (const k of await Store.keys('saves'))
    out.saves[k] = Object.fromEntries(Object.entries(await Store.get('saves', k)).map(([n, v]) => [n, base64url.to8(v)]));
  for (const k of await Store.keys('states')) {
    const s = await Store.get('states', k);
    out.states[k] = { ...s, data: base64url.to8(new Uint8Array(s.data)) };
  }
  return download(JSON.stringify(out), 'Prong backup.json');
}
async function restore(file) {
  let j;
  try {
    j = JSON.parse(untext.decode(await bytesOf(file)));
  } catch {}
  if (!j?.prongBackup) throw new Error('This is not a Prong backup file.');
  Object.assign(settings, j.settings);
  await settings.save();
  for (const g of j.games) if (await Store.get('roms', g.id)) await Store.put('games', g.id, g);
  for (const [k, s] of Object.entries(j.saves))
    await Store.put('saves', k, Object.fromEntries(Object.entries(s).map(([n, v]) => [n, base64url.from8(v)])));
  for (const [k, s] of Object.entries(j.states)) await Store.put('states', k, { ...s, data: base64url.from8(s.data) });
  paint();
  closeSheet();
  showLibrary();
  toast('Backup loaded. Add the cartridge files themselves again if they are missing.');
}
