// Runs the quick tests, one after the other: node test/run.cjs [name ...]
const { spawnSync } = require('child_process'), path = require('path');
const all = [['plan', 'layout on 73 screens'], ['touch', 'every control by touch'], ['sheets', 'menus, save states, controllers'], ['noblob', 'a device that can\'t read temporary files'], ['leave', 'leaving a game keeps the moment'], ['sound', 'sound without gaps', 'worklet', '9000'], ['sound', 'sound without a worklet', 'refused', '9000'], ['life', 'online: late join, desync, leaving, invites'], ['relay', 'online: packets passed on by the host']];
// what a test has to have printed, beyond ending well
const want = { plan: /^0 with remarks/m, sheets: /state restores true/, leave: /Continue/, sound: /"gaps":0/ }; let bad = 0;
for (const [name, what, ...args] of all) { if (process.argv.length > 2 && !process.argv.includes(name)) continue; const t = Date.now(), r = spawnSync('node', [path.join(__dirname, name + '.cjs'), ...args], { encoding: 'utf8', timeout: 300000 }), text = r.stdout + r.stderr, good = r.status === 0 && !/^FAIL|PAGEERROR/m.test(text) && (!want[name] || want[name].test(text)); if (!good) bad++; console.log(good ? 'ok  ' : 'FAIL', what, ((Date.now() - t) / 1000).toFixed(0) + ' s'); if (!good) console.log(text.split('\n').filter(l => !/ warning /.test(l)).slice(-12).join('\n')); }
process.exit(bad ? 1 : 0);
