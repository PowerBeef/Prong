// The graphics for tests that run in Node: the package "webgpu", which is Chrome's own code for it, without the browser.
// It has a mistake that browsers don't have. When Node clears away a buffer that is still on its way to the CPU, the answer goes
// to memory that is somebody else's by then, and Node crashes. The same goes for the promise of a buffer that was destroyed
// before its answer came. GitHub's Mac did both in Snapper64, where its slow graphics card makes a buffer late often enough.
// So buffers and promises stay here for some time after they were asked for.
const { create, globals } = require('webgpu');

Object.assign(globalThis, globals);
const kept = [];
const Long = 20000; // milliseconds
const { mapAsync } = GPUBuffer.prototype;
GPUBuffer.prototype.mapAsync = function (...a) {
  const now = Date.now();
  const promise = mapAsync.apply(this, a);
  kept.push([now, this, promise]);
  while (kept.length > 64 && now - kept[0][0] > Long) kept.shift();
  return promise;
};
module.exports = create([]);
