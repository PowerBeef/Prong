// Runs the tests, one after the other.
// node test/run.cjs               all of them but the last two
// node test/run.cjs core          those without a browser; "page" for those with one
// node test/run.cjs suites        test programs that others wrote
// node test/run.cjs phone         the work on an Android phone. Needs Linux, see phone/setup.sh
// node test/run.cjs desktop       what draws, and the page in Chrome and Edge, and Safari on a Mac. Needs those installed
// node test/run.cjs plan touch    only these
const { spawnSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const demo = path.join(__dirname, '../demo/bumper.z64');
// name, what it is about, what it has to have printed beyond ending well, arguments
const core = [
  ['lint', 'names and line lengths', /no remarks/],
  ['packed', 'the page belongs to its sources'],
  ['pace', 'how many fields at each refresh'],
  ['core/check', 'the one-minute check, and the work a field takes', /6 of 6/],
  ['core/translate', 'interpreted and translated code do the same', /Both ways are the same/],
  ['core/safari', "the core in Safari's engine", /6 of 6[^]*Both ways are the same/],
  ['core/picture', 'pictures for the screen, and drawing programs from before'],
  ['core/state', 'kept moments continue exactly', /fresh differ after -1 used and fresh after -1/, demo],
  ['core/rollback', 'going back and running again', /0 refused, 0 mismatches, end identical/, demo],
  ['core/ports', 'controllers coming and going', /identical to the saver/, demo],
  ['core/lost', 'the graphics device taken away', /Consoles stay equal/, demo],
  ['core/lost', 'the same without JSPI', /Consoles stay equal/, demo, 'nojspi'],
  ['core/programs', '170 processor programs'],
];
const page = [
  ['plan', 'layout on 73 screens', /^0 with remarks/m],
  ['touch', 'every control by touch'],
  ['keys', 'a computer: keys, full screen, N64-style controllers'],
  ['wide', 'a computer: every window, the bar, the arrow keys, a controller'],
  ['sheets', 'menus, save states, controllers', /state restores true/],
  ['noblob', "a device that can't read temporary files"],
  ['leave', 'leaving a game keeps the moment', /Continue/],
  ['code', 'translated code kept for the next session'],
  ['sound', 'sound without gaps', /"gaps":0/, 'worklet', '9000'],
  ['sound', 'sound without a worklet', /"gaps":0/, 'refused', '9000'],
  ['builds', 'names of builds, the report and the check'],
  ['life', 'online: late join, desync, leaving, invites'],
  ['relay', 'online: packets passed on by the host'],
  ['lag', 'online: a bad connection'],
  ['failures', 'broken graphics, engines, moments and storage'],
  ['site', 'as a website: offline copy and updates'],
  ['app', 'as an installed app: its window, files, links, and from the disk'],
];

const suites = [['core/suites', 'nemu64-test, Snapper64 and others', /pass/]];
const desktop = [
  ['core/check', 'the one-minute check, and what the screen shows', /the screen the same at 6 of 6/],
  ['core/picture', 'pictures for the screen, and drawing programs from before'],
  ['core/lost', 'the graphics device taken away', /Consoles stay equal/, demo],
  ['core/suites', 'Snapper64: 6632 drawings', /pass/, 'snapper'],
  ['desktop', 'the page in the browsers of this computer'],
  ['app', 'as an installed app: its window, files, links, and from the disk'],
];
const phone = [['phone', 'what a picture costs an Android phone', /^ok/m]];

const wanted = process.argv.slice(2);
const tests = [...core.map(t => ['core', ...t]), ...page.map(t => ['page', ...t]), ...suites.map(t => ['core', ...t]), ...phone.map(t => ['phone', ...t]), ...desktop.map(t => ['desktop', ...t])].filter(([group, name]) =>
  group == 'phone' || group == 'desktop'
    ? wanted.includes(group)
    : !wanted.length || (wanted.includes(group) && name != 'core/suites') || wanted.includes(name) || wanted.includes(name.replace('core/', ''))
);
if (!tests.length) {
  console.log('No such test. There are:', [...new Set([...core, ...page, ...suites, ...phone, ['desktop']].map(t => t[0]))].join(' '));
  process.exit(1);
}
const jspi = spawnSync(process.execPath, ['--experimental-wasm-jspi', '-e', 'process.exit(WebAssembly.Suspending ? 0 : 1)']).status === 0;
const table = ['| | Test | Seconds |', '|---|---|---|'];
let bad = 0;
for (const [group, name, what, want, ...args] of tests) {
  const start = Date.now();
  const flags = name.startsWith('core/') && jspi ? ['--experimental-wasm-jspi'] : [];
  const once = () => spawnSync(process.execPath, [...flags, path.join(__dirname, name + '.cjs'), ...args], { encoding: 'utf8', timeout: name == 'desktop' ? 2700000 : 900000 });
  let run = once();
  // On GitHub's Mac, Node itself has crashed twice in the first seconds of Snapper64, and never when it was repeated. What a
  // test finds wrong never ends this way. The Mac's own report of the crash is kept with the run, see tests.yml.
  if (/^SIG(SEGV|BUS)$/.test(run.signal)) {
    console.log(`     ${what}: Node crashed with ${run.signal}. Once more`);
    if (process.env.GITHUB_ACTIONS) console.log(`::warning title=${name}::Node crashed with ${run.signal}, and the test was repeated`);
    run = once();
  }
  const text = run.stdout + run.stderr + (run.status === 0 ? '' : `\nended with ${run.status ?? run.signal}`);
  const good = run.status === 0 && !/^FAIL|PAGEERROR/m.test(text) && (!want || want.test(text));
  const seconds = ((Date.now() - start) / 1000).toFixed(0);
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, seconds + ' s');
  if (!good && process.env.GITHUB_ACTIONS) console.log(`::error title=${name}::${what}: ${(text.match(/^(FAIL|PAGEERROR).*/m) || [''])[0].slice(0, 300)}`);
  if (!good) console.log(text.split('\n').filter(l => !/ warning |^Warning/.test(l)).slice(-40).join('\n'));
  else if (name == 'core/check') console.log(text.split('\n').filter(l => /per field|takes|drawn by/.test(l)).join('\n'));
  else if (group == 'desktop' && /^(desktop|app)$/.test(name)) console.log(text);
  else if (name == 'core/suites') console.log(text.split('\n').filter(l => /pass|left out|better/.test(l)).join('\n'));
  else if (name == 'phone') console.log(text.split('\n').filter(l => /per field|meant to be/.test(l)).join('\n'));
  table.push(`| ${good ? '✅' : '❌'} | ${what} | ${seconds} |`);
}
if (process.env.GITHUB_STEP_SUMMARY) fs.appendFileSync(process.env.GITHUB_STEP_SUMMARY, table.join('\n') + '\n\n');
process.exit(bad ? 1 : 0);
