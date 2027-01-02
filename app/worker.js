// The emulation side. Runs in a worker (or on the page where workers have no WebGPU).
// Everything that enters the core goes through lock(): the core may be suspended while it waits
// for the GPU, and nothing else may call into it during that time.
function emulatorMain(scope) {
  let core,
    gpu,
    context,
    audioPort,
    sent = 0,
    view = null,
    chain = Promise.resolve(),
    running = false,
    speed = 1,
    net = null;
  const pads = new Uint32Array(4);
  let video = { filter: 'sharp', trim: true, aspect: '4:3' },
    size = [640, 480],
    shown = -1,
    visible = true;
  let rumble = 0,
    fieldRate = 60,
    ticks = 0,
    saveHash = '',
    raf = 0;
  let pace = new Pace(),
    fields = 0,
    statTime = 0,
    busyMs = 0;
  const post = (message, transfer) => scope.postMessage(message, transfer || []);
  const lock = work => {
    const result = chain.then(work);
    chain = result.catch(() => {});
    return result;
  };
  const heap = () => core.HEAPU8;

  const saveKinds = ['ram', 'eeprom', 'flash', 'rtc', 'pak1', 'pak2', 'pak3', 'pak4'];
  function readSaves() {
    core._web_save_flush();
    const saves = {};
    saveKinds.forEach((name, n) => {
      const size = core._web_save_size(n);
      if (size) {
        const p = core._web_save_data(n) >>> 0;
        saves[name] = heap().slice(p, p + size);
      }
    });
    return saves;
  }
  function writeSaves(saves) {
    saveKinds.forEach((name, n) => {
      const data = saves?.[name],
        size = core._web_save_size(n);
      if (data && size) heap().set(new Uint8Array(data).subarray(0, size), core._web_save_data(n) >>> 0);
    });
    core._web_reload_saves();
  }
  const hash = data => {
    let h = 2166136261;
    const w = new Uint32Array(data.buffer.slice(data.byteOffset, data.byteOffset + (data.length & ~3)));
    for (let i = 0; i < w.length; i++) h = Math.imul(h ^ w[i], 16777619);
    return h >>> 0;
  };
  function checkSaves() {
    // battery saves reach the page as soon as the game has written them
    const saves = readSaves(),
      key = Object.entries(saves)
        .filter(([k]) => k != 'rtc')
        .map(([k, v]) => k + hash(v))
        .join();
    if (key != saveHash) {
      if (saveHash && (!net || net.host)) post({ t: 'saves', saves });
      saveHash = key;
    }
  }

  function pushAudio(silent) {
    const n = core._web_audio_count();
    if (!n || silent || !audioPort) return;
    const p = core._web_audio() >>> 2,
      data = core.HEAPF32.slice(p, p + n * 2);
    audioPort.postMessage(data, [data.buffer]);
    sent += n;
  }

  async function field() {
    core.HEAPU32.set(pads, core._web_pads() >>> 2);
    const t = performance.now();
    await core.run();
    note(performance.now() - t);
    fields++;
    pushAudio(speed != 1);
  }

  // ---- what the last minute was like, for "How Prong runs here" ----
  const Minute = 3600,
    spent = new Float32Array(Minute), // what each of the last fields took
    seconds = []; // one entry for every second: running totals, and the longest time without a new field in it
  let checking = false,
    ran = 0,
    gap = 0,
    lastField = 0,
    before = { passes: 0, readbacks: 0 };
  function note(ms) {
    spent[ran++ % Minute] = ms;
    busyMs += ms;
  }
  const Counters = { blocks: 0, bytes: 1, rspInUse: 2, inUse: 3, stops: 4, programs: 5, lookups: 6, starts: 16 }; // web_stat() in port.cpp
  function totals() {
    const all = { ...gpu.stats };
    for (const name in Counters) all[name] = core._web_stat(Counters[name]) >>> 0;
    return all;
  }
  function report() {
    const n = Math.min(ran, Minute),
      sorted = spent.slice(0, n).sort(),
      at = share => (n ? sorted[Math.min(n - 1, Math.floor(n * share))] : 0),
      whole = seconds.slice(1), // the totals of the first are where the counting starts
      sum = name => whole.reduce((all, s) => all + s[name], 0),
      now = seconds.at(-1)?.totals,
      made = {};
    for (const name in now) made[name] = now[name] - seconds[0].totals[name];
    return {
      seconds: sum('ms') / 1000,
      fields: sum('fields'),
      lost: sum('lost'),
      typical: at(0.5),
      slow: at(0.99),
      worst: at(1),
      gap: Math.max(0, ...whole.map(s => s.gap)),
      losses: lostCount,
      graphics: { ...gpu.spent },
      programs: gpu.drawing?.made || 0,
      expected: gpu.drawing?.expected || 0,
      inUse: core._web_stat(3) + core._web_stat(2),
      reused,
      translated: core._web_stat(7),
      memory: core.memory.buffer.byteLength,
      hz: pace.hz,
      rate: fieldRate,
      made,
    };
  }

  function present() {
    if (!context || shown == gpu.frameInfo.serial) return gpu.send();
    shown = gpu.frameInfo.serial;
    gpu.present(context, video);
  }

  function housekeeping(now) {
    const r = net ? (core._web_rumble() >> net.me) & 1 : core._web_rumble(); // online, the controller here plays for one seat
    if (r != rumble) {
      rumble = r;
      post({ t: 'rumble', bits: r });
    }
    if (++ticks % 150 == 0) checkSaves();
    if (now - statTime > 1000) {
      const s = totals();
      post({
        t: 'stat',
        fps: (fields * 1000) / (now - statTime),
        ms: fields ? busyMs / fields : 0,
        hz: pace.hz,
        passes: s.passes - before.passes,
        readbacks: s.readbacks - before.readbacks,
        skipped: pace.skipped,
        sent,
        net: net?.status(),
      });
      before = s;
      seconds.push({ ms: now - statTime, fields, lost: pace.skipped, gap, totals: s });
      if (seconds.length > 60) seconds.shift();
      gap = 0;
      statTime = now;
      fields = 0;
      busyMs = 0;
      pace.skipped = 0;
    }
  }

  // the core stopped half way through something
  const crash = error => error instanceof WebAssembly.RuntimeError || (error instanceof RangeError && /stack/i.test(error.message));
  const Ahead = 3; // refreshes whose work the GPU may still have before it
  let pending = false;
  function tick(now) {
    if (!running) return;
    schedule();
    if (pending) return; // the previous fields are still running
    if (gpu.behind > Ahead && performance.now() - lastField < 250) return pace.hold(now);
    const n = pace.due(now, fieldRate, speed);
    if (!n) return;
    pending = true;
    lock(async () => {
      if (!running) return;
      const began = performance.now();
      if (n == 1 && !net && ticks % 60 == 0) gpu.timeField();
      if (net) await net.tick(n);
      else for (let i = 0; i < n; i++) await field();
      if (visible) present();
      else gpu.send();
      gpu.fieldDone();
      const done = performance.now();
      pace.took(done - began, n);
      if (lastField) gap = Math.max(gap, done - lastField);
      lastField = done;
      housekeeping(done);
    })
      .catch(error => {
        if (gpu.lost && !crash(error)) console.warn('during the loss', error);
        else fail(error);
      })
      .finally(() => (pending = false));
  }
  const nextFrame = scope.requestAnimationFrame ? f => scope.requestAnimationFrame(f) : f => setTimeout(() => f(performance.now()), 4);
  function schedule() {
    const id = ++raf;
    nextFrame(t => {
      if (id == raf) tick(t);
    });
  }
  function start() {
    if (running) return;
    running = true;
    lastField = 0;
    pace.reset();
    statTime = performance.now();
    fields = 0;
    busyMs = 0;
    audioPort?.postMessage('resume');
    schedule();
  }
  function stop() {
    running = false;
    audioPort?.postMessage('pause');
  }
  // whole: the console itself is unharmed, so the page may still keep this moment
  function fail(error, whole = false) {
    stop();
    console.error(error);
    post({ t: 'error', message: String(error?.message || error), whole });
  }

  // The browser has taken the graphics device away: memory ran low, a driver failed, or the phone slept for long. The
  // console is unharmed. It goes on from its own copy of memory, on a new device. Runs inside lock(), between two fields.
  let lostCount = 0,
    hurry = null; // while heal() waits: ends the waiting, because somebody wants to stop or to leave
  const losses = [],
    rest = ms => new Promise(done => setTimeout(done, ms));
  async function heal() {
    if (!gpu.lost) return;
    const beat = setInterval(() => post({ t: 'alive' }), 1000),
      now = performance.now();
    let trouble,
      leaving = false;
    const hurried = new Promise(done => {
      hurry = () => {
        leaving = true;
        done();
      };
    });
    post({ t: 'graphics', state: 'lost' });
    try {
      lostCount++;
      losses.push(now);
      while (losses[0] < now - 60000) losses.shift();
      if (losses.length > 5) throw new Error('The graphics keep failing.'); // whatever is being drawn may be what breaks them
      core?._web_gpu_lost();
      const limit = Math.min(20000, 3000 + 2 * (gpu.openMs || 0)),
        late = () =>
          rest(limit).then(() => {
            if (gpu.lost) throw new Error('No answer');
          }); // the first time, everything was compiled as well
      for (const wait of [0, 100, 300, 600, 1000, 2000, 3000, 5000]) {
        await Promise.race([rest(wait), hurried]);
        if (leaving || performance.now() - now > 2 * limit) break;
        try {
          await Promise.race([gpu.open(), late()]);
          context?.configure(surface());
          break;
        } catch (error) {
          trouble = error;
          console.warn('no graphics yet', error);
        }
      }
      if (gpu.lost) throw new Error("The graphics didn't come back. " + (trouble?.message || ''));
    } catch (error) {
      post({ t: 'graphics', state: 'gone' });
      throw error;
    } finally {
      clearInterval(beat);
      hurry = null;
    }
    shown = -1;
    post({ t: 'graphics', state: 'back' });
    net?.outOfStep('graphics'); // what the others have drawn in memory is missing here
  }
  const surface = () => ({ device: gpu.device, format: scope.navigator.gpu.getPreferredCanvasFormat(), alphaMode: 'opaque' });

  async function capture(width = 320) {
    // a small picture for save states and cartridge labels
    const shot = await gpu.capture().catch(() => null);
    if (!shot) return null;
    const w = width,
      h = Math.round((width * 3) / 4),
      out = new Uint8ClampedArray(w * h * 4),
      x0 = 8,
      y0 = 4,
      sw = shot.width - 16,
      sh = shot.height - 8;
    for (let y = 0; y < h; y++)
      for (let x = 0; x < w; x++) {
        const sx = (x0 + ((x + 0.5) * sw) / w) | 0,
          sy = (y0 + ((y + 0.5) * sh) / h) | 0,
          a = (sy * shot.width + sx) * 4,
          b = a + 4,
          o = (y * w + x) * 4;
        for (let k = 0; k < 3; k++) out[o + k] = (shot.data[a + k] + shot.data[b + k]) >> 1;
        out[o + 3] = 255;
      }
    return { width: w, height: h, data: out };
  }

  // ---- netplay: rollback over whatever inputs the page passes in ----
  const Window = 256;
  class Net {
    constructor({ players, me, delay, frame = 0, host, auto, round = 0 }) {
      this.players = players;
      this.me = me;
      this.round = round; // counts how often the host has started everyone: packets of the time before may still arrive
      this.delay = delay;
      this.host = host;
      this.frame = frame;
      this.base = frame;
      this.inputs = Array.from({ length: players }, () => new Uint32Array(Window));
      this.used = Array.from({ length: players }, () => new Uint32Array(Window));
      this.confirmed = Array(players).fill(frame + delay - 1);
      this.acked = Array(players).fill(frame + delay - 1);
      this.remoteFrame = Array(players).fill(frame);
      this.heard = Array(players).fill(performance.now());
      this.rtt = Array(players).fill(0);
      this.advantage = 0;
      this.gone = Array(players).fill(false);
      this.rollbackTo = Infinity;
      this.maxPrediction = 7;
      this.cost = 4;
      this.sums = new Map();
      this.theirs = new Map();
      this.waiting = 0;
      this.rolled = 0;
      this.stalls = 0;
      this.hold = 0;
      this.echo = Array(players).fill([0, 0]);
      this.paused = false;
      this.started = frame - 1;
      this.auto = auto;
      this.late = Array(players).fill(0);
      this.near = Array(players).fill(0);
      this.ask = Array(players).fill(delay);
      this.asked = Array(players).fill(delay);
      this.beat = 0;
      this.mail = !!core._web_mail(0); // the game that comes with Prong draws everybody's own picture, and says itself what has to agree
      core._web_rollback(1);
    }
    others() {
      return [...Array(this.players).keys()].filter(p => p != this.me && !this.gone[p]);
    }
    status() {
      return {
        frame: this.frame,
        delay: this.delay,
        rtt: this.rtt,
        rolled: this.rolled,
        stalls: this.stalls,
        advantage: this.advantage,
        waiting: this.waiting,
      };
    }
    minConfirmed() {
      let m = Infinity;
      for (const p of this.others()) m = Math.min(m, this.confirmed[p]);
      return m == Infinity ? this.frame + 1000 : m;
    }

    send() {
      const last = this.confirmed[this.me],
        now = performance.now() >>> 0;
      for (const p of this.others()) {
        const first = Math.max(this.acked[p] + 1, last - 60),
          count = Math.max(0, last - first + 1),
          d = new DataView(new ArrayBuffer(28 + count * 4));
        d.setUint8(0, 1);
        d.setUint8(1, this.round);
        d.setUint32(2, this.frame);
        d.setUint32(6, this.confirmed[p] + 1);
        d.setUint32(10, first);
        d.setUint8(14, count);
        d.setUint32(15, now);
        d.setUint32(19, this.echo[p][0]);
        d.setUint32(23, this.echo[p][0] ? now - this.echo[p][1] : 0);
        d.setUint8(27, this.ask[p]);
        for (let i = 0; i < count; i++) d.setUint32(28 + i * 4, this.inputs[this.me][(first + i) % Window]);
        post({ t: 'net', to: p, data: d.buffer, fast: true }, [d.buffer]);
      }
    }

    receive(from, buffer) {
      const d = new DataView(buffer);
      if (d.getUint8(1) != this.round || from == this.me || !(from < this.players)) return;
      const now = performance.now() >>> 0;
      this.heard[from] = now;
      this.remoteFrame[from] = Math.max(this.remoteFrame[from], d.getUint32(2));
      this.acked[from] = Math.max(this.acked[from], d.getUint32(6) - 1);
      this.echo[from] = [d.getUint32(15), now];
      const back = d.getUint32(19);
      if (back) {
        const rtt = Math.max(1, now - back - d.getUint32(23));
        this.rtt[from] = this.rtt[from] ? this.rtt[from] * 0.9 + rtt * 0.1 : rtt;
      }
      this.asked[from] = d.getUint8(27);
      const first = d.getUint32(10),
        count = d.getUint8(14);
      for (let i = 0; i < count; i++) {
        const f = first + i;
        if (f != this.confirmed[from] + 1) continue;
        const v = d.getUint32(28 + i * 4);
        this.inputs[from][f % Window] = v;
        this.confirmed[from] = f;
        if (f <= this.started && this.used[from][f % Window] != v) this.rollbackTo = Math.min(this.rollbackTo, f);
      }
    }

    inputFor(p, f) {
      return f <= this.confirmed[p]
        ? f < this.base + this.delay && f > this.confirmed[p] - Window
          ? this.inputs[p][f % Window]
          : this.inputs[p][f % Window]
        : this.gone[p]
          ? 0
          : this.inputs[p][this.confirmed[p] % Window];
    }

    async simulate(f, fresh, again = 0) {
      // again: how many fields follow until something is seen
      if (fresh) await core.snapshot(f);
      if (f % 60 == 0) this.sums.set(f, this.mail ? core.HEAPU32[((core._web_rdram() >>> 0) + 0x300) >>> 2] : core._web_checksum(0) >>> 0);
      if (this.mail) core._web_mail(0x8000 | (this.me << 8) | again);
      const words = core._web_pads() >>> 2;
      for (let p = 0; p < 4; p++) {
        const v = p < this.players ? this.inputFor(p, f) : 0;
        if (p < this.players) this.used[p][f % Window] = v;
        core.HEAPU32[words + p] = v;
      }
      this.started = Math.max(this.started, f); // from here on an input that comes in for this frame has to be corrected, even while it runs
      const t = performance.now();
      await core.run();
      const ms = performance.now() - t;
      this.cost = this.cost * 0.95 + ms * 0.05;
      note(ms);
    }

    // A guess costs a slow phone more than a fast one. Everybody tells the others how early their input should
    // set out, so that it needs only as much guessing here as this device can take. The delay is each player's own.
    adapt() {
      const comfort = Math.min(this.limit(), Math.max(1, Math.min(4, Math.floor(6 / this.cost)))); // about 6 ms of corrections per field
      for (const p of this.others()) {
        const l = this.frame - this.confirmed[p];
        if (l > comfort) this.late[p]++;
        else if (l > comfort - 1) this.near[p]++;
      }
      if (++this.beat % 90) return; // now and then a late packet is fine, a steady share of them is not
      for (const p of this.others()) {
        if (this.late[p] > 22) this.ask[p] = Math.min(6, this.ask[p] + 1);
        else if (this.late[p] < 5 && this.near[p] < 20) this.ask[p] = Math.max(1, this.ask[p] - 1);
        this.late[p] = this.near[p] = 0;
      }
      if (this.auto && this.others().length) {
        const want = Math.max(...this.others().map(p => this.asked[p]));
        if (want) this.delay += Math.sign(want - this.delay);
      }
    }
    limit() {
      return Math.min(this.maxPrediction, Math.max(1, Math.floor((1000 / fieldRate - 2) / Math.max(0.5, this.cost)) - 1));
    }

    outOfStep(reason) {
      this.paused = true;
      this.begged = performance.now();
      post({ t: 'desync', frame: this.frame, reason });
    } // waits for the host's copy, and asks again when none comes

    async tick(n) {
      if (this.paused) {
        if (this.begged && performance.now() - this.begged > 4000) this.outOfStep('still');
        this.send();
        return;
      }
      for (let i = 0; i < n; i++) {
        // the local controller takes effect "delay" frames from now, everywhere
        while (this.confirmed[this.me] < this.frame + this.delay) this.inputs[this.me][++this.confirmed[this.me] % Window] = pads[0];
        this.send();
        if (this.rollbackTo < this.frame) {
          const from = this.rollbackTo;
          this.rollbackTo = Infinity;
          if (!(await core.restore(from))) return this.outOfStep('log');
          core._web_show(0);
          for (let f = from; f < this.frame; f++) {
            await this.simulate(f, f > from, this.frame - f);
            core._web_audio_count();
          }
          core._web_show(1);
          this.rolled += this.frame - from;
        }
        this.compare();
        const known = this.minConfirmed(),
          limit = this.limit();
        this.adapt();
        if (this.frame - known > limit) {
          this.stalls++;
          this.waiting = known;
          const silent = this.others().filter(p => performance.now() - this.heard[p] > 1500);
          if (silent.length != this.silent) post({ t: 'waiting', players: silent });
          this.silent = silent.length;
          return;
        }
        if (this.silent) {
          this.silent = 0;
          post({ t: 'waiting', players: [] });
        }
        this.waiting = 0;
        // whoever is ahead waits now and then, so that both sides carry the same share of prediction
        let ahead = -Infinity;
        for (const p of this.others())
          ahead = Math.max(
            ahead,
            this.frame - (this.remoteFrame[p] + ((this.rtt[p] / 2 + performance.now() - this.heard[p]) * fieldRate) / 1000)
          );
        if (ahead > -Infinity) this.advantage = this.advantage * 0.95 + ahead * 0.05;
        if (this.advantage > 1 && ++this.hold > 12) {
          this.hold = 0;
          this.advantage -= 0.5;
          return;
        }
        await this.simulate(this.frame, true);
        this.frame++;
        fields++;
        pushAudio(false);
      }
    }

    compare() {
      const known = this.minConfirmed();
      for (const [f, sum] of this.sums) {
        if (f > known || f >= this.frame) continue;
        if (!this.reported || f > this.reported) {
          this.reported = f;
          const d = new DataView(new ArrayBuffer(10));
          d.setUint8(0, 2);
          d.setUint8(1, this.round);
          d.setUint32(2, f);
          d.setUint32(6, sum);
          for (const p of this.others()) post({ t: 'net', to: p, data: d.buffer.slice(0) });
        }
        for (const p of this.others()) {
          const other = this.theirs.get(p + ':' + f);
          if (other !== undefined) {
            this.theirs.delete(p + ':' + f);
            if (other != sum) {
              post({ t: 'desync', frame: f, reason: 'checksum' });
            } else this.agreed = f;
          }
        }
        if (f < known - 600) this.sums.delete(f);
      }
    }
    checksum(from, buffer) {
      const d = new DataView(buffer);
      if (d.getUint8(1) == this.round) this.theirs.set(from + ':' + d.getUint32(2), d.getUint32(6));
    }
  }

  // Save states carry their size and memory in front (state.cpp). Returns what is wrong with one, or nothing.
  const memoryOf = state => {
    const d = new DataView(state.buffer, state.byteOffset, state.length);
    return d.byteLength > 32 && d.getUint32(0, true) == 0x4e363453 ? d.getUint32(16, true) * 8 : 0;
  };
  async function insertState(state) {
    heap().set(state, core._web_state_data(state.length) >>> 0);
    const r = await core.state_load();
    if (!r) core._web_recompiler(1);
    return !r ? null : r == 2 ? 'version' : 'damaged';
  }

  const Patience = 1000; // ms that a kept moment may wait for the drawing programs it needs
  // What was translated in earlier sessions saves doing it again. It gets compiled while the game already runs.
  let reused = 0;
  async function reuse(code) {
    try {
      reused = await core.useCode(await expand(code), lock);
    } catch (error) {
      console.error('kept code', error);
    }
  }

  const calls = {
    async init(m) {
      const shaders = JSON.parse(new TextDecoder().decode(unpackTight(m.shaders)));
      gpu = await N64GPU.create(scope.navigator?.gpu, shaders);
      gpu.onlost = why => {
        console.warn('graphics lost', why);
        lock(heal).catch(error => {
          if (running) fail(error, true);
        });
      }; // when nothing runs, the next start tries again
      if (m.canvas) {
        view = m.canvas;
        context = view.getContext('webgpu');
        context.configure(surface());
        await gpu.initPresent(scope.navigator.gpu.getPreferredCanvasFormat());
      }
      audioPort = m.audioPort || null;
      core = await startCore(
        N64Core,
        { wasmBinary: unpackTight(m.wasm), print() {}, printErr: s => console.warn(s), noJSPI: m.noJSPI },
        gpu
      );
      const info = gpu.adapter.info || {},
        can = ['shader-f16', 'subgroups', 'timestamp-query'].filter(f => gpu.adapter.features?.has(f));
      if (info.isFallbackAdapter) can.unshift('drawn by the processor, without a graphics chip');
      return {
        jspi: core.jspi,
        direct: core.direct,
        gpu: [info.vendor, info.architecture, info.description].filter(Boolean).join(' '),
        can,
        openMs: gpu.openMs,
      };
    },
    async load(m) {
      // the cartridge first and the kept moment after it, so that a moment that no longer fits costs nothing else
      if (gpu.lost) await heal();
      const drawing = gpu.drawing.expect(m.drawing || []);
      const rom = new Uint8Array(m.rom);
      let state = null,
        trouble = null;
      if (m.state)
        try {
          state = await expand(m.state);
        } catch (error) {
          console.error('state', error);
          trouble = 'damaged';
        }
      const insert = big => {
          heap().set(rom, core._web_rom(rom.length) >>> 0);
          const code = core._web_load(m.region || 0, big ? 1 : 0);
          if (code) throw new Error('This file does not look like a Nintendo 64 cartridge.');
          net = null;
          core._web_rollback(0);
          core._web_clock(m.clock ?? Math.floor(Date.now() / 1000) - new Date().getTimezoneOffset() * 60);
          for (let p = 0; p < 4; p++) core._web_port(p, m.ports?.[p] ?? (p == 0 ? 1 : 0));
          if (m.saves) writeSaves(m.saves);
          core._web_recompiler(1);
          core._web_power();
          saveHash = '';
          checkSaves();
          gpu.blank();
          shown = -1;
        },
        wanted = m.expansion !== false,
        had = state && memoryOf(state);
      insert(had ? had > 4 << 20 : wanted); // a moment needs the memory the console had then
      const info = core._web_game_info();
      fieldRate = (m.region ? m.region == 2 : info & 4) ? 50 : 59.94;
      pace = new Pace();
      if (state) {
        trouble = await insertState(state);
        if (trouble) insert(wanted);
        else await Promise.race([drawing, rest(Patience)]); // the game goes on in the middle, and draws all of it at once
      }
      reused = 0;
      if (m.code) reuse(m.code);
      return {
        trouble,
        title: core.UTF8ToString(core._web_title()).trim(),
        id: core.UTF8ToString(core._web_game_id()),
        pak: !!(info & 1),
        rumble: !!(info & 2),
        pal: fieldRate == 50,
      };
    },
    async start() {
      if (gpu.lost)
        try {
          await heal();
        } catch (error) {
          return fail(error, true);
        }
      start();
    },
    ping() {},
    report,
    stop() {
      stop();
      return chain;
    },
    async reset() {
      core._web_power();
      shown = -1;
    },
    speed(m) {
      speed = m.value;
      audioPort?.postMessage('flush');
    },
    video(m) {
      Object.assign(video, m.value);
      shown = -1;
      if (!running) present();
    },
    size(m) {
      size = m.value;
      if (view) {
        view.width = size[0];
        view.height = size[1];
        shown = -1;
        if (gpu?.frame) present();
      }
    },
    ports(m) {
      for (let p = 0; p < 4; p++) core._web_port(p, m.value[p]);
    },
    saves() {
      return readSaves();
    },
    async setSaves(m) {
      writeSaves(m.saves);
      core._web_power();
      saveHash = '';
    },
    async saveState() {
      const n = await core.state_save(),
        p = core._web_state_data(0) >>> 0;
      return { data: await squeeze(heap().slice(p, p + n)), shot: await capture() };
    },
    async loadState(m) {
      const state = await expand(m.data).catch(() => {
          throw new Error('This save state is damaged.');
        }),
        had = memoryOf(state),
        has = core._web_rdram_size();
      if (had && had != has)
        throw new Error(
          `This save state was made with the Expansion Pak ${had > has ? 'on' : 'off'}. Change that in Settings, then start the game again.`
        );
      const trouble = await insertState(state);
      if (trouble)
        throw new Error(trouble == 'version' ? 'This save state comes from another version of Prong.' : 'This save state is damaged.');
      shown = -1;
      if (gpu.frame && !running) present();
    },
    // Translated code worth keeping for the next session, or nothing if there is none that isn't kept already.
    async code() {
      return core._web_code_unsaved() ? squeeze(core.keepCode()) : null;
    },
    // The drawing programs that this game used, for its next start.
    drawing() {
      return gpu.drawing?.uses() || [];
    },
    shot(m) {
      return capture(m.width);
    },
    sound(m) {
      audioPort = m.port;
      if (running) audioPort.postMessage('resume');
    },
    netStart(m) {
      net = new Net(m);
      audioPort?.postMessage('flush');
    },
    netStop() {
      net = null;
      core._web_mail(0);
      core._web_rollback(0);
    },
    netDelay(m) {
      if (net) net.maxPrediction = m.prediction;
    },
    netGone(m) {
      if (net) net.gone[m.player] = true;
    },
    netPause(m) {
      if (net) {
        net.paused = m.value;
        net.begged = 0;
      }
    },
    netFrame() {
      return net ? net.frame : 0;
    },
    // The one-minute check (hand.js): as many fields as this device can do, one after the other. Every one takes its own
    // turn in lock(), so that nothing else has to wait for the end of it.
    async check(m) {
      checking = true;
      await lock(() => calls.load({ rom: m.rom, ports: Check.ports, clock: 0 }));
      const sums = [],
        times = new Float32Array(Check.fields),
        first = totals(),
        before = { ...gpu.spent },
        started = performance.now();
      let done = 0;
      for (; done < Check.fields && checking; done++) {
        await lock(async () => {
          const at = core._web_pads() >>> 2;
          for (let p = 0; p < 4; p++) core.HEAPU32[at + p] = Check.hand(done, p);
          const t = performance.now();
          if (done % 10 == 5) gpu.timeField();
          await core.run();
          times[done] = performance.now() - t;
          core._web_audio_count();
          present();
          gpu.fieldDone();
          if (done % 2) await gpu.queue.onSubmittedWorkDone(); // no more than two pictures ahead of the GPU
          if ((done + 1) % Check.every == 0) {
            await core.sync();
            sums.push(core._web_checksum(1) >>> 0);
          }
          if (gpu.lost) throw new Error('The graphics device was lost during the check.');
        });
        if (done % 30 == 0) post({ t: 'check', done });
      }
      const ms = performance.now() - started,
        last = totals(),
        made = {};
      for (const name in last) made[name] = last[name] - first[name];
      const sorted = times.slice(0, done).sort();
      const graphics = {};
      for (const name in gpu.spent) graphics[name] = gpu.spent[name] - (before[name] || 0);
      return { done, ms, sums, made, graphics, typical: sorted[done >> 1], slow: sorted[Math.floor(done * 0.99)], worst: sorted[done - 1] };
    },
    netChecksum() {
      return core._web_checksum(0) >>> 0;
    },
  };
  // These may not wait for the core: they carry live input.
  const instant = {
    pad(m) {
      pads[m.i] = m.v;
    },
    net(m) {
      if (!net) return;
      const kind = new Uint8Array(m.data)[0];
      if (kind == 1) net.receive(m.from, m.data);
      else if (kind == 2) net.checksum(m.from, m.data);
    },
    visible(m) {
      visible = m.value;
    },
    checkStop() {
      checking = false;
    },
    quit() {
      running = false;
      raf++;
      if (gpu) {
        gpu.onlost = null;
        try {
          gpu.device.destroy();
        } catch {}
      }
      audioPort = null;
    }, // on the page, where there is no worker to end
  };
  // Plain memory only: Safari on iPhone can fail to read back a Blob made here.
  const joined = (parts, n) => {
    const all = new Uint8Array(n);
    let at = 0;
    for (const p of parts) {
      const b = p instanceof Uint8Array ? p : new Uint8Array(p);
      all.set(b, at);
      at += b.length;
    }
    return all;
  };
  async function through(data, stream) {
    const w = stream.writable.getWriter(),
      r = stream.readable.getReader(),
      parts = [];
    let n = 0;
    const feed = (async () => {
      for (let i = 0; i < data.length; i += 262144) await w.write(data.slice(i, i + 262144));
      await w.close();
    })();
    feed.catch(() => {});
    for (;;) {
      const { done, value } = await r.read();
      if (done) break;
      parts.push(value);
      n += value.length;
    }
    await feed;
    return joined(parts, n);
  }
  const squeeze = data => through(data, new CompressionStream('gzip'));
  const expand = data => through(data, new DecompressionStream('gzip'));

  return async message => {
    const m = message;
    if (instant[m.t]) return instant[m.t](m);
    if (['stop', 'saves', 'saveState'].includes(m.t)) hurry?.();
    try {
      const r = ['init', 'stop', 'check'].includes(m.t) ? await calls[m.t](m) : await lock(() => calls[m.t](m));
      post({ t: 'reply', id: m.id, r });
    } catch (error) {
      console.error(m.t, error);
      post({ t: 'reply', id: m.id, e: String(error?.message || error), broken: crash(error) });
    }
  };
}
