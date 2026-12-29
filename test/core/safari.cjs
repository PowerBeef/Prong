// The core in Safari's engine, JavaScriptCore, as Bun has it. This version of Bun has the fault that made games stop on
// iPhones in Prong 1.4.0: a wait for the GPU behind a jump from one module into another ends the program. Prong tries for it at
// the start and does without such jumps.
// 1. Prong notices the fault here, and that it isn't there in Chrome's engine.
// 2. The one-minute check, with waits for the GPU.
// 3. Interpreted and translated code do the same.
const { spawnSync } = require('child_process');
const path = require('path');

const Bun = 'bun@1.4.3';
if (!process.versions.bun) {
  const run = (...args) => {
    const r = spawnSync('npx', ['--yes', Bun, ...args], { encoding: 'utf8', timeout: 600000 });
    console.log((r.stdout + r.stderr).trim());
    return r.status == 0;
  };
  const tests = [[__filename], [path.join(__dirname, 'check.cjs')], [path.join(__dirname, 'translate.cjs'), '3000', '1', '3000']];
  const good = tests.map(t => run(...t));
  const here = require('../../core/gpu.js').jumpsWork(typeof WebAssembly.Suspending == 'function');
  here.then(works => {
    console.log(works ? 'ok  ' : 'FAIL', "direct jumps work in Chrome's engine");
    process.exit(works && good.every(Boolean) ? 0 : 1);
  });
} else {
  (async () => {
    const { jumpsWork } = require('../../core/gpu.js');
    const [waiting, plain] = [await jumpsWork(true), await jumpsWork(false)];
    console.log(!waiting ? 'ok  ' : 'FAIL', "the fault of this version of Safari's engine is noticed");
    console.log(plain ? 'ok  ' : 'FAIL', 'without waiting there is none');
    process.exit(!waiting && plain ? 0 : 1);
  })();
}
