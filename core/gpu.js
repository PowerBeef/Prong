// The program that draws does everything the console's graphics chip can. Phones pay for that at every pixel, even where a game
// uses little of it: the whole program takes up all registers of a Snapdragon's GPU. So smaller versions are compiled in the
// background, each for what some passes can need at all (USED_... in web_buffers.h). One that can do more than that draws the
// same picture, down to the bit, so any that fits is used until the right one is ready.
class Drawing {
  constructor(device, descriptor, full, exact) {
    this.device = device;
    this.descriptor = descriptor;
    this.exact = exact; // for tests: every pass waits for its own version
    this.full = { raster: ~0, blend: ~0, textures: ~0, target: ~0, size: Infinity, pipeline: full };
    this.known = new Map();
    this.ready = 0;
    this.turn = 0;
    this.last = null;
    this.compiling = 0;
    this.failed = 0;
  }
  // The version for just this. It may not be compiled yet.
  exactly(raster, blend, textures, target) {
    const key = `${raster} ${blend} ${textures} ${target}`;
    let v = this.known.get(key);
    if (!v) {
      const bits = n => {
        let count = 0;
        for (; n; n &= n - 1) count++;
        return count;
      };
      v = { key, raster, blend, textures, target, size: bits(raster) + bits(blend) + 2 * bits(textures), work: 0, used: 0, served: 0 };
      this.known.set(key, v);
    }
    return v;
  }
  // raster, blend and textures are sets of bits, target is the format of the picture. work: how many 8x8 blocks it is for.
  pick(raster, blend, textures, target, work) {
    if (raster == Drawing.Fill) blend = textures = 0; // it only fills areas
    this.turn++;
    let v = this.last;
    if (!v || v.raster != raster || v.blend != blend || v.textures != textures || v.target != target)
      this.last = v = this.exactly(raster, blend, textures, target);
    v.used = this.turn;
    v.work += work;
    v.served += work;
    if (v.pipeline) return v.pipeline;
    if (this.exact) return (v.pipeline = this.device.createComputePipeline(this.version(v)));
    if (v.seen != this.ready) {
      v.seen = this.ready;
      v.instead = this.full;
      for (const other of this.known.values()) if (other.pipeline && other.size < v.instead.size && this.fits(other, v)) v.instead = other;
    }
    if (!this.compiling && this.wants(v)) this.compile();
    v.instead.used = this.turn;
    return v.instead.pipeline;
  }
  fits(a, b) {
    return a.target == b.target && !(b.raster & ~a.raster) && !(b.blend & ~a.blend) && !(b.textures & ~a.textures);
  }
  // Another game begins. These are the versions it used in the sessions before, as uses() told then. They are compiled
  // before the game asks for them, a few at a time. The promise is kept when all are there.
  expect(list) {
    for (const v of this.known.values()) ((v.served = 0), (v.asked = false), delete v.age);
    for (const [raster, blend, textures, target, age] of list)
      Object.assign(this.exactly(raster, blend, textures, target), { asked: true, age });
    return Promise.all(Array.from({ length: Math.min(list.length, Drawing.Together) }, () => this.compile()));
  }
  // The versions that this game used, those that did the most first, and after them what it used not long ago.
  uses() {
    return [...this.known.values()]
      .filter(v => v.pipeline && (v.served || v.age < Drawing.Forget))
      .sort((a, b) => b.served - a.served || a.age - b.age)
      .slice(0, Drawing.Kept)
      .map(v => [v.raster, v.blend, v.textures, v.target, v.served ? 0 : v.age + 1]);
  }
  // Whether a version of its own is worth the work of compiling it: the more there are, the less so.
  wants(v) {
    if (v.pipeline || v.failed || v.coming) return false;
    return v.asked || (v.instead?.size > v.size + Drawing.Better && v.work > Drawing.Worth * (1 + this.ready / 4));
  }
  version(v) {
    const { label, layout, compute } = this.descriptor,
      constants = { 0: v.raster >>> 0, 1: v.blend >>> 0, 2: v.textures >>> 0, 3: v.target >>> 0 };
    return { label, layout, compute: { ...compute, constants } };
  }
  // One after the other: first what the game is known to need, then what would have served the most so far.
  async compile() {
    this.compiling++;
    try {
      for (;;) {
        let next = null,
          oldest = null,
          made = 0;
        for (const v of this.known.values()) {
          if (v.pipeline) {
            made++;
            if (!oldest || v.used < oldest.used) oldest = v;
          } else if (this.wants(v) && (!next || (!next.asked && (v.asked || v.work > next.work)))) next = v;
        }
        if (!next || (made >= Drawing.Most && this.turn - oldest.used < Drawing.Idle)) return;
        next.coming = true;
        try {
          next.pipeline = await this.device.createComputePipelineAsync(this.version(next));
          next.instead = null;
          if (made >= Drawing.Most) this.known.delete(oldest.key);
          this.ready++;
        } catch (error) {
          next.failed = true; // the whole program does its work
          if (++this.failed == 1) console.warn('a smaller drawing program', error);
        }
        next.coming = false;
      }
    } finally {
      this.compiling--;
    }
  }
  get made() {
    let n = 0;
    for (const v of this.known.values()) if (v.pipeline) n++;
    return n;
  }
  get expected() {
    let n = 0;
    for (const v of this.known.values()) if (v.pipeline && v.asked) n++;
    return n;
  }
}
Drawing.Fill = 1 << 12;
Drawing.Worth = 6000; // blocks: five times a whole picture
Drawing.Better = 4; // bits less than what else would do
Drawing.Most = 48;
Drawing.Idle = 20000; // passes without it, a few minutes, after which another may take its place
Drawing.Together = 3; // compiled at the same time when a game starts
Drawing.Kept = 24; // remembered for a game
Drawing.Forget = 4; // sessions without it

// WebGPU back end of the RDP. The core records passes (web/rdp/src/recorder.cpp) and this
// class turns them into compute dispatches. Buffers mirror the console's memories.
class N64GPU {
  static async create(gpu, shaders, options = {}) {
    if (!gpu) throw new Error('WebGPU is not available');
    const self = new N64GPU(gpu, shaders, options);
    await self.open();
    return self;
  }

  constructor(gpu, shaders, options) {
    this.gpu = gpu;
    this.shaders = shaders;
    this.options = options;
    this.lost = true;
    // Running totals. tiles: how many of 8x8 pixels were drawn. copies: bytes of memory that went to the GPU, in as many
    // uploads. filtered: pictures made for the screen from new contents. waits: how often the console stood still for the GPU.
    // again: fields run once more for want of JSPI.
    this.stats = {
      passes: 0,
      tiles: 0,
      submits: 0,
      sent: 0,
      uploads: 0,
      copies: 0,
      filtered: 0,
      readbacks: 0,
      early: 0,
      waits: 0,
      readbackMs: 0,
      again: 0,
    };
    this.frameInfo = { visible: false, field: 0, height: 240, serial: 0 };
    this.behind = 0; // fields the GPU still has to finish
    this.spent = { fields: 0, wait: 0, waits: 0 }; // ms by the name of the program, of the fields that were timed
    // The core calls these in the middle of a field, where an exception would leave it half way through. So without a
    // device they do nothing, and a browser that throws because it has just taken the device away counts as having said so.
    for (const name of ['upload', 'pass', 'scanout', 'submit', 'logPages', 'logTmem', 'writeTmem']) {
      const work = this[name];
      this[name] = (...a) => {
        if (this.lost) return;
        try {
          return work.apply(this, a);
        } catch (error) {
          console.error(name, error);
          this.lose(String(error?.message || error));
        }
      };
    }
  }

  // Asks for a device and puts everything on it. This is also the way back after a device was lost: all it held is gone.
  // A later call takes over from one that the browser never finishes.
  async open() {
    const turn = (this.turn = (this.turn || 0) + 1),
      t = performance.now(),
      current = () => {
        if (turn != this.turn) throw new Error('Too late');
      };
    const adapter = await this.gpu.requestAdapter({ powerPreference: 'high-performance' });
    current();
    if (!adapter) throw new Error('No WebGPU adapter');
    const requiredFeatures = ['timestamp-query'].filter(f => adapter.features?.has(f)),
      device = await adapter.requestDevice({ requiredFeatures }).catch(() => adapter.requestDevice()),
      old = this.device;
    let gone = null;
    current();
    this.adapter = adapter;
    this.device = device;
    this.queue = device.queue;
    this.encoder = this.compute = this.frame = this.frameView = this.presentGroup = this.undo = this.undoTmem = null;
    this.waiting = this.sealed = this.tables = false;
    this.timer = device.features?.has('timestamp-query') ? {} : null;
    this.behind = 0;
    for (const copy of this.copies || []) copy.here = true; // without data
    this.copies = [];
    this.early = [];
    try {
      old?.destroy();
    } catch {}
    device.lost.then(info => {
      gone = info;
      if (this.device == device) this.lose(info.message || info.reason);
    });
    device.addEventListener?.('uncapturederror', e => {
      console.error('WebGPU:', e.error.message);
      this.onerror?.(e.error.message);
    });
    await this.init(this.shaders, this.options, current);
    if (this.format) await this.initPresent(this.format, current);
    if (gone) throw new Error('The graphics device went away again. ' + gone.message);
    this.lost = false;
    this.frameInfo.visible = false;
    this.frameInfo.serial++;
    this.openMs = Math.max(this.openMs || 0, performance.now() - t);
  }

  lose(why) {
    if (this.lost) return;
    this.lost = true;
    this.onlost?.(why);
  }

  async init(shaders, { rdramBytes = 8 << 20, exact = false } = {}, current) {
    const d = this.device,
      U = GPUBufferUsage,
      C = GPUShaderStage.COMPUTE,
      F = GPUShaderStage.FRAGMENT;
    const buffer = (label, size, usage) => d.createBuffer({ label, size, usage });
    const S = U.STORAGE | U.COPY_DST | U.COPY_SRC;
    this.rdramBytes = rdramBytes;
    this.vram = buffer('rdram', rdramBytes, S);
    this.hidden = buffer('hidden', rdramBytes / 8, S);
    this.tmem = buffer('tmem', 4096, S);
    this.instances = buffer('tmem instances', 257 * 4096, S);
    this.state = buffer('state', 4 << 20, S);
    this.spans = buffer('spans', 32768 * 64 + 4096, S);
    this.bins = buffer('bins', 128 * 128 * 8 * 4, S);
    this.coarse = buffer('coarse bins', 128 * 128 * 4, S);
    this.fetched = buffer('vi fetch', 1024 * 1024 * 4, S);
    this.uniforms = buffer('uniforms', 65536, U.UNIFORM | U.COPY_DST);

    const ro = 'read-only-storage',
      rw = 'storage';
    const make = async (name, code, bindings) => {
      const layout = d.createBindGroupLayout({
        label: name,
        entries: bindings
          .map(([binding, b, type]) => ({ binding, visibility: C, buffer: { type } }))
          .concat({
            binding: 7,
            visibility: C,
            buffer: { type: 'uniform', hasDynamicOffset: true, minBindingSize: { vi_filter: 64, upload: 8 }[name] || 112 },
          }),
      });
      const module = d.createShaderModule({ label: name, code });
      const descriptor = {
        label: name,
        layout: d.createPipelineLayout({ bindGroupLayouts: [layout] }),
        compute: { module, entryPoint: 'main' },
      };
      const pipeline = await d.createComputePipelineAsync(descriptor);
      const group = d.createBindGroup({
        label: name,
        layout,
        entries: bindings
          .map(([binding, b]) => ({ binding, resource: { buffer: b } }))
          .concat({ binding: 7, resource: { buffer: this.uniforms, size: 256 } }),
      });
      return { pipeline, group, descriptor };
    };
    const t = this;
    const scale = async () => {
      const layout = d.createBindGroupLayout({
        label: 'vi_scale',
        entries: [
          { binding: 2, visibility: F, buffer: { type: ro } },
          { binding: 3, visibility: F, buffer: { type: ro } },
          { binding: 7, visibility: F, buffer: { type: 'uniform', hasDynamicOffset: true, minBindingSize: 64 } },
        ],
      });
      const module = d.createShaderModule({ label: 'vi_scale', code: shaders.vi_scale });
      const pipeline = await d.createRenderPipelineAsync({
        label: 'vi_scale',
        layout: d.createPipelineLayout({ bindGroupLayouts: [layout] }),
        vertex: { module, entryPoint: 'vertex' },
        fragment: { module, entryPoint: 'fragment', targets: [{ format: 'rgba8unorm' }] },
      });
      const group = d.createBindGroup({
        label: 'vi_scale',
        layout,
        entries: [
          { binding: 2, resource: { buffer: t.fetched } },
          { binding: 3, resource: { buffer: t.state } },
          { binding: 7, resource: { buffer: t.uniforms, size: 256 } },
        ],
      });
      return { pipeline, group };
    };
    const all = await Promise.all([
      make('upload', shaders.upload, [
        [0, t.vram, rw],
        [1, t.hidden, rw],
        [3, t.state, ro],
      ]),
      make('tmem_update', shaders.tmem_update, [
        [0, t.vram, ro],
        [1, t.tmem, rw],
        [2, t.instances, rw],
        [3, t.state, ro],
      ]),
      make('span_setup', shaders.span_setup, [
        [3, t.state, ro],
        [4, t.spans, rw],
      ]),
      make('tile_binning', shaders.tile_binning_combined, [
        [3, t.state, ro],
        [5, t.bins, rw],
        [6, t.coarse, rw],
      ]),
      make('ubershader', shaders.ubershader, [
        [0, t.vram, rw],
        [1, t.hidden, rw],
        [2, t.instances, ro],
        [3, t.state, ro],
        [4, t.spans, ro],
        [5, t.bins, ro],
        [6, t.coarse, ro],
      ]),
      make('vi_filter', shaders.vi_filter, [
        [0, t.vram, ro],
        [1, t.hidden, ro],
        [2, t.fetched, rw],
      ]),
      scale(),
    ]);
    current?.();
    [this.pUpload, this.pTmem, this.pSpan, this.pBin, this.pShade, this.pFilter, this.pScale] = all;
    const uses = this.drawing?.uses();
    this.drawing = new Drawing(d, this.pShade.descriptor, this.pShade.pipeline, exact);
    if (uses) this.drawing.expect(uses);
  }

  // Work is recorded into one encoder. What draws is waiting for its data until submit() hands that over; then it is sealed,
  // because the next data goes to the same place. It leaves with send(), at the latest when more is drawn: copies the console
  // wants back and the picture for the screen can still go along.
  begin() {
    if (this.sealed) this.send();
    this.waiting = true;
    return (this.encoder ??= this.device.createCommandEncoder());
  }
  // For what needs no data from the core. It may come before what is waiting, but never before what is sealed.
  along(record) {
    if (this.waiting) {
      const e = this.device.createCommandEncoder();
      record(e);
      this.queue.submit([e.finish()]);
      this.stats.submits++;
      this.mapCopies();
    } else record((this.encoder ??= this.device.createCommandEncoder()));
  }
  send() {
    if (this.waiting || !this.encoder) return;
    const e = this.encoder;
    this.encoder = null;
    this.sealed = false;
    try {
      this.queue.submit([e.finish()]);
      this.stats.submits++;
      this.mapCopies();
    } catch (error) {
      this.failed('submit', error);
    }
  }
  beginCompute() {
    return (this.compute ??= this.begin().beginComputePass());
  }
  // Copies within the GPU happen exactly between what is drawn before and after them, and need no data either.
  copier() {
    this.endCompute();
    return (this.encoder ??= this.device.createCommandEncoder());
  }
  endCompute() {
    if (this.compute) {
      this.compute.end();
      this.compute = null;
    }
  }

  dispatch(p, offset, x, y = 1, z = 1) {
    if (this.timer?.on) {
      this.endCompute();
      const timestampWrites = this.stamp(p.descriptor.label);
      this.compute = this.begin().beginComputePass(timestampWrites && { timestampWrites });
    }
    const c = this.beginCompute();
    c.setPipeline(p.pipeline);
    c.setBindGroup(0, p.group, [offset]);
    c.dispatchWorkgroups(x, y, z);
  }

  // How long the GPU takes for one field: every program in a pass of its own, with the time before and after it. Between
  // timeField() and fieldDone().
  timeField() {
    const t = this.timer,
      Most = 128,
      U = GPUBufferUsage;
    if (this.lost || !t || t.busy) return;
    if (!t.set) {
      t.set = this.device.createQuerySet({ type: 'timestamp', count: 2 * Most });
      t.resolved = this.device.createBuffer({ size: 16 * Most, usage: U.QUERY_RESOLVE | U.COPY_SRC });
      t.back = this.device.createBuffer({ size: 16 * Most, usage: U.COPY_DST | U.MAP_READ });
    }
    t.names = [];
    t.most = Most;
    t.on = true;
  }
  stamp(name) {
    const t = this.timer;
    if (!t?.on || t.names.length >= t.most) return undefined;
    const n = 2 * t.names.push(name) - 2;
    return { querySet: t.set, beginningOfPassWriteIndex: n, endOfPassWriteIndex: n + 1 };
  }
  // The core has recorded a field. Counts it until the GPU has finished it, and takes the times.
  fieldDone() {
    if (this.lost) return;
    const { device, spent } = this,
      t = this.timer?.on ? this.timer : null,
      began = performance.now(),
      over = () => {
        if (device != this.device) return;
        this.behind--;
        spent.wait += performance.now() - began;
        spent.waits++;
      };
    if (t?.names.length && !this.waiting) {
      const count = 2 * t.names.length;
      t.busy = true;
      this.along(e => {
        e.resolveQuerySet(t.set, 0, count, t.resolved, 0);
        e.copyBufferToBuffer(t.resolved, 0, t.back, 0, 8 * count);
      });
      this.send();
      t.back
        .mapAsync(GPUMapMode.READ, 0, 8 * count)
        .then(() => {
          const times = new BigUint64Array(t.back.getMappedRange(0, 8 * count));
          t.names.forEach((name, i) => {
            spent[name] = (spent[name] || 0) + Math.max(0, Number(times[2 * i + 1] - times[2 * i]) / 1e6);
          });
          spent.fields++;
          t.back.unmap();
          t.busy = false;
        })
        .catch(() => {}); // the device went away
    }
    if (t) t.on = false;
    this.behind++;
    device.queue.onSubmittedWorkDone().then(over, over);
  }

  // Pages of memory that are newer on the CPU, in order with the passes around them.
  upload(offset, pages) {
    this.stats.uploads++;
    this.stats.copies += pages * 64;
    this.dispatch(this.pUpload, offset, (pages + 3) >> 2);
  }

  pass(offset, updateTmem, jobs, binX, binY, binZ, shadeX, shadeY, raster, blend, textures, target) {
    this.stats.passes++;
    if (updateTmem) this.dispatch(this.pTmem, offset, 16);
    if (!jobs) return;
    this.stats.tiles += shadeX * shadeY;
    this.dispatch(this.pSpan, offset, jobs);
    this.dispatch(this.pBin, offset, binX, binY, binZ);
    this.pShade.pipeline = this.drawing.pick(raster, blend, textures, target, shadeX * shadeY);
    this.dispatch(this.pShade, offset, shadeX, shadeY);
  }

  scanout(offset, fetchWidth, fetchHeight, x, y, w, h, height, field) {
    if (!this.frame || this.frame.height != height) {
      this.send();
      this.frame?.destroy();
      this.frame = this.device.createTexture({
        label: 'frame',
        size: [640, height],
        format: 'rgba8unorm',
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_SRC,
      });
      this.frameView = this.frame.createView();
      this.presentGroup = null;
    }
    if (fetchWidth) {
      this.stats.filtered++;
      this.dispatch(this.pFilter, offset, (fetchWidth + 7) >> 3, (fetchHeight + 7) >> 3);
    }
    this.endCompute();
    const r = this.begin().beginRenderPass({
      colorAttachments: [{ view: this.frameView, loadOp: 'clear', storeOp: 'store', clearValue: [0, 0, 0, 1] }],
      timestampWrites: this.stamp('vi_scale'),
    });
    const x0 = Math.max(0, x),
      y0 = Math.max(0, y),
      x1 = Math.min(640, x + w),
      y1 = Math.min(height, y + h);
    if (x1 > x0 && y1 > y0) {
      r.setScissorRect(x0, y0, x1 - x0, y1 - y0);
      r.setPipeline(this.pScale.pipeline);
      r.setBindGroup(0, this.pScale.group, [offset]);
      r.draw(3);
    }
    r.end();
    const f = this.frameInfo;
    f.visible = true;
    f.field = field;
    f.height = height;
    f.serial++;
  }

  blank() {
    this.frameInfo.visible = false;
    this.frameInfo.serial++;
  }

  // The first 'fixed' bytes of the state are tables that never change: a device gets them once.
  submit(state, fixed, stateBytes, uniforms, uniformBytes) {
    if (this.sealed) this.send(); // it still needs what the buffers hold now
    const heap = this.heap(),
      from = this.tables ? fixed : 0;
    this.tables = true;
    this.stats.sent += stateBytes - from + uniformBytes;
    if (stateBytes > from) this.queue.writeBuffer(this.state, from, heap, state + from, stateBytes - from);
    if (uniformBytes) this.queue.writeBuffer(this.uniforms, 0, heap, uniforms, uniformBytes);
    this.endCompute();
    this.sealed ||= this.waiting;
    this.waiting = false;
  }

  // Copies RDRAM the GPU owns back into the core. The core waits (JSPI) or the caller does. When the device goes away
  // meanwhile, the copy arrives without data, and the core goes on with the older contents it has.
  startCopy(b, first, bytes) {
    const copy = { buffer: b, first, bytes, here: true, data: null, arrives: Promise.resolve() };
    if (this.lost) return copy;
    try {
      b = copy.buffer ??= this.device.createBuffer({
        label: 'copy',
        size: bytes + bytes / 8,
        usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST,
      });
      copy.here = false;
      this.copies.push(copy);
      this.along(e => {
        e.copyBufferToBuffer(this.vram, first, b, 0, bytes);
        e.copyBufferToBuffer(this.hidden, first / 8, b, bytes, bytes / 8);
      });
    } catch (error) {
      this.failed('copy', error);
    }
    return copy;
  }

  // The copies that were just sent.
  mapCopies() {
    const copies = this.copies;
    this.copies = [];
    for (const copy of copies) {
      const size = copy.bytes + copy.bytes / 8;
      copy.arrives = copy.buffer
        .mapAsync(GPUMapMode.READ, 0, size)
        .then(() => {
          copy.data = new Uint8Array(copy.buffer.getMappedRange(0, size));
        })
        .catch(() => {})
        .then(() => {
          copy.here = true;
        });
    }
  }

  failed(what, error) {
    console.error(what, error);
    for (const copy of this.copies) copy.here = true;
    this.copies = [];
    this.lose(String(error?.message || error));
  }

  // A copy started before anybody asks for it. By the time the console's CPU looks, it is usually here.
  prefetch(slot, first, bytes) {
    const old = (this.early ??= [])[slot];
    let b = old?.kept ? null : old?.buffer;
    if (b && old.data && b.size >= bytes + bytes / 8) b.unmap();
    else {
      b?.destroy();
      b = null;
    }
    this.early[slot] = this.startCopy(b, first, bytes); // the core sends all of them together
    this.noteVersions?.(this.early[slot]);
  }

  place(copy, first, bytes, rdram, hidden) {
    if (!copy.data?.length) return false;
    const at = first - copy.first,
      heap = this.heap();
    heap.set(copy.data.subarray(at, at + bytes), rdram);
    this.spreadHidden(heap, hidden, copy.data.subarray(copy.bytes + at / 8, copy.bytes + (at + bytes) / 8));
    return true;
  }

  take(copy, first, bytes, rdram, hidden) {
    if (this.place(copy, first, bytes, rdram, hidden)) this.stats.early++;
  }

  async waitEarly(slot, first, bytes, rdram, hidden) {
    const t = performance.now(),
      copy = this.early[slot];
    this.stats.waits++;
    if (!copy.here) await copy.arrives;
    this.take(copy, first, bytes, rdram, hidden);
    this.stats.readbackMs += performance.now() - t;
  }

  spreadHidden(heap, hidden, packed) {
    const words = new Uint32Array(heap.buffer, hidden, packed.length),
      spread = N64GPU.spread;
    for (let i = 0; i < packed.length; i++) words[i] = spread[packed[i]];
  }

  async readback(first, bytes, rdram, hidden) {
    const t = performance.now(),
      copy = this.startCopy(null, first, bytes);
    this.send();
    await copy.arrives;
    this.place(copy, first, bytes, rdram, hidden);
    copy.buffer?.destroy();
    this.stats.readbacks++;
    this.stats.waits++;
    this.stats.readbackMs += performance.now() - t;
  }

  async initPresent(format, current) {
    this.format = format;
    const d = this.device,
      module = d.createShaderModule({ label: 'present', code: this.shaders.present });
    const pipeline = await d.createRenderPipelineAsync({
      label: 'present',
      layout: 'auto',
      vertex: { module, entryPoint: 'vertex' },
      fragment: { module, entryPoint: 'fragment', targets: [{ format }] },
    });
    current?.();
    this.pPresent = pipeline;
    this.presentUniforms = d.createBuffer({ size: 48, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    this.sampler = d.createSampler({ magFilter: 'linear', minFilter: 'linear' });
  }

  present(context, video) {
    if (!this.lost)
      try {
        this.show(context, video);
      } catch (error) {
        this.failed('present', error);
      }
  }

  show(context, { filter = 'sharp', trim = true }) {
    const target = context.getCurrentTexture(),
      f = this.frameInfo,
      show = this.frame && f.visible,
      h = this.frame?.height || 240;
    if (show) {
      const crop = trim ? [8, (3 * h) / 240, 624, (234 * h) / 240] : [0, 0, 640, h],
        u = new ArrayBuffer(48);
      new Float32Array(u).set([...crop, 640, h, 2, 0]);
      new Uint32Array(u)[8] = { smooth: 0, sharp: 1, scanlines: 2 }[filter] ?? 1;
      new Float32Array(u).set([f.field ? (f.field == 2 ? -0.25 : 0.25) : 0, target.width / crop[2], target.height / crop[3]], 9);
      this.queue.writeBuffer(this.presentUniforms, 0, u);
      this.presentGroup ??= this.device.createBindGroup({
        layout: this.pPresent.getBindGroupLayout(0),
        entries: [
          { binding: 0, resource: { buffer: this.presentUniforms } },
          { binding: 1, resource: this.frameView },
          { binding: 2, resource: this.sampler },
        ],
      });
    }
    this.along(e => {
      const r = e.beginRenderPass({
        colorAttachments: [{ view: target.createView(), loadOp: 'clear', storeOp: 'store', clearValue: [0, 0, 0, 1] }],
      });
      if (show) {
        r.setPipeline(this.pPresent);
        r.setBindGroup(0, this.presentGroup);
        r.draw(3);
      }
      r.end();
    });
    this.send();
  }

  // Undo log for rollback: old contents of pages about to change, and texture memory per frame.
  logPages(byte, log, bytes, restore) {
    if (!this.undo) {
      const usage = GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST;
      this.undo = this.device.createBuffer({ label: 'undo', size: 18 << 20, usage });
      this.undoTmem = this.device.createBuffer({ label: 'undo tmem', size: 65536, usage });
    }
    const e = this.copier(),
      hiddenBase = 16 << 20;
    if (restore) {
      e.copyBufferToBuffer(this.undo, log, this.vram, byte, bytes);
      e.copyBufferToBuffer(this.undo, hiddenBase + log / 8, this.hidden, byte / 8, bytes / 8);
    } else {
      e.copyBufferToBuffer(this.vram, byte, this.undo, log, bytes);
      e.copyBufferToBuffer(this.hidden, byte / 8, this.undo, hiddenBase + log / 8, bytes / 8);
    }
  }

  logTmem(slot, restore) {
    if (!this.undo) this.logPages(0, 0, 1024, 0);
    const e = this.copier();
    if (restore) e.copyBufferToBuffer(this.undoTmem, slot * 4096, this.tmem, 0, 4096);
    else e.copyBufferToBuffer(this.tmem, 0, this.undoTmem, slot * 4096, 4096);
  }

  writeTmem(data) {
    this.send();
    this.queue.writeBuffer(this.tmem, 0, this.heap(), data, 4096);
  }

  async fetchTmem() {
    return (await this.texels().catch(() => null)) || new Uint8Array(4096);
  } // empty when there is nobody to ask

  async texels() {
    if (this.lost) return null;
    const b = this.device.createBuffer({ size: 4096, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });
    this.endCompute();
    this.waiting = false;
    this.along(e => e.copyBufferToBuffer(this.tmem, 0, b, 0, 4096));
    this.send();
    await b.mapAsync(GPUMapMode.READ);
    const data = new Uint8Array(b.getMappedRange()).slice();
    b.destroy();
    return data;
  }

  async readTmem(data) {
    this.heap().set(await this.fetchTmem(), data);
  }

  // RGBA of the last picture, for tests and screenshots.
  async capture() {
    if (this.lost || !this.frame) return null;
    const h = this.frame.height,
      d = this.device;
    const b = d.createBuffer({ size: 2560 * h, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });
    this.along(e => e.copyTextureToBuffer({ texture: this.frame }, { buffer: b, bytesPerRow: 2560 }, [640, h]));
    this.send();
    await b.mapAsync(GPUMapMode.READ);
    const data = new Uint8Array(b.getMappedRange()).slice();
    b.destroy();
    return { width: 640, height: h, data };
  }
}
N64GPU.spread = Uint32Array.from(
  { length: 256 },
  (_, v) => (v & 3) | (((v >> 2) & 3) << 8) | (((v >> 4) & 3) << 16) | (((v >> 6) & 3) << 24)
);

// Whether translated functions may lead straight to each other, from one module into the next, with the core waiting for the
// GPU behind such a jump. Safari's engine loses its way there (https://bugs.webkit.org/show_bug.cgi?id=329633), which ends
// the game. So the smallest code of that kind is tried first: a() calls b() of a second copy, which jumps to c() of a third,
// which waits.
async function jumpsWork(jspi) {
  const section = (id, ...bytes) => [id, bytes.length, ...bytes];
  const [functions, type, result] = [3, 0, 0x7f];
  const name = letter => [1, letter.charCodeAt(0)];
  const body = (...code) => [code.length + 2, 0, ...code, 0x0b];
  const code = new Uint8Array([
    ...[0, 0x61, 0x73, 0x6d, 1, 0, 0, 0],
    ...section(1, 1, 0x60, 0, 1, result),
    ...section(2, 2, ...name('e'), ...name('w'), 0, type, ...name('e'), ...name('t'), 1, 0x70, 0, 2), // wait, table
    ...section(3, functions, type, type, type),
    ...section(7, functions, ...name('a'), 0, 1, ...name('b'), 0, 2, ...name('c'), 0, 3),
    ...section(10, functions, ...body(0x41, 0, 0x11, type, 0), ...body(0x41, 1, 0x13, type, 0), ...body(0x10, 0)),
  ]);
  try {
    const t = new WebAssembly.Table({ element: 'anyfunc', initial: 2 });
    const w = jspi ? new WebAssembly.Suspending(async () => 7) : () => 7;
    const copies = await Promise.all([0, 1, 2].map(() => WebAssembly.instantiate(code, { e: { w, t } })));
    const [first, second, third] = copies.map(c => c.instance.exports);
    t.set(0, second.b);
    t.set(1, third.c);
    return (await (jspi ? WebAssembly.promising(first.a) : first.a)()) === 7;
  } catch {
    return false;
  }
}

// Starts the core with a renderer attached. Returns the module with web_run()/web_sync() that may be awaited.
async function startCore(factory, options, gpu) {
  const jspi = typeof WebAssembly.Suspending == 'function' && typeof WebAssembly.promising == 'function' && !options.noJSPI;
  const wasm = options.wasmModule ?? (await WebAssembly.compile(options.wasmBinary));
  let memory;
  const calls = {};
  const core = await factory({
    ...options,
    wasmBinary: undefined,
    gpu,
    instantiateWasm(imports, done) {
      if (jspi && gpu)
        for (const ns of Object.values(imports))
          if ('gpu_readback' in ns) {
            ns.gpu_readback = new WebAssembly.Suspending((first, bytes, rdram, hidden) =>
              gpu.readback(first >>> 0, bytes >>> 0, rdram >>> 0, hidden >>> 0)
            );
            ns.gpu_early = new WebAssembly.Suspending((slot, first, bytes, rdram, hidden) =>
              gpu.early[slot].here
                ? gpu.take(gpu.early[slot], first >>> 0, bytes, rdram >>> 0, hidden >>> 0)
                : gpu.waitEarly(slot, first >>> 0, bytes, rdram >>> 0, hidden >>> 0)
            );
            ns.gpu_tmem = new WebAssembly.Suspending((data, write) => (write ? gpu.writeTmem(data >>> 0) : gpu.readTmem(data >>> 0)));
          }
      WebAssembly.instantiate(wasm, imports).then(instance => {
        // Whatever may have to wait for the GPU returns a promise where the browser has JSPI.
        const x = instance.exports;
        memory = x.memory;
        for (const name of ['run', 'sync', 'snapshot', 'restore', 'state_save', 'state_load'])
          calls[name] = jspi && gpu ? WebAssembly.promising(x['web_' + name]) : x['web_' + name];
        if (!jspi && gpu) {
          // No way to wait inside a field, so a field that would have to is run again once the data is here.
          const heap = () => new Uint8Array(x.memory.buffer),
            log = [],
            areas = [];
          let missed = null,
            shared = false,
            ready = false,
            frame = 0,
            versions = 0;
          const versionOf = (first, bytes) => new Uint32Array(x.memory.buffer, versions + (first >> 6) * 4, bytes >> 6),
            keep = copy => {
              copy.kept = true;
              log.push(copy);
              return copy;
            };
          const holds = (c, first, bytes, now) => {
            if (first < c.first || first + bytes > c.first + c.bytes) return false;
            const at = (first - c.first) >> 6;
            for (let i = 0; i < now.length; i++) if (c.versions[at + i] != now[i]) return false;
            return true;
          };
          gpu.noteVersions = copy => {
            if (versions) copy.versions = versionOf(copy.first, copy.bytes).slice();
          };
          gpu.ask = (first, bytes, rdram, hidden, early) => {
            x.web_asked(first >> 6, bytes >> 6);
            if (missed) return;
            const now = versionOf(first, bytes),
              known = log.find(c => holds(c, first, bytes, now)) || (early?.here && keep(early));
            if (known) return gpu.take(known, first, bytes, rdram, hidden);
            if (early) {
              missed = keep(early);
              return;
            }
            // games ask for scattered bits of the same picture, so take all of it at once
            let a = areas.find(a => first < a.to + 4096 && first + bytes > a.from - 4096);
            if (a) {
              a.from = Math.min(a.from, first);
              a.to = Math.max(a.to, first + bytes);
            } else {
              a = { from: first, to: first + bytes };
              areas.push(a);
              if (areas.length > 16) areas.shift();
            }
            missed = keep(gpu.startCopy(null, a.from, a.to - a.from));
            gpu.send();
            gpu.noteVersions(missed);
          };
          const attempt = () => {
            missed = null;
            versions = x.web_versions() >>> 0;
            x.web_block_trace?.(0);
            x.web_run();
          };
          const again = async mark => {
              for (let tries = 0; missed && tries < 24; tries++) {
                const t = performance.now();
                await missed.arrives;
                gpu.stats.waits++;
                gpu.stats.again++;
                gpu.stats.readbackMs += performance.now() - t;
                if (!x.web_restore(frame)) break;
                x.web_audio_rewind(mark);
                attempt();
              }
              missed = null;
              done();
            },
            done = () => {
              for (const c of log) {
                c.kept = false;
                if (!gpu.early?.includes(c)) c.buffer?.destroy();
              }
              log.length = 0;
            };
          calls.run = () => {
            if (!shared) {
              if (!ready) {
                x.web_rollback(1);
                ready = true;
                frame = 0;
              }
              x.web_snapshot(++frame);
            }
            for (const c of gpu.early || []) c?.versions?.fill(0);
            const mark = x.web_audio_mark();
            attempt();
            if (missed) return again(mark);
            if (log.length) done();
          };
          calls.snapshot = f => {
            frame = f;
            return x.web_snapshot(f);
          };
          calls.restore = f => {
            frame = f;
            return x.web_restore(f);
          };
          calls._web_gpu_lost = () => {
            ready = false;
            x.web_gpu_lost();
          };
          calls._web_rollback = on => {
            shared = !!on;
            ready = false;
            x.web_rollback(on);
          };
          calls._web_power = () => {
            ready = false;
            if (!shared) x.web_rollback(0);
            x.web_power();
          };
          const settle = async () => {
            x.web_flush();
            const owner = x.web_page_owner() >>> 0,
              rdram = x.web_rdram() >>> 0,
              hidden = x.web_hidden() >>> 0,
              mine = page => heap()[owner + page] == 2;
            for (let page = 0; page < 131072; page++) {
              if (!mine(page)) continue;
              let end = page + 1;
              while (end < 131072 && mine(end)) end++;
              await gpu.readback(page << 6, (end - page) << 6, rdram + (page << 6), hidden + (page << 5));
              heap().fill(0, owner + page, owner + end);
              page = end;
            }
          };
          calls.sync = settle;
          calls.state_save = async () => {
            await settle();
            gpu.keptTmem = await gpu.fetchTmem();
            return x.web_state_save();
          };
          calls.state_load = async () => {
            await settle();
            if (!shared) x.web_rollback(0);
            ready = false;
            return x.web_state_load();
          };
        }
        if (x.web_block_trace) calls.web_block_trace = x.web_block_trace;
        if (x.web_replay) calls.replay = jspi ? WebAssembly.promising(x.web_replay) : x.web_replay; // test builds only
        done(instance, wasm);
      });
      return {};
    },
  });
  if (gpu) gpu.heap = () => core.HEAPU8;
  core.memory = memory;
  core.jspi = jspi && !!gpu;
  core.direct = await jumpsWork(core.jspi);
  core._web_direct(core.direct ? 1 : 0);
  Object.assign(core, calls);
  // Translated code from one session to the next. What one build of the core made fits no other.
  core.keepCode = (limit = 8 << 20) => {
    const n = core._web_code_save(limit),
      p = core._web_code_data(0) >>> 0,
      bytes = core.HEAPU8.slice(p, p + n);
    core._web_code_free();
    return bytes;
  };
  // Has kept code compiled in the background and puts it in place. Returns how many functions there were.
  core.useCode = async (bytes, lock = work => work()) => {
    const module = await lock(() => {
      core.HEAPU8.set(bytes, core._web_code_data(bytes.length) >>> 0);
      const n = core._web_code_load(),
        p = core._web_code_data(0) >>> 0;
      return n ? core.HEAPU8.slice(p, p + n) : null;
    });
    if (!module) return 0;
    const own = { m: core.memory, t: core.wasmTable };
    for (let i = 0, f; (f = core._web_code_helper(i)); i++) own[i] = core.wasmTable.get(f);
    const made = await WebAssembly.instantiate(module, { e: own }).catch(error => console.warn('kept code', error));
    return lock(() => {
      const count = made ? core._web_code_count() : 0;
      for (let i = 0; i < count; i++) {
        const slot = core.wasmTable.grow(1);
        core.wasmTable.set(slot, made.instance.exports[i]);
        core._web_code_ready(i, slot);
      }
      core._web_code_done();
      return count;
    });
  };
  return core;
}
if (typeof module != 'undefined') module.exports = { N64GPU, startCore, jumpsWork };
