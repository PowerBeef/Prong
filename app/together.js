// ---- playing together: the lobby, starting in step, and mending a game that drifted apart ----
const Net = {
  room: null,
  playing: false,
  order: [],
  async open(game, host) {
    if (!window.RTCPeerConnection || /(^|\.)claudeusercontent\.com$/.test(location.hostname))
      throw new Error("This page can't connect players to each other. Online play works once Prong runs from its own web address.");
    this.leave();
    this.game = game;
    const room = (this.room = new Room(host));
    room.info = { game: game?.id, gameName: game?.name };
    room.changed = () => this.lobby();
    room.on = (p, m) => this.message(p, m).catch(oops);
    room.trouble = toast;
    room.game = (id, data) => this.packet(id, data);
    room.left = p => this.left(p);
    room.arrived = p => {
      if (this.playing && !this.order.includes(p.id) && p.info.game == this.game.id && this.order.length < 4 && !this.mending) {
        if (!sameEngine(p)) return toast(`${p.info.name} has another version of Prong and can't join.`);
        toast(`${p.info.name} joined.`);
        this.start(this.game, true).catch(oops);
      }
    };
    room.progress = (what, f) => {
      if ($('hint')) $('hint').textContent = f < 1 ? `Receiving ${Math.round(f * 100)}%` : '';
    };
    return room;
  },
  leave() {
    const was = this.playing,
      room = this.room;
    this.playing = false;
    this.order = [];
    if (room) {
      room.broadcast({ k: 'bye' });
      room.closed = true;
      setTimeout(() => room.close(), 200);
    }
    this.room = null;
    $('link').textContent = '';
    $('hint').textContent = '';
    if (was) Engine.call('netStop').catch(() => {});
  },
  gameFor(id) {
    return id == Demo.id ? Demo : games.find(g => g.id == id);
  },
  hostPeer() {
    return this.room?.peers.get(this.room.hostId);
  },

  lobby() {
    if (!this.playing && this.view) this.view();
    this.label();
  },
  label() {
    if (!this.playing) return;
    const s = this.last,
      worst = s ? Math.max(0, ...s.rtt) : 0;
    $('link').textContent = `${this.order.length} players${worst ? `, ${Math.round(worst)} ms` : ''}`;
  },
  stat(m) {
    if (m.net) {
      this.last = m.net;
      this.label();
    }
  },
  async firstDelay(live) {
    // from the distance between the devices; after that every device keeps adjusting it by itself
    let far = 0;
    for (const p of live) {
      try {
        for (const s of (await p.pc.getStats()).values())
          if (s.type == 'candidate-pair' && s.nominated && s.currentRoundTripTime) far = Math.max(far, s.currentRoundTripTime * 1000);
      } catch {}
    }
    return Math.max(1, Math.min(6, Math.round((far / 2 / 16.7) * 0.6 + 0.8)));
  },

  // The host decides everything that has to be equal, sends it, and the players start at the same frame.
  async start(game, state) {
    const room = this.room,
      live = room.live().filter(p => p.info.game == game.id && sameEngine(p));
    if (!live.length) throw new Error('Nobody else is ready with this cartridge yet.');
    this.order = [room.id, ...live.map(p => p.id)].slice(0, 4);
    this.ready = new Set();
    const delay = settings.delay == 'auto' ? await this.firstDelay(live) : +settings.delay;
    let data = null,
      saves = null;
    if (state) {
      await Engine.call('netPause', { value: true }).catch(() => {});
      data = (await Engine.call('saveState')).data;
    } else saves = Unstored.get(game.id) ?? (await Store.get('saves', game.id)) ?? {};
    const setup = (this.setup = {
      game: game.id,
      order: this.order,
      delay,
      clock: Math.floor(Date.now() / 1000) - new Date().getTimezoneOffset() * 60,
      expansion: settings.expansion,
      state: !!data,
      session: randomId(),
      round: (this.round = ((this.round || 0) + 1) & 255),
      engine: Build.engine,
    });
    for (const p of live) {
      p.say({ k: 'start', ...setup });
      if (data) await p.give('state', data);
      else p.say({ k: 'saves', saves: Object.fromEntries(Object.entries(saves).map(([k, v]) => [k, base64url.to8(v)])) });
    }
    await this.enter(setup, { data, saves });
    this.ready.add(room.id);
    this.go();
  },
  async enter(setup, { data, saves }) {
    // the same on every device
    this.playing = true;
    Player.borrowed = !this.room.host;
    this.view = null;
    sheet.closed = null;
    closeSheet();
    const game = this.gameFor(setup.game);
    showPlayer();
    $('hint').textContent = 'Getting in step';
    if (Engine.broken) Engine.restart();
    await Engine.start();
    await pause();
    await configure();
    Player.speed = 1;
    $('fast').setAttribute('aria-pressed', false);
    await Engine.call('speed', { value: 1 });
    const keepExpansion = settings.expansion;
    settings.expansion = setup.expansion;
    let info;
    try {
      info = await loadGame(game, {
        state: data,
        saves: saves || {},
        ports: setup.order
          .concat([0, 0, 0])
          .slice(0, 4)
          .map((id, i) => (i < setup.order.length ? 1 : 0)),
        clock: setup.clock,
      });
    } finally {
      settings.expansion = keepExpansion;
    }
    if (info.trouble) throw new Error("The host's game doesn't open here.");
    await Engine.call('netStart', {
      players: setup.order.length,
      me: setup.order.indexOf(this.room.id),
      round: setup.round,
      delay: settings.delay == 'auto' ? setup.delay : +settings.delay,
      auto: settings.delay == 'auto',
      host: this.room.host,
    });
  },
  go() {
    if (!this.room?.host || this.order.some(id => !this.ready.has(id) && (id == this.room.id || this.room.peers.has(id)))) return;
    this.room.broadcast({ k: 'go', session: this.setup.session });
    this.begin();
  },
  begin() {
    $('hint').textContent = '';
    run();
    this.label();
    if (Player.game.id != Demo.id) {
      Player.game.played = Date.now();
      Store.put('games', Player.game.id, Player.game);
    }
  },
  async message(p, m) {
    if (m.k == 'start') {
      this.setup = m;
      this.order = m.order;
      this.round = m.round; // whoever becomes the host goes on counting
      this.pending = {};
      if (m.engine != Build.engine) {
        this.setup = null;
        throw new Error('The host has another version of Prong, so the two games would drift apart. Both need the newest one.');
      }
      if (!this.gameFor(m.game)) {
        p.say({ k: 'missing' });
        throw new Error("The host started a game you don't have.");
      }
    } else if (m.k == 'saves' || (m.k == 'data' && m.what == 'state')) {
      const setup = this.setup;
      if (!setup) return;
      await this.enter(
        setup,
        m.k == 'saves' ? { saves: Object.fromEntries(Object.entries(m.saves).map(([k, v]) => [k, base64url.from8(v)])) } : { data: m.data }
      );
      p.say({ k: 'ready', session: setup.session });
    } else if (m.k == 'ready' && m.session == this.setup?.session) {
      this.ready.add(p.id);
      this.go();
    } else if (m.k == 'go' && m.session == this.setup?.session) this.begin();
    else if (m.k == 'desync' && this.room.host) this.mend();
    else if (m.k == 'bye') p.fail();
  },
  // Players talk to each other directly. Where two guests can't, the host passes their packets on.
  out(m) {
    const p = this.room?.peers.get(this.order[m.to]);
    if (p?.open) return this.pass(p, m.data, m.fast);
    const host = this.hostPeer();
    if (!host?.open || this.room.host) return;
    const b = new Uint8Array(m.data.byteLength + 4);
    b.set([240, m.to, this.order.indexOf(this.room.id), m.fast ? 1 : 0]);
    b.set(new Uint8Array(m.data), 4);
    this.pass(host, b.buffer, m.fast);
  },
  pass(p, data, fast) {
    const c = fast ? p.fast : p.main;
    if (c.readyState == 'open' && (!fast || c.bufferedAmount < 20000)) c.send(data);
  },
  packet(id, data) {
    const h = new Uint8Array(data, 0, Math.min(4, data.byteLength));
    let from = this.order.indexOf(id);
    if (h[0] == 240) {
      if (this.order[h[1]] != this.room.id) {
        const p = this.room.peers.get(this.order[h[1]]);
        if (this.room.host && p?.open) this.pass(p, data, h[3]);
        return;
      }
      from = h[2];
      data = data.slice(4);
    }
    if (from >= 0) Engine.send('net', { from, data });
  },
  desync(m) {
    console.warn('desync', m);
    if (this.room?.host) this.mend();
    else this.hostPeer()?.say({ k: 'desync' });
  },
  async mend() {
    if (this.mending) return;
    this.mending = true;
    try {
      toast('Putting everyone back in step.');
      await this.start(this.game, true);
    } catch (error) {
      oops(error);
    } finally {
      setTimeout(() => (this.mending = false), 3000);
    }
  },
  waiting(m) {
    const names = m.players.map(i => this.room?.peers.get(this.order[i])?.info.name || 'the other player');
    $('hint').textContent = names.length ? `Waiting for ${names.join(' and ')}` : '';
  },
  left(p) {
    toast(`${p.info.name || 'A player'} left.`);
    if (!this.playing) return;
    const seat = this.order.indexOf(p.id);
    if (p.id == this.room.hostId || this.room.live().length == 0) {
      const code = this.room.host ? null : this.room.code;
      this.leave();
      const alone = () => {
        if (Player.game && !Player.running) run();
      };
      Player.running = false;
      Engine.call('stop');
      touch.release();
      sheet(
        'The connection is gone',
        `<p class="lead">${code ? 'The host left, or one of you lost the network.' : 'Everyone else left, or you lost the network.'} The game can
          go on from here for you alone.</p>
          <div class="list">${code ? '<button class="accent" data-do="again">Join the room again</button>' : ''}
          <button ${code ? '' : 'class="accent"'} data-do="alone">Keep playing alone</button><button data-do="stop">Back to the library</button></div>`,
        b =>
          act(b, {
            again: () => {
              sheet.closed = null;
              return joinRoom(code);
            },
            alone: closeSheet,
            stop: () => {
              sheet.closed = null;
              closeSheet();
              return leave();
            },
          }),
        alone
      );
      return;
    }
    if (seat >= 0 && this.room.host) this.start(this.game, true).catch(oops); // everyone goes on from the host's copy
  },
};

function togetherSheet(game) {
  Net.view = null;
  const back = () => {
    if (Player.game && !Player.running && !Net.playing) run();
    else if (!Net.playing) Net.leave();
  };
  sheet(
    'Play together',
    `<p class="lead">Two to four players, each on their own device, connected directly to each other. Everyone needs the same cartridge file.</p>
      <div class="list"><button class="accent join" data-do="host">Open a room</button></div><h3>Join a room</h3>
      <input class="field code-in" id="roomCode" placeholder="Room code" maxlength="8" autocapitalize="characters" autocomplete="off"
      autocorrect="off" spellcheck="false">
      <p></p><button data-do="join" style="width:100%">Join</button>
    <details><summary>Without a meeting service</summary>
    <p>Room codes use a public message service to introduce the players. If you'd rather not, or it is blocked where you are, two players can
    swap invite texts in any chat app.</p>
    <div class="list"><button data-do="invite">Make an invite text</button><button data-do="answer">I got an invite text</button></div></details>`,
    body => {
      act(body, {
        host: () => hostRoom(game),
        join: () => joinRoom($('roomCode').value),
        invite: () => inviteText(game),
        answer: () => answerText(),
      });
      $('roomCode').addEventListener('keydown', e => {
        if (e.key == 'Enter') joinRoom(e.target.value).catch(oops);
      });
    },
    back
  );
}
const people = room => {
  // in seat order, which the host decides
  const all = [
      { name: settings.name || 'You', you: true, game: room.info.game, host: room.host, id: room.id },
      ...room.live().map(p => ({ ...p.info, host: p.id == room.hostId, id: p.id })),
    ],
    seats = (room.host ? room.info.seats : Net.hostPeer()?.info.seats) || [],
    seat = p => (p.host ? -1 : seats.includes(p.id) ? seats.indexOf(p.id) : 9),
    other = p => !p.you && p.build?.engine != Build.engine,
    state = p =>
      p.host ? 'Host' : other(p) ? 'Another version' : p.game && p.game == Net.game?.id ? 'Ready' : p.you ? '' : 'Needs the cartridge';
  all.sort((a, b) => seat(a) - seat(b));
  return `<ul class="people">${all
    .map(
      (p, i) => `<li><b>${i + 1}</b>
  <span>${esc(p.name)}${p.you && settings.name ? ' (you)' : ''}</span><small>${state(p)}</small></li>`
    )
    .join('')}
  </ul>`;
};
// Two builds would drift apart, so they can't start together. Says who has to update, and offers it where that is here.
const versions = room => {
  const others = room.live().filter(p => p.info.name && !sameEngine(p) && (room.host || p.id == room.hostId));
  if (!others.length) return '';
  const names = others.map(p => esc(p.info.name)).join(' and ');
  if (others.every(older))
    return `<p class="lead">${names} ${others.length > 1 ? 'have' : 'has'} an older version of Prong. It has to be updated there first.</p>`;
  return `<p class="lead">Your Prong is older than the one ${names} ${others.length > 1 ? 'have' : 'has'}.</p>
    <button class="accent" data-do="update" style="width:100%">Update Prong</button><p></p>`;
};
const choose = game => game || Player.game || games[0] || Demo;
async function hostRoom(game) {
  game = choose(game);
  const code = Room.code(),
    room = await Net.open(game, true),
    link = location.protocol.startsWith('http') ? location.href.split('#')[0] + '#join-' + code : '';
  sheet('Your room', `<p>Opening the room</p><div class="bar"><i style="width:40%"></i></div>`, null, () => {
    if (!Net.playing) {
      Net.leave();
      if (Player.game && !Player.running) run();
    }
  });
  await room.meet(code).catch(error => {
    if (Net.room != room) return;
    togetherSheet(game);
    throw error;
  });
  if (Net.room != room) return; // the sheet was closed in the meantime
  Net.view = () => {
    const ready = room.live().filter(p => p.info.game == Net.game.id && sameEngine(p)).length,
      seats = [room.id, ...room.live().map(p => p.id)];
    if (String(seats) != String(room.info.seats)) {
      room.info.seats = seats;
      room.tell();
    }
    sheet(
      'Your room',
      `<p>Tell your friends this code${link ? ' or send them the link' : ''}.</p><div class="code">${code}</div>
        <p></p>${link ? '<button data-do="share" style="width:100%">Send the link</button>' : ''}${people(room)}${versions(room)}<div class="set">
        <span>Cartridge</span>
        <select id="roomGame">${[...games, ...(games.some(g => g.id == Demo.id) ? [] : [Demo])]
          .map(
            g => `<option
        value="${g.id}" ${g.id == Net.game.id ? 'selected' : ''}>${esc(g.name)}</option>`
          )
          .join('')}
        </select></div><div class="stay">
        <button class="accent join"
        data-do="go" ${ready ? '' : 'disabled'}>${ready ? `Start with ${ready + 1} players` : 'Waiting for someone to join'}</button>
        </div>`,
      body => {
        act(body, {
          share: () =>
            navigator.share
              ? navigator.share({ title: 'Prong', text: `Join my game. Room code ${code}`, url: link }).catch(() => {})
              : navigator.clipboard.writeText(link).then(() => toast('Link copied.')),
          go: () => Net.start(Net.game),
          update: () => update(),
        });
        $('roomGame').onchange = e => {
          Net.game = Net.gameFor(e.target.value);
          Object.assign(room.info, { game: Net.game.id, gameName: Net.game.name });
          room.tell();
          Net.lobby();
        };
      },
      sheet.closed
    );
  };
  Net.view();
}
async function joinRoom(code) {
  code = code.toUpperCase().replace(/[^A-Z0-9]/g, '');
  if (code.length != 6) return toast('A room code has six letters and digits.');
  const room = await Net.open(null, false);
  sheet('Joining ' + code, `<p>Looking for the room</p><div class="bar"><i style="width:40%"></i></div>`, null, () => {
    if (!Net.playing) {
      Net.leave();
      if (Player.game && !Player.running) run();
    }
  });
  await room.meet(code).catch(error => {
    if (Net.room != room) return;
    togetherSheet();
    throw error;
  });
  if (Net.room != room) return; // the sheet was closed in the meantime
  Net.view = () => guestView(room);
  Net.view();
  setTimeout(() => {
    if (Net.room == room && !room.live().length) toast('Nobody is answering yet. Check the code, and that the room is still open.');
  }, 12000);
}
function guestView(room) {
  const host = Net.hostPeer()?.info,
    wanted = host?.game,
    have = wanted && Net.gameFor(wanted);
  if (wanted && Net.game?.id != wanted) {
    Net.game = have || { id: wanted, name: host.gameName };
    if (room.info.game != (have ? wanted : null)) {
      room.info = { game: have ? wanted : null };
      room.tell();
    }
  }
  const ready = have
    ? `Playing ${esc(have.name)}. The game starts when the host is ready.`
    : `This room plays ${esc(host?.gameName || 'a game')}, which isn't on this device. Add the same cartridge file to join in.`;
  sheet(
    host ? `${host.name}'s room` : 'Joining',
    host
      ? `${people(room)}${versions(room) || `<p class="lead">${ready}</p>`}
        ${have ? '' : '<button class="accent" data-do="add" style="width:100%">Add cartridge</button>'}`
      : `<p>Looking for the room</p><div class="bar"><i style="width:60%"></i></div>`,
    body =>
      act(body, {
        update: () => update(room.code),
        add: () => {
          pick(async f => {
            await addFiles([f]);
            games = await Store.all('games');
            Net.game = null;
            Net.lobby();
          });
        },
      }),
    sheet.closed
  );
}
async function inviteText(game) {
  game = choose(game);
  const room = await Net.open(game, true);
  toast('Preparing the invite.');
  const invite = await room.invite();
  Net.view = () => {
    if (room.live().length) {
      const start = `<button class="accent join" data-do="go" style="width:100%">Start ${esc(Net.game.name)}</button>`;
      sheet(
        'Your room',
        `${people(room)}${versions(room) || start}`,
        b => act(b, { go: () => Net.start(Net.game), update: () => update() }),
        sheet.closed
      );
    }
  };
  sheet(
    'Invite text',
    `<h3 style="margin-top:6px">Send this to your friend</h3><textarea class="field" readonly id="inviteOut">${invite}</textarea><p></p>
      <button data-do="copy" style="width:100%">Copy</button><h3>Then paste their reply here</h3>
      <textarea class="field" id="replyIn" placeholder="The reply starts with PRONG"></textarea><p></p>
      <button class="accent" data-do="ok" style="width:100%">Connect</button>`,
    body => act(body, { copy: () => copyText(invite), ok: () => room.accept($('replyIn').value) }),
    () => {
      if (!Net.playing) Net.leave();
    }
  );
}
function answerText() {
  sheet(
    'Answer an invite',
    `<h3 style="margin-top:6px">Paste the invite text</h3><textarea class="field" id="inviteIn" placeholder="It starts with PRONG"></textarea><p></p>
      <button class="accent" data-do="ok" style="width:100%">Make a reply</button>`,
    body =>
      act(body, {
        async ok() {
          const text = $('inviteIn').value,
            room = await Net.open(null, false),
            reply = await room.answer(text);
          Net.view = () => {
            if (room.live().length) guestView(room);
          };
          sheet(
            'Your reply',
            `<p>Send this back. The game appears here as soon as your friend has pasted it.</p><textarea class="field" readonly>${reply}</textarea>
              <p></p><button class="accent" data-do="copy" style="width:100%">Copy</button>`,
            b => act(b, { copy: () => copyText(reply) }),
            () => {
              if (!Net.playing) Net.leave();
            }
          );
        },
      })
  );
}
addEventListener('pagehide', () => Net.room?.broadcast({ k: 'bye' }));
const copyText = s =>
  navigator.clipboard.writeText(s).then(
    () => toast('Copied.'),
    () => toast('Select the text and copy it by hand.')
  );

// A link to a room ends with its code.
const roomIn = address => address.match(/#join-([A-Z0-9]{6})$/i)?.[1].toUpperCase();
function meetAt(code) {
  togetherSheet();
  $('roomCode').value = code;
  return joinRoom(code);
}

// ---- begin ----
const Demo = {
  id: 'swirlwind',
  name: 'Swirlwind',
  title: 'SWIRLWIND',
  size: 0,
  played: 0,
  label: document.getElementById('demo-label').textContent.trim(),
};
(async () => {
  await settings.load();
  paint();
  $('openSettings').onclick = () => settingsSheet();
  $('addGame').onclick = () => pick(addFiles);
  $('playTogether').onclick = () => togetherSheet();
  poll();
  await showLibrary();
  const code = roomIn(location.href);
  if (code) {
    history.replaceState(null, '', location.pathname + location.search);
    meetAt(code).catch(oops);
  }
  Launch.listen();
  const old = { id: 'demo' }; // the game that came with Prong before. What it has kept is of no use to anybody
  Promise.all([momentOf(old), Store.get('kv', codeOf(old))])
    .then(left => left.some(Boolean) && forgetGame(old))
    .catch(() => {});
  if (Store.memory) toast("This window doesn't keep anything. Games and saves are gone once it closes.");
  navigator.serviceWorker?.addEventListener('message', e => {
    if (e.data == 'newer') {
      newer = true;
      tellNewer();
    }
  });
  if ('serviceWorker' in navigator && (location.protocol == 'https:' || location.hostname == 'localhost'))
    // optional companion file: play without a connection
    navigator.serviceWorker.register('sw.js?page=' + encodeURIComponent(location.pathname.split('/').pop() || './')).catch(() => {});
})().catch(oops);
