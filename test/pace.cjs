// app/pace.js against made-up displays: the right number of fields, evenly, and made up for after a delay.
const { Pace } = require('../app/pace.js');
let bad = 0;
const check = (what, good, seen) => {
  if (!good) bad++;
  console.log(good ? 'ok  ' : 'FAIL', what, '|', seen);
};

// A display that calls at hz, and fields that take cost(number) ms. A call that comes while fields are still running is lost.
function play({ hz, rate = 59.94, seconds = 20, cost = () => 4, jitter = 0, speed = 1, pictures = () => 0 }) {
  const pace = new Pace();
  const runs = [];
  let seed = 1;
  const shake = () => ((seed = (seed * 16807) % 2147483647) / 2147483647 - 0.5) * jitter;
  let busy = 0;
  let fields = 0;
  for (let tick = 0; tick < seconds * hz; tick++) {
    const now = (tick * 1000) / hz;
    if (busy > now) continue;
    const n = pace.due(now + shake(), rate, speed);
    let ms = 0;
    for (let i = 0; i < n; i++) ms += cost(fields++, now);
    pace.took(ms, n);
    if (n) ms += pictures(n);
    busy = now + ms;
    runs.push({ now, n });
  }
  return { pace, runs, fields, late: runs.filter(r => r.now > 2000), rate: fields / seconds };
}
const most = list => Math.max(...list.map(r => r.n));
const near = (a, b, share) => Math.abs(a / b - 1) < share;

for (const hz of [60, 59.94, 120, 180]) {
  const whole = Math.round(hz / 60);
  const { late, pace } = play({ hz, jitter: 120 / hz });
  const at = late.flatMap((r, i) => (r.n ? [i] : []));
  const even = at.every((v, i) => !i || v - at[i - 1] == whole);
  check(`${hz} Hz: one field in every ${whole == 1 ? '' : whole + ' '}refresh${whole == 1 ? '' : 'es'}`, even && most(late) == 1 && !pace.skipped, `${pace.hz.toFixed(1)} Hz measured`);
}
for (const [hz, rate] of [[90, 59.94], [75, 59.94], [144, 59.94], [50, 59.94], [30, 59.94], [60, 50], [250, 59.94]]) {
  const r = play({ hz, rate });
  check(`${hz} Hz, console at ${rate}: on time`, near(r.rate, rate, 0.004) && !r.pace.skipped, `${r.rate.toFixed(2)} fields a second, at most ${most(r.late)} in a refresh`);
}
{
  const r = play({ hz: 60, speed: 3 });
  check('three times as fast', near(r.rate, 180, 0.01), `${r.rate.toFixed(1)} fields a second`);
}
{
  // something takes 120 ms after ten seconds
  const stall = n => (n == 600 ? 120 : 4);
  const r = play({ hz: 60, cost: stall });
  const doubles = r.late.filter(r => r.n > 1);
  const back = doubles.length ? doubles.at(-1).now - 10000 : 0;
  check('a delay of 120 ms is made up for', near(r.fields, 20 * 60, 0.002) && !r.pace.skipped, `${r.fields} fields of ${20 * 60}, ${Math.round(back)} ms after it began`);
}
{
  const r = play({ hz: 60, cost: n => (n == 600 ? 3000 : 4) });
  const doubles = r.late.filter(r => r.n > 1).length;
  check('of three seconds only eight fields are', doubles == 8 && r.pace.skipped > 40, `${doubles} made up for, ${r.pace.skipped} lost`);
}
{
  // The graphics are what holds this phone back: every refresh with a new picture comes late, though the work seems little.
  const r = play({ hz: 60, seconds: 60, cost: () => 5, pictures: n => 17 + 6 * n });
  check('late pictures: nearer to full speed, but never more than three fields each', r.rate > 45 && most(r.late) <= 3, `${r.rate.toFixed(1)} a second`);
}
{
  // Fields take two thirds of a refresh. Two at a time would fit into two refreshes for ever, at half the pictures.
  const r = play({ hz: 60, seconds: 60, cost: n => (n < 30 ? 14 : 10.5) });
  const end = r.runs.filter(r => r.now > 10000);
  check('no getting stuck with two fields at a time', most(end) == 1, `${end.filter(r => r.n > 1).length} double after ten seconds`);
}
{
  const one = play({ hz: 60, cost: () => 20 });
  check('fields that take longer than they last', one.rate > 38, `${one.rate.toFixed(1)} a second, 30 if each waited for the display`);
}
// A GPU that takes gpu(number) ms for a field and has a queue, as in app/worker.js.
function queued({ hz, gpu, rate = 59.94, seconds = 20, Ahead = 3 }) {
  const pace = new Pace();
  let [fields, free, delay] = [0, 0, 0];
  let waiting = [];
  for (let tick = 0; tick < seconds * hz; tick++) {
    const now = (tick * 1000) / hz;
    waiting = waiting.filter(end => end > now);
    if (waiting.length > Ahead) {
      pace.hold(now);
      continue;
    }
    const n = pace.due(now, rate, 1);
    if (!n) continue;
    for (let i = 0; i < n; i++) free = Math.max(free, now) + gpu(fields++);
    pace.took(4 * n, n);
    waiting.push(free);
    delay = Math.max(delay, free - now);
  }
  return { pace, fields, rate: fields / seconds, delay };
}
for (const [hz, ms] of [[60, 25], [120, 25], [60, 50], [120, 18]]) {
  const r = queued({ hz, gpu: () => ms });
  const text = `${r.rate.toFixed(1)} fields a second of ${(1000 / ms).toFixed(1)}, at most ${r.delay.toFixed(0)} ms behind, ${r.pace.hz.toFixed(0)} Hz measured`;
  check(`${hz} Hz, a GPU that takes ${ms} ms`, r.rate > (0.94 * 1000) / ms && r.delay < 9 * ms && near(r.pace.hz, hz, 0.02), text);
}
{
  const r = queued({ hz: 60, gpu: n => (n == 600 ? 110 : 8) });
  check('a GPU that stops once for 110 ms', near(r.fields, 20 * 60, 0.003) && !r.pace.skipped, `${r.fields} fields of ${20 * 60}`);
}
process.exit(bad ? 1 : 0);
