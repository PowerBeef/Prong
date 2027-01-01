// Scratch: Edge as a person has it, without a test protocol. Prong's public page beside Microsoft's own demo of file handlers.
const fs = require('fs'), path = require('path'), os = require('os'), { spawn, execFileSync } = require('child_process');
const src = fs.readFileSync(path.join(__dirname, 'app.cjs'), 'utf8');
const L = require('./lib.cjs');
const hand = src.slice(src.indexOf('// ---- a hand on Windows ----'), src.indexOf('async function test(name)'));
const { picture, press, programsFor, doubleClick, powershell } = new Function('require', 'L', 'path', 'process', 'Buffer', "const { execFile, execFileSync, spawn } = require('child_process');" + hand + ';return { picture, press, programsFor, doubleClick, powershell };')(require, L, path, process, Buffer);
const wait = ms => new Promise(done => setTimeout(done, ms));
const reg = (...a) => { try { return execFileSync('reg', a, { encoding: 'utf8' }); } catch (e) { return 'reg: ' + e.message.slice(0, 200); } };
(async () => {
  const key = 'HKLM\\SOFTWARE\\Policies\\Microsoft\\Edge';
  reg('add', key, '/v', 'HideFirstRunExperience', '/t', 'REG_DWORD', '/d', '1', '/f');
  const apps = ['https://powerbeef.github.io/Prong/', 'https://microsoftedge.github.io/Demos/pwa-file-handlers/'].map(url => ({ url, default_launch_container: 'window', create_desktop_shortcut: false }));
  reg('add', key, '/v', 'WebAppInstallForceList', '/t', 'REG_SZ', '/d', JSON.stringify(apps), '/f');
  const edge = [process.env['ProgramFiles(x86)'], process.env.ProgramFiles].map(p => path.join(p || '', 'Microsoft/Edge/Application/msedge.exe')).find(fs.existsSync);
  spawn(edge, ['about:blank'], { stdio: 'ignore', detached: true }).unref();
  const user = p => (reg('query', `HKCU\\Software\\Classes\\${p}\\Application`, '/v', 'AppUserModelID').match(/REG_SZ\s+(.+)/) || [])[1]?.trim() || '';
  const find = (ending, who) => programsFor(ending).map(p => ({ ...p, user: user(p.program) })).find(p => p.user.startsWith(who));
  let z64, txt;
  for (let i = 0; i < 60 && !(z64 && txt); i++) { await wait(2000); z64 = find('.z64', 'powerbeef'); txt = find('.txt', 'microsoftedge'); }
  console.log('Prong', JSON.stringify(z64), '\nDemo', JSON.stringify(txt), '\nall', JSON.stringify(programsFor('.z64')), JSON.stringify(programsFor('.txt')));
  await picture('try-0');
  const docs = path.join(os.homedir(), 'Documents'); fs.mkdirSync(docs, { recursive: true });
  const rom = fs.readFileSync(path.join(__dirname, '../demo/bumper.z64')); rom[0x20] = 81;
  const a = path.join(docs, 'Quilt.z64'), b = path.join(docs, 'hello.txt'); fs.writeFileSync(a, rom); fs.writeFileSync(b, 'These words are in hello.txt');
  let n = 0;
  for (const round of [1, 2]) for (const [file, p] of [[b, txt], [a, z64]]) {
    if (!p) { console.log('nothing for', file); continue; }
    console.log(round, path.basename(file), 'Windows:', (await doubleClick(file, p.program)) || 'fine'); await wait(9000); await picture(`try-${++n}-first`);
    console.log('   ', await press('^(Open|Allow)$', 8)); await wait(9000); await picture(`try-${n}-then`);
  }
})();
