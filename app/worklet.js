class N64Audio extends AudioWorkletProcessor {
  constructor() {
    super();
    this.queue = new SoundQueue(sampleRate, 0.055);
    this.told = 0;
    this.port.onmessage = ({ data }) => {
      if (data.port) data.port.onmessage = m => this.queue.feed(m.data);
      else if ('volume' in data) this.queue.volume = data.volume;
      else if (data.end) this.ended = true;
    };
  }
  process(_, [out]) {
    this.queue.render(out[0], out[1] || out[0]);
    if (this.queue.got && !this.told) {
      this.told = 1;
      this.port.postMessage('heard');
    }
    return !this.ended;
  }
}
registerProcessor('n64-audio', N64Audio);
