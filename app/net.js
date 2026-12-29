// ---- rooms: finding each other, then direct connections between the players ----
// Two ways to meet. A room code uses public MQTT message brokers as a noticeboard: everything
// posted there is encrypted with a key made from the code. An invite text needs no service at all.
const Brokers = ['wss://broker.emqx.io:8084/mqtt', 'wss://broker.hivemq.com:8884/mqtt', 'wss://test.mosquitto.org:8081/mqtt'];
const relay = () => {
  const [urls, username, credential] = (settings.relay || '').trim().split(/\s+/);
  return /^turns?:/.test(urls) ? [{ urls, username, credential }] : [];
};
const Ice = [{ urls: ['stun:stun.l.google.com:19302', 'stun:stun.cloudflare.com:3478'] }];
const CodeLetters = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
const text = new TextEncoder(),
  untext = new TextDecoder();
const base64url = {
  to: b =>
    btoa(String.fromCharCode(...b))
      .replace(/\+/g, '-')
      .replace(/\//g, '_')
      .replace(/=+$/, ''),
  from: s => Uint8Array.from(atob(s.replace(/-/g, '+').replace(/_/g, '/')), c => c.charCodeAt(0)),
};
const pipe = (data, stream) => through(data, stream);
const randomId = () => base64url.to(crypto.getRandomValues(new Uint8Array(9)));

class Mqtt {
  // just enough of MQTT 3.1.1: connect, subscribe, publish at most once, ping
  constructor(url, topic, onmessage, onopen) {
    const ws = (this.ws = new WebSocket(url, 'mqtt'));
    ws.binaryType = 'arraybuffer';
    this.topic = topic;
    let held = new Uint8Array(0);
    const string = s => {
      const b = text.encode(s);
      return [b.length >> 8, b.length & 255, ...b];
    };
    ws.onopen = () => this.packet(0x10, [...string('MQTT'), 4, 2, 0, 50, ...string('prong-' + randomId())]);
    ws.onmessage = e => {
      const b = new Uint8Array(held.length + e.data.byteLength);
      b.set(held);
      b.set(new Uint8Array(e.data), held.length);
      let p = 0;
      for (;;) {
        let q = p + 1,
          size = 0,
          shift = 0,
          more = true;
        while (q < b.length && more) {
          size |= (b[q] & 127) << shift;
          shift += 7;
          more = b[q++] > 127;
        }
        if (more || q + size > b.length) break;
        const kind = b[p] >> 4,
          body = b.subarray(q, q + size);
        p = q + size;
        if (kind == 2 && body[1] == 0) {
          this.packet(0x82, [0, 1, ...string(topic), 0]);
          this.timer = setInterval(() => this.packet(0xc0, []), 25000);
        }
        if (kind == 9) {
          this.ready = true;
          onopen();
        }
        if (kind == 3) onmessage(body.slice(2 + ((body[0] << 8) | body[1]) + (b[p - size - (q - p)] & 6 ? 2 : 0)));
      }
      held = b.slice(p);
    };
    ws.onclose = ws.onerror = () => {
      clearInterval(this.timer);
      this.ready = false;
      this.failed = true;
    };
  }
  packet(head, body) {
    if (this.ws.readyState != 1) return;
    const size = [];
    let n = body.length;
    do {
      size.push(n > 127 ? (n & 127) | 128 : n);
      n >>= 7;
    } while (n);
    this.ws.send(new Uint8Array([head, ...size, ...body]));
  }
  publish(data) {
    if (this.ready) {
      const t = text.encode(this.topic);
      this.packet(0x30, [t.length >> 8, t.length & 255, ...t, ...data]);
    }
  }
  close() {
    clearInterval(this.timer);
    this.ws.onclose = null;
    try {
      this.packet(0xe0, []);
      this.ws.close();
    } catch {}
  }
}

class Noticeboard {
  static async open(code, onmessage) {
    const self = new Noticeboard(),
      salt = text.encode('prong room'),
      base = await crypto.subtle.importKey('raw', text.encode(code), 'PBKDF2', false, ['deriveBits']);
    const bits = new Uint8Array(await crypto.subtle.deriveBits({ name: 'PBKDF2', hash: 'SHA-256', salt, iterations: 150000 }, base, 384));
    self.key = await crypto.subtle.importKey('raw', bits.slice(0, 32), 'AES-GCM', false, ['encrypt', 'decrypt']);
    const topic = 'prong/' + base64url.to(bits.slice(32));
    self.seen = new Set();
    let opened;
    const ready = new Promise((done, fail) => {
      opened = done;
      setTimeout(() => fail(new Error('No meeting service answered. Check the connection, or use an invite text instead.')), 9000);
    });
    self.links = (settings.brokers || Brokers)
      .map(url => {
        try {
          return new Mqtt(
            url,
            topic,
            async data => {
              try {
                const m = JSON.parse(
                  untext.decode(await crypto.subtle.decrypt({ name: 'AES-GCM', iv: data.slice(0, 12) }, self.key, data.slice(12)))
                );
                if (self.seen.has(m.n)) return;
                self.seen.add(m.n);
                onmessage(m);
              } catch {}
            },
            opened
          );
        } catch {
          return null;
        }
      })
      .filter(Boolean);
    try {
      await ready;
    } catch (error) {
      self.close();
      throw error;
    }
    return self;
  }
  async post(message) {
    const n = randomId();
    this.seen.add(n);
    const iv = crypto.getRandomValues(new Uint8Array(12)),
      data = new Uint8Array(await crypto.subtle.encrypt({ name: 'AES-GCM', iv }, this.key, text.encode(JSON.stringify({ ...message, n }))));
    const all = new Uint8Array(12 + data.length);
    all.set(iv);
    all.set(data, 12);
    for (const link of this.links) link.publish(all);
  }
  close() {
    for (const link of this.links || []) link.close();
  }
}

class Peer {
  constructor(room, id) {
    this.room = room;
    this.id = id;
    this.info = {};
    this.open = false;
    const pc = (this.pc = new RTCPeerConnection({ iceServers: settings.ice || [...Ice, ...relay()] }));
    this.incoming = null;
    pc.oniceconnectionstatechange = () => {
      clearTimeout(this.quiet);
      const state = pc.iceConnectionState;
      if (state == 'failed') this.fail();
      else if (state == 'disconnected') this.quiet = setTimeout(() => this.fail(), 12000);
    }; // a short gap in a phone's network is no reason to give up
    this.main = pc.createDataChannel('main', { negotiated: true, id: 0 });
    this.fast = pc.createDataChannel('fast', { negotiated: true, id: 1, ordered: false, maxRetransmits: 0 });
    for (const c of [this.main, this.fast]) c.binaryType = 'arraybuffer';
    this.main.onopen = () => {
      this.open = true;
      room.opened(this);
    };
    this.main.onclose = () => this.fail();
    this.fast.onmessage = e => room.game?.(this.id, e.data);
    this.main.onmessage = e => {
      if (typeof e.data == 'string') {
        const m = JSON.parse(e.data);
        if (m.k == 'blob') this.incoming = { ...m, parts: [], got: 0 };
        else room.message(this, m);
      } else if (this.incoming) this.part(e.data);
      else room.game?.(this.id, e.data);
    };
  }
  part(data) {
    const b = this.incoming;
    b.parts.push(data);
    b.got += data.byteLength;
    this.room.progress?.(b.what, b.got / b.size);
    if (b.got >= b.size) {
      this.incoming = null;
      this.room.message(this, { k: 'data', what: b.what, data: joined(b.parts, b.got) });
    }
  }
  say(m) {
    if (this.main.readyState == 'open') this.main.send(JSON.stringify(m));
  }
  async give(what, data) {
    // large things go in pieces that every browser accepts
    this.say({ k: 'blob', what, size: data.length });
    for (let i = 0; i < data.length; i += 16000) {
      while (this.main.bufferedAmount > 400000) await new Promise(r => setTimeout(r, 10));
      this.main.send(data.slice(i, i + 16000));
    }
  }
  fail() {
    if (this.dead) return;
    this.dead = true;
    this.open = false;
    this.room.lost(this);
    try {
      this.pc.close();
    } catch {}
  }
  gathered() {
    return new Promise(done => {
      if (this.pc.iceGatheringState == 'complete') return done();
      this.pc.onicegatheringstatechange = () => this.pc.iceGatheringState == 'complete' && done();
      setTimeout(done, 2500);
    });
  }
}

class Room {
  constructor(host) {
    this.id = randomId();
    this.host = host;
    this.peers = new Map();
    this.hostId = host ? this.id : null;
  }
  me() {
    return { name: settings.name || (this.host ? 'Host' : 'Guest'), build: Build, ...this.info };
  }
  live() {
    return [...this.peers.values()].filter(p => p.open);
  }
  async meet(code) {
    this.code = code;
    this.board = await Noticeboard.open(code, m => this.notice(m).catch(e => console.warn('notice', e)));
    if (this.closed) return this.board.close();
    const hello = () => this.board?.post({ k: 'hello', from: this.id, host: this.host });
    hello();
    let n = 0;
    this.beat = setInterval(() => {
      if (++n < 20 && (!this.live().length || this.host)) hello();
      else if (!this.host) clearInterval(this.beat);
    }, 2500);
  }
  async notice(m) {
    if (m.from == this.id || (m.to && m.to != this.id)) return;
    let p = this.peers.get(m.from);
    if (p?.dead) {
      this.peers.delete(m.from);
      p = null;
    }
    if (m.k == 'hello') {
      if (m.host) this.hostId = m.from;
      if (p) return;
      if (this.peers.size > 2) {
        if (this.host) this.board.post({ k: 'full', from: this.id, to: m.from });
        return;
      }
      if (this.id > m.from) {
        this.board.post({ k: 'hello', from: this.id, to: m.from, host: this.host });
        return;
      }
      p = this.peer(m.from);
      this.trickle(p);
      await p.pc.setLocalDescription(await p.pc.createOffer());
      this.board.post({ k: 'sdp', from: this.id, to: m.from, sdp: p.pc.localDescription.sdp, type: 'offer' });
    } else if (m.k == 'full') {
      if (!this.live().length) this.trouble?.('This room is full. Four can play.');
    } else if (m.k == 'sdp') {
      if (m.type == 'offer') {
        p ??= this.peer(m.from);
        this.trickle(p);
        await p.pc.setRemoteDescription(m);
        await p.pc.setLocalDescription(await p.pc.createAnswer());
        this.board.post({ k: 'sdp', from: this.id, to: m.from, sdp: p.pc.localDescription.sdp, type: 'answer' });
      } else if (p && p.pc.signalingState == 'have-local-offer') await p.pc.setRemoteDescription(m);
      for (const c of p?.early || []) p.pc.addIceCandidate(c).catch(() => {});
      if (p) p.early = [];
    } else if (m.k == 'ice' && p) {
      if (p.pc.remoteDescription) p.pc.addIceCandidate(m.c).catch(() => {});
      else (p.early ??= []).push(m.c);
    }
  }
  trickle(p) {
    p.pc.onicecandidate = e => {
      if (e.candidate) this.board?.post({ k: 'ice', from: this.id, to: p.id, c: e.candidate.toJSON() });
    };
  }
  peer(id) {
    const p = new Peer(this, id);
    this.peers.set(id, p);
    clearTimeout(p.timer);
    p.timer = setTimeout(() => {
      if (!p.open) p.fail();
    }, 20000);
    return p;
  }
  // Meeting without any service: the host's text travels by message, and the answer comes back the same way.
  async invite() {
    const p = (this.pendingInvite = new Peer(this, 'guest'));
    this.peers.set('guest', p);
    await p.pc.setLocalDescription(await p.pc.createOffer());
    await p.gathered();
    return this.pack({ id: this.id, sdp: p.pc.localDescription.sdp });
  }
  async answer(invite) {
    const m = await this.unpack(invite);
    this.hostId = m.id;
    const p = new Peer(this, m.id);
    this.peers.set(m.id, p);
    await p.pc.setRemoteDescription({ type: 'offer', sdp: m.sdp });
    await p.pc.setLocalDescription(await p.pc.createAnswer());
    await p.gathered();
    return this.pack({ id: this.id, sdp: p.pc.localDescription.sdp });
  }
  async accept(reply) {
    const m = await this.unpack(reply),
      p = this.pendingInvite;
    this.peers.delete('guest');
    p.id = m.id;
    this.peers.set(m.id, p);
    await p.pc.setRemoteDescription({ type: 'answer', sdp: m.sdp });
  }
  async pack(m) {
    return 'PRONG' + base64url.to(await pipe(text.encode(JSON.stringify(m)), new CompressionStream('deflate-raw')));
  }
  async unpack(s) {
    const t = s.replace(/\s/g, '').match(/PRONG([\w-]+)/);
    if (!t) throw new Error('That is not an invite text. Copy the whole message and try again.');
    try {
      return JSON.parse(untext.decode(await pipe(base64url.from(t[1]), new DecompressionStream('deflate-raw'))));
    } catch {
      throw new Error('Part of the invite text is missing. Copy the whole message and try again.');
    }
  }
  opened(p) {
    clearTimeout(p.timer);
    p.say({ k: 'info', id: this.id, host: this.host, ...this.me() });
    this.changed?.();
  }
  lost(p) {
    if (this.closed) return;
    clearTimeout(p.timer);
    const known = p.info.name;
    this.peers.delete(p.id);
    this.changed?.();
    if (known) this.left?.(p);
    else this.trouble?.('One player could not be reached. Some mobile networks block direct connections, and Wi-Fi often helps.');
  }
  message(p, m) {
    if (m.k == 'info') {
      p.info = m;
      if (m.host) this.hostId = p.id;
      this.changed?.();
      if (this.host) this.arrived?.(p);
    } else this.on?.(p, m);
  }
  tell() {
    for (const p of this.live()) p.say({ k: 'info', id: this.id, host: this.host, ...this.me() });
  }
  broadcast(m) {
    for (const p of this.live()) p.say(m);
  }
  close() {
    this.closed = true;
    clearInterval(this.beat);
    this.board?.close();
    for (const p of this.peers.values()) {
      p.dead = true;
      try {
        p.pc.close();
      } catch {}
    }
    this.peers.clear();
  }
  static code() {
    return [...crypto.getRandomValues(new Uint8Array(6))].map(b => CodeLetters[b & 31]).join('');
  }
}
