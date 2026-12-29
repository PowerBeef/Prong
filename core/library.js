addToLibrary({
  $gpuHost: {},
  gpu_copy__deps: ['$gpuHost'],
  gpu_copy: (word, byte, bytes, hidden) => Module.gpu?.copy(word >>> 0, byte >>> 0, bytes >>> 0, hidden >>> 0),
  gpu_pass: (u, tmem, jobs, bx, by, bz, sx, sy, ...used) =>
    Module.gpu?.pass(u, tmem, jobs, bx, by, bz, sx, sy, ...used),
  gpu_scanout: (u, fw, fh, x, y, w, h, height, field) => Module.gpu?.scanout(u, fw, fh, x, y, w, h, height, field),
  gpu_blank: () => Module.gpu?.blank(),
  gpu_submit: (state, fixed, stateBytes, uniforms, uniformBytes) => Module.gpu?.submit(state >>> 0, fixed, stateBytes, uniforms >>> 0, uniformBytes),
  gpu_send: () => Module.gpu?.send(),
  gpu_log_pages: (byte, log, bytes, restore) => Module.gpu?.logPages(byte >>> 0, log >>> 0, bytes >>> 0, restore),
  gpu_log_tmem: (slot, restore) => Module.gpu?.logTmem(slot, restore),
  gpu_tmem: (data, write) => { if (write) Module.gpu?.writeTmem(data >>> 0); else if (Module.gpu?.keptTmem) Module.gpu.heap().set(Module.gpu.keptTmem, data >>> 0); },
  gpu_prefetch: (slot, first, bytes) => Module.gpu?.prefetch(slot, first >>> 0, bytes),
  gpu_early: (slot, first, bytes, rdram, hidden) => { const g = Module.gpu; g?.ask(first >>> 0, bytes, rdram >>> 0, hidden >>> 0, g.early[slot]); },
  // Replaced at instantiation with a suspending version where the browser has JSPI.
  gpu_readback: (first, bytes, rdram, hidden) => { Module.gpu?.ask(first >>> 0, bytes, rdram >>> 0, hidden >>> 0); },
});
