// ---- which build this is ----
// page: everything in this file. engine: what decides how a game runs; players need the same one. states: changes when
// kept moments of other builds can no longer be read. All written by pack.py.
const Build = JSON.parse(document.getElementById('build').textContent);
const FirstStates = '61003a62'; // moments kept before builds had names
const builtOn = time => new Date(time).toLocaleDateString('en', { year: 'numeric', month: 'long', day: 'numeric' });
const opens = moment => (moment.states || FirstStates) == Build.states;
const sameEngine = p => p.info.build?.engine == Build.engine;
const older = p => !p.info.build || p.info.build.time < Build.time;

// Fetches the newest page and opens it, back in the same room. The offline copy (sw.js) looks after what is stored.
async function update(code) {
  const worker = navigator.serviceWorker?.controller;
  if (worker) {
    toast('Getting the new version.');
    const answer = await new Promise(done => {
      const hear = e => e.data?.refreshed && done(e.data.refreshed);
      navigator.serviceWorker.addEventListener('message', hear);
      worker.postMessage({ refresh: Build.page });
      setTimeout(() => done('failed'), 30000);
    });
    if (answer == 'same') throw new Error("There is no newer version here yet. It can take a few minutes after it's out.");
    if (answer == 'failed') throw new Error("The new version didn't arrive. Check the connection and try again.");
  }
  if (code) location.hash = 'join-' + code;
  location.reload();
}

// ---- how Prong runs here: what a problem report needs, and a check against the reference ----
const Report = {
  check: null, // the last one-minute check of this build
  // short programs that a browser accepts only if it knows the instruction in them
  knows: {
    'tail calls': [0, 97, 115, 109, 1, 0, 0, 0, 1, 4, 1, 96, 0, 0, 3, 2, 1, 0, 10, 6, 1, 4, 0, 18, 0, 11],
    'relaxed SIMD': [
      0, 97, 115, 109, 1, 0, 0, 0, 1, 5, 1, 96, 0, 1, 123, 3, 2, 1, 0, 10, 15, 1, 13, 0, 65, 1, 253, 15, 65, 2, 253, 15, 253, 128, 2, 11,
    ],
  },
  browser() {
    const ua = navigator.userAgent,
      version = /Version\/([\d.]+).*Safari/.exec(ua),
      // the others built on Chromium also say Chrome
      name = /(SamsungBrowser|Firefox|FxiOS|CriOS|EdgA?|OPR)\/([\d.]+)/.exec(ua) || /(Chrome)\/([\d.]+)/.exec(ua),
      names = { SamsungBrowser: 'Samsung Internet', FxiOS: 'Firefox', CriOS: 'Chrome', Edg: 'Edge', EdgA: 'Edge', OPR: 'Opera' },
      system = /iPhone|iPad|Android [\d.]+|Windows|CrOS|Macintosh|Linux/.exec(ua)?.[0] || '';
    const browser = name ? `${names[name[1]] || name[1]} ${name[2]}` : version ? 'Safari ' + version[1] : 'unknown';
    return `${browser}, ${isApple && !/iP/.test(system) ? 'iPad' : system}`;
  },
  async device() {
    const e = Engine.info,
      s = Player.stat,
      room = await navigator.storage?.estimate?.().catch(() => null),
      safe = await navigator.storage?.persisted?.().catch(() => false),
      can = Object.entries(this.knows)
        .filter(([, code]) => WebAssembly.validate(new Uint8Array(code)))
        .map(([name]) => name);
    return [
      ['Prong', `${Build.version}, ${builtOn(Build.time)}, build ${Build.page}, engine ${Build.engine}`],
      ['Browser', this.browser()],
      ['Graphics', e ? [e.gpu || 'no name given', ...e.can, `ready after ${ms(e.openMs)}`].join(', ') : 'known once a game has run'],
      ['Waiting for graphics', 'Suspending' in WebAssembly ? 'in the middle of a picture' : 'not possible, runs the picture again'],
      ['Engine', e ? (e.worker ? 'beside the page' : 'on the page') : 'not started yet'],
      ['WebAssembly', `${can.join(', ') || 'neither tail calls nor relaxed SIMD'}${e ? `, ${e.direct ? '' : 'no '}direct jumps` : ''}`],
      ['Sound', Sound.way ? `${Sound.way}, ${Sound.context.state}` : 'not started yet'],
      ['Screen', `${innerWidth} by ${innerHeight} at ${+devicePixelRatio.toFixed(2)}×${s ? `, ${s.hz.toFixed(0)} Hz` : ''}`],
      ['Storage', room ? `${megabytes(room.usage)} used, ${safe ? 'kept' : 'the browser may clear it'}` : 'unknown'],
      ['Offline copy', navigator.serviceWorker?.controller ? 'yes' : 'no'],
    ];
  },
  // What the GPU was busy with. Not every browser lets a page time that; how long its answers take is always known.
  graphics(g) {
    if (!g?.waits) return 'unknown';
    const answer = `an answer after ${ms(g.wait / g.waits)}`;
    if (!g.fields) return answer;
    const each = (...names) => names.reduce((sum, n) => sum + (g[n] || 0), 0) / g.fields,
      [draw, prepare, screen] = [
        each('ubershader'),
        each('upload', 'tmem_update', 'span_setup', 'tile_binning'),
        each('vi_filter', 'vi_scale'),
      ];
    return `${ms(draw + prepare + screen)} a picture (drawing ${ms(draw)}, before it ${ms(prepare)}, the screen ${ms(screen)}), ${answer}`;
  },
  async minute() {
    // the last minute of play, or nothing
    if (!Engine.post || Engine.broken) return null;
    const r = await Engine.call('report');
    if (!r.fields) return null;
    const m = r.made,
      each = n => count(n / r.fields);
    return [
      ['Game', Player.info?.title || 'none'],
      ['Speed', `${(r.fields / r.seconds).toFixed(1)} pictures a second of ${r.rate}, over ${r.seconds.toFixed(0)} s`],
      ['Work for one picture', `${ms(r.typical)}, the slowest 1% ${ms(r.slow)}, the worst ${ms(r.worst)}`],
      ['Pictures lost', count(r.lost)],
      ['Longest standstill', ms(r.gap)],
      [
        'Code translated',
        `${count(m.blocks)} blocks, ${megabytes(m.bytes)}, ${megabytes(r.inUse)} in use, ${count(r.reused)} parts kept from before`,
      ],
      ['Processor stops', `${each(m.stops)} a picture, code started ${each(m.starts)} times`],
      ['RSP code looked up', `${each(m.lookups)} times a picture, ${each(m.programs)} changes`],
      ['Waits for the graphics', `${count(m.waits)}, ${ms(m.readbackMs)} in all${m.again ? `, ${count(m.again)} run again` : ''}`],
      ['Sent to the graphics', `${megabytes(m.sent / r.seconds)} a second in ${count(m.submits / r.seconds)} parts`],
      [
        'Graphics chip',
        `${this.graphics(r.graphics)}, ${count(r.programs)} drawing programs, ${count(r.expected)} of them kept from before`,
      ],
      ['Memory', megabytes(r.memory)],
      ['Graphics lost', r.losses ? `${r.losses} times` : 'never'],
      ...(Net.playing ? [['Online', `${Net.order.length} players, ${JSON.stringify(Net.last)}`]] : []),
    ];
  },
  checked() {
    const c = this.check;
    if (!c) return null;
    const same = c.sums.filter((s, i) => s === Sums.sums[i]).length,
      all = Sums.sums.length;
    return [
      ['Result', same == all ? `the same as the reference at all ${all} stops` : `different at stop ${firstWrong(c) + 1} of ${all}`],
      ['Speed', `${(c.done / (c.ms / 1000)).toFixed(0)} pictures a second, 60 are needed`],
      ['Work for one picture', `${ms(c.typical)}, the slowest 1% ${ms(c.slow)}, the worst ${ms(c.worst)}`],
      ['Graphics chip', this.graphics(c.graphics)],
      ['When', new Date(c.time).toLocaleString('en', { dateStyle: 'medium', timeStyle: 'short' })],
    ];
  },
  async parts() {
    return [
      ['This device', await this.device()],
      ['The last minute of play', await this.minute().catch(() => null)],
      ['One-minute check', this.checked()],
    ].filter(([, facts]) => facts);
  },
  async text() {
    const lines = (await this.parts()).flatMap(([title, facts]) => ['', title, ...facts.map(([k, v]) => `${k}: ${v}`)]);
    return ['How Prong runs here', ...lines, '', navigator.userAgent].join('\n');
  },
};
const Sums = JSON.parse(document.getElementById('check-sums').textContent);
const firstWrong = c => Sums.sums.findIndex((s, i) => s !== c.sums[i]);
const count = n => (n < 10 ? +n.toFixed(1) : Math.round(n)).toLocaleString('en');
const ms = n => (n < 10 ? n.toFixed(1) : count(n)) + ' ms';
const megabytes = n => (n / 1048576).toFixed(n < 10485760 ? 1 : 0) + ' MB';

async function reportSheet(back) {
  const kept = await Store.get('kv', 'check').catch(() => null);
  Report.check = kept?.page == Build.page ? kept : null; // another build says nothing about this one
  const parts = await Report.parts(),
    rows = facts => `<dl class="facts">${facts.map(([k, v]) => `<div><dt>${k}</dt><dd>${esc(v)}</dd></div>`).join('')}</dl>`;
  if (parts.length < 2 || parts[1][0] == 'One-minute check') parts.splice(1, 0, ['The last minute of play', null]);
  sheet(
    'How Prong runs here',
    `<p class="lead">If something doesn't work well, copy this and put it in your report. Nothing is sent by itself.</p>
      <button class="accent" data-do="copy" style="width:100%">Copy all of it</button>
      ${parts
        .filter(([title]) => title != 'One-minute check')
        .map(([title, facts]) => `<h3>${title}</h3>${facts ? rows(facts) : '<p>Play a game for a minute, then look here again.</p>'}`)
        .join('')}
      ${Player.slow ? `<p class="lead">The graphics chip couldn't keep up. ${slowChip}</p>` : ''}
      <h3>One-minute check</h3>${Report.check ? rows(Report.checked()) : ''}
      <p>Prong plays its built-in game by itself, as fast as this ${device} can, and compares the result with the reference.</p>
      ${
        Player.game
          ? '<p>It needs the engine to itself. Go back to the library first.</p>'
          : `<button data-do="check" style="width:100%">${Report.check ? 'Check again' : 'Start the check'}</button>`
      }`,
    body => act(body, { copy: async () => copyText(await Report.text()), check: () => checkSheet(back) }),
    back
  );
}
async function checkSheet(back) {
  let open = true;
  sheet(
    'One-minute check',
    `<p class="lead" id="checkSays">Preparing the graphics.</p><div class="bar"><i id="checkBar"></i></div>
      <p>Keep Prong open until it is done.</p>`,
    null,
    () => {
      open = false;
      Engine.send('checkStop');
      back?.();
    }
  );
  Player.busy = true; // an engine that fails here is reported here
  try {
    if (Engine.broken) Engine.restart();
    wakeLock(true);
    await Engine.start();
    Engine.on.check = m => {
      if (!open) return;
      $('checkSays').textContent = `Picture ${count(m.done)} of ${count(Sums.fields)}`;
      $('checkBar').style.width = (m.done / Sums.fields) * 100 + '%';
    };
    const r = open && (await Engine.call('check', { rom: await unpack('demo-rom') }));
    if (!open || r.done < Sums.fields) return;
    Report.check = { ...r, page: Build.page, time: Date.now() };
    delete Report.check.made;
    await Store.put('kv', 'check', Report.check).catch(() => {});
    sheet.closed = back;
    reportSheet(back);
    toast(firstWrong(r) < 0 ? 'The same as the reference.' : 'This device gives another result. Please copy the report and send it.');
  } catch (error) {
    if (!open) return;
    sheet.closed = back;
    closeSheet();
    throw error.advice ? error : new Error("The check didn't finish. " + error.message);
  } finally {
    Player.busy = false;
    wakeLock(false);
  }
}
