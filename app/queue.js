// Holds what the core has produced until the speaker asks for it. The core and the speaker never run at
// exactly the same rate, so playback is stretched by up to half a percent to keep the queue near its target.
class SoundQueue {
  constructor(rate, wait) {
    this.rate = rate;
    this.size = 32768;
    this.ring = new Float32Array(this.size * 2);
    this.write = this.read = this.level = this.gain = this.got = 0;
    this.playing = this.paused = false;
    this.volume = 1;
    this.target = wait * 48000;
  }
  feed(data) {
    if (data == 'pause') {
      this.paused = true;
      return;
    }
    if (data == 'resume') {
      this.paused = false;
      return;
    }
    if (data == 'flush') {
      this.read = this.write;
      this.playing = false;
      return;
    }
    const n = data.length / 2;
    this.got += n;
    if (this.write - this.read + n > this.size - 8) this.read = this.write - this.target; // far behind: drop the oldest
    for (let i = 0; i < n; i++) {
      const k = ((this.write + i) % this.size) * 2;
      this.ring[k] = data[i * 2];
      this.ring[k + 1] = data[i * 2 + 1];
    }
    this.write += n;
  }
  render(l, r) {
    const n = l.length,
      held = this.write - this.read;
    this.level += ((held - this.level) * 0.02 * n) / 128;
    if (!this.playing && held >= this.target) {
      this.playing = true;
      this.level = held;
    }
    const drift = Math.max(-0.006, Math.min(0.006, ((this.level - this.target) / this.target) * 0.01)),
      step = (48000 / this.rate) * (1 + drift);
    for (let i = 0; i < n; i++) {
      const on = this.playing && !this.paused && this.write - this.read > 4;
      this.gain += ((on ? this.volume : 0) - this.gain) * 0.004;
      if (this.write - this.read > 4) {
        const p = Math.floor(this.read),
          f = this.read - p,
          a = (p % this.size) * 2,
          b = ((p + 1) % this.size) * 2,
          c = ((p + 2) % this.size) * 2,
          z = ((p + this.size - 1) % this.size) * 2,
          s = this.ring;
        for (let k = 0; k < 2; k++) {
          const y0 = s[z + k],
            y1 = s[a + k],
            y2 = s[b + k],
            y3 = s[c + k],
            v = y1 + 0.5 * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0)));
          (k ? r : l)[i] = v * this.gain;
        }
        if (this.playing && !this.paused) this.read += step;
      } else {
        l[i] = r[i] = 0;
        if (this.playing && !this.paused) this.playing = false;
      }
    }
  }
}
