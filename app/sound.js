// ---- sound ----
// First choice: an audio worklet, fed straight from the engine. Where a browser refuses that, or takes it and stays
// silent, the page itself queues short blocks. On iPhones a web page's sound obeys the silent switch unless a media
// element is playing, so one plays silence for as long as a game is open.
const Sound = {
  way: null,
  heard: false,
  open() {
    // has to be called while a tap is being handled
    const C = window.AudioContext || window.webkitAudioContext;
    if (!C) return;
    if (!this.context) {
      try {
        this.context = new C({ latencyHint: 'interactive', sampleRate: 48000 });
      } catch {
        this.context = new C();
      }
      this.context.onstatechange = () => this.changed?.();
    }
    this.wanted = true;
    this.unlock();
  },
  unlock() {
    if (!this.wanted || !this.context) return;
    try {
      if (navigator.audioSession && navigator.audioSession.type != 'playback') navigator.audioSession.type = 'playback';
    } catch {}
    if (this.context.state != 'running') this.context.resume().catch(() => {});
    if (isApple && !document.hidden) {
      if (!this.silence) {
        const a = (this.silence = document.createElement('audio'));
        a.src = quiet();
        a.loop = true;
        a.preload = 'auto';
        a.setAttribute('playsinline', '');
        a.setAttribute('x-webkit-airplay', 'deny');
        a.disableRemotePlayback = true;
        a.title = 'Prong';
      }
      if (this.silence.paused)
        this.silence.play().then(
          () => (this.loud = true),
          () => {}
        );
    }
  },
  close() {
    this.wanted = false;
    this.silence?.pause();
    this.context?.suspend().catch(() => {});
  },
  drop() {
    // the engine that fed this is gone
    this.node?.port.postMessage({ end: true });
    this.node?.disconnect();
    this.node = this.queue = this.way = null;
    clearInterval(this.timer);
  },
  async start() {
    // returns the port the engine writes to
    if (!this.context) this.open();
    if (!this.context) return null;
    this.drop();
    const pipe = new MessageChannel(),
      code = document.getElementById('worklet').textContent;
    this.heard = false;
    try {
      await (this.module ??= this.context.audioWorklet
        .addModule(URL.createObjectURL(new Blob([code], { type: 'text/javascript' })))
        .catch(error => {
          this.module = null;
          throw error;
        })); // once: its name can't be registered twice
      const node = (this.node = new AudioWorkletNode(this.context, 'n64-audio', { numberOfInputs: 0, outputChannelCount: [2] }));
      node.port.onmessage = () => {
        this.heard = true;
      };
      node.onprocessorerror = () => this.swap();
      node.connect(this.context.destination);
      node.port.postMessage({ port: pipe.port1 }, [pipe.port1]);
      this.way = 'worklet';
    } catch {
      this.blocks(pipe.port1);
    }
    this.volume();
    return pipe.port2;
  },
  blocks(port) {
    // blocks of 512 frames, timed to the sample, 70 ms ahead
    this.way = 'blocks';
    const c = this.context,
      rate = c.sampleRate,
      queue = (this.queue = new SoundQueue(rate, 0.03)),
      out = c.createGain();
    out.connect(c.destination);
    let next = 0;
    const fill = () => {
      if (c.state != 'running') return;
      const now = c.currentTime * rate;
      if (next < now + 0.005 * rate) next = Math.ceil(now + 0.03 * rate);
      for (; next < now + 0.07 * rate; next += 512) {
        const b = c.createBuffer(2, 512, rate);
        queue.render(b.getChannelData(0), b.getChannelData(1));
        const s = c.createBufferSource();
        s.buffer = b;
        s.connect(out);
        s.start(next / rate);
      }
    };
    port.onmessage = e => {
      queue.feed(e.data);
      this.heard = true;
      fill();
    };
    clearInterval(this.timer);
    this.timer = setInterval(fill, 12);
  },
  swap() {
    if (this.way != 'worklet') return;
    this.node.disconnect();
    this.node = null;
    const pipe = new MessageChannel();
    this.blocks(pipe.port1);
    this.volume();
    Engine.call('sound', { port: pipe.port2 }, [pipe.port2]).catch(() => {});
  },
  volume() {
    const v = this.muted ? 0 : settings.volume ** 2;
    this.node?.port.postMessage({ volume: v });
    if (this.queue) this.queue.volume = v;
  },
  watch(sent) {
    // once a second while a game runs, with how many samples the engine has sent
    if (!this.context) return;
    if (this.context.state != 'running') {
      if (++this.stuck == 3) toast(isPhone ? 'Tap the screen to turn the sound on.' : 'Click the game to turn the sound on.');
      return;
    }
    this.stuck = 0;
    if (this.way == 'worklet' && !this.heard && sent > 96000) this.swap();
  },
  stuck: 0,
  muted: false,
  status() {
    const c = this.context;
    if (!c || !this.way) return 'Starts with the first game.';
    if (c.state != 'running') return `Waiting for a ${isPhone ? 'tap' : 'click'} on the game.`;
    if (this.muted) return `Turned off with ${Keys.label(Keys.at('do mute'))}.`;
    if (settings.volume == 0) return 'The volume is at zero.';
    return isPhone ? 'Playing. If you hear nothing, turn up the phone with its volume buttons.' : 'Playing.';
  },
};
function quiet() {
  // half a second of silence
  const n = 24000,
    v = new DataView(new ArrayBuffer(44 + n)),
    word = (o, s) => [...s].forEach((c, i) => v.setUint8(o + i, c.charCodeAt()));
  word(0, 'RIFF');
  v.setUint32(4, 36 + n, true);
  word(8, 'WAVEfmt ');
  v.setUint32(16, 16, true);
  v.setUint16(20, 1, true);
  v.setUint16(22, 1, true);
  v.setUint32(24, 48000, true);
  v.setUint32(28, 48000, true);
  v.setUint16(32, 1, true);
  v.setUint16(34, 8, true);
  word(36, 'data');
  v.setUint32(40, n, true);
  new Uint8Array(v.buffer).fill(128, 44);
  let s = '';
  for (const b of new Uint8Array(v.buffer)) s += String.fromCharCode(b);
  return 'data:audio/wav;base64,' + btoa(s);
}
for (const type of ['pointerup', 'touchend', 'click', 'keydown'])
  addEventListener(type, () => Sound.unlock(), { capture: true, passive: true });
document.addEventListener('visibilitychange', () => {
  if (document.hidden) Sound.silence?.pause();
  else Sound.unlock();
});
