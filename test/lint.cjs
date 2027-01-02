// Names that are used but not defined, or defined but not used, and lines that are too long to read.
// The page's files share one scope, so each group is checked as it is packed (app/pack.py), and reported by file.
const { Linter } = require('eslint');
const globals = require('globals');
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '..');
const read = name => fs.readFileSync(path.join(root, name), 'utf8');
const app = ['unpack', 'store', 'layout', 'pads', 'keys', 'net', 'queue', 'sound', 'main', 'launch', 'desk', 'steer', 'report', 'together'].map(n => `app/${n}.js`);
const groups = [
  { files: app, globals: globals.browser },
  { files: ['core/gpu.js', 'app/unpack.js', 'app/hand.js', 'app/pace.js', 'app/worker.js'], globals: { ...globals.browser, N64Core: 'readonly' }, used: ['emulatorMain'] },
  { files: ['app/queue.js', 'app/worklet.js'], globals: { ...globals.audioWorklet } },
  { files: ['app/sw.js'], globals: globals.serviceworker },
];
const Longest = 160;
let bad = 0;

for (const group of groups) {
  const from = [];
  let text = '';
  for (const name of group.files) {
    from.push([text.split('\n').length, name]);
    text += read(name) + '\n';
  }
  const place = line => {
    const [start, name] = from.findLast(([start]) => start <= line);
    return `${name}:${line - start + 1}`;
  };
  const config = {
    languageOptions: {
      ecmaVersion: 'latest',
      sourceType: 'script',
      globals: { ...group.globals, module: 'readonly', globalThis: 'readonly', WebAssembly: 'readonly' },
    },
    rules: {
      'no-undef': 'error',
      'no-unused-vars': ['error', { args: 'none', caughtErrors: 'none', varsIgnorePattern: `^(${(group.used || ['-']).join('|')})$` }],
      'no-redeclare': ['error', { builtinGlobals: false }],
      'no-dupe-keys': 'error',
      'no-dupe-args': 'error',
      'no-unreachable': 'error',
      'no-const-assign': 'error',
      'no-self-assign': 'error',
      'use-isnan': 'error',
      'valid-typeof': 'error',
    },
  };
  for (const m of new Linter().verify(text, config)) {
    bad++;
    console.log('FAIL', place(m.line), m.message);
  }
}

for (const name of [...fs.readdirSync(path.join(root, 'app')).filter(n => n.endsWith('.js')).map(n => 'app/' + n), 'core/gpu.js']) {
  read(name)
    .split('\n')
    .forEach((line, i) => {
      if (line.length <= Longest) return;
      bad++;
      console.log('FAIL', `${name}:${i + 1}`, `${line.length} characters`);
    });
}
console.log(bad ? `${bad} remarks` : 'no remarks');
process.exit(bad ? 1 : 0);
