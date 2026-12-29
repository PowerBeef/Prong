// How many of the console's fields to run at each refresh of the display.
// Where the display runs at a multiple of the console's rate, the two are locked together. That is smoother than keeping
// exact time, and sound absorbs the difference. What gets lost while something takes too long is made up for afterwards,
// up to eight fields: in refreshes that would have none, or with a second field in one that has one already.
class Pace {
  constructor() {
    this.times = []; // between the last refreshes
    this.hz = 60;
    this.skipped = 0;
    this.cost = 0; // of one field on average, in ms
    this.reset();
  }
  reset() {
    this.last = this.work = this.part = this.owed = this.extra = this.rest = this.held = this.tight = 0;
    this.calm = Pace.Calm;
  }
  // what the fields of this refresh took, with everything around them
  took(ms, fields) {
    this.work = ms;
    if (fields) this.cost += (Math.min(ms / fields, 50) - this.cost) * 0.1;
  }
  // The GPU is too far behind for another field at this refresh. A short stop is made up for. Where that happens all the time,
  // the game runs as fast as the GPU can, without a pile of work that keeps growing.
  hold(now) {
    if (this.last) this.held += now - this.last;
    this.last = now;
    this.work = 0;
    this.tight += (1 - this.tight) * 0.05;
  }
  // now: when this refresh began. rate: fields the console makes in a second. speed: more than 1 to run ahead.
  due(now, rate, speed) {
    const { times } = this,
      dt = this.last ? now - this.last : 1000 / this.hz;
    // long work hides refreshes, and would make the display look slower than it is
    if (this.last && dt > 0 && dt < 100 && this.work * 2 < Math.max(dt, 1000 / this.hz)) {
      times.push(dt);
      if (times.length > 60) times.shift();
      if (times.length >= 20) {
        const middle = [...times].sort((a, b) => a - b)[times.length >> 1],
          usual = times.filter(t => t > middle * 0.5 && t < middle * 1.5);
        this.hz = (1000 * usual.length) / usual.reduce((a, b) => a + b);
      }
    }
    this.last = now;
    this.work = 0;
    const target = rate * speed,
      ratio = this.hz / target,
      whole = Math.round(ratio),
      known = times.length >= 20,
      locked = known && whole >= 1 && Math.abs(ratio - whole) < 0.012 * whole && speed == 1,
      lost = this.tight > 0.3 ? this.held : 0,
      wait = Math.min(dt + this.held - lost, 1000);
    this.skipped += (lost / 1000) * target;
    this.held = 0;
    this.tight *= 0.95;
    // the refreshes that went by, counted so that a late one and an early one after it make two and not three
    this.part += (wait * this.hz) / 1000;
    const passed = Math.max(0, Math.round(this.part));
    this.part = (this.part - passed) * 0.9;
    this.calm = passed > 1 ? 0 : this.calm + 1;
    this.owed += locked ? passed / whole : (wait / 1000) * target;

    // what the display's rate asks for, or a hurry
    const usual = speed > 1 ? Math.max(2, Math.ceil(speed)) : ratio < 0.988 ? 2 : 1;
    let n = Math.min(Math.floor(this.owed + 1e-3), usual);
    this.owed -= n;
    // and one more to catch up. Where fields take longer than they last, two in a row wait less for the display.
    const slow = this.cost * target > 950 || (known && !locked),
      ready = this.extra || (this.calm >= Pace.Calm && this.rest <= 0 && whole <= 1) || (!known && this.cost * 2 < 0.9 * dt);
    this.rest--;
    if (speed > 1 || this.owed < 1 || !n || this.tight > 0.3) this.extra = 0;
    else if (slow || ready) {
      n++;
      this.owed--;
      if (++this.extra > Pace.Tries && !slow) {
        // it doesn't help: a phone that is late all the time shouldn't be given more to do
        this.skipped += Math.floor(this.owed);
        this.owed = this.extra = 0;
        this.rest = Pace.Rest;
      }
    }
    const keep = speed > 1 ? 2 * speed : Pace.Most;
    if (this.owed > keep) {
      this.skipped += Math.floor(this.owed - keep);
      this.owed = keep;
    }
    return n;
  }
}
Pace.Most = 8;
Pace.Calm = 3; // refreshes in time before that starts
Pace.Tries = 16; // that many times in a row
Pace.Rest = 60; // refreshes before the next attempt
if (typeof module != 'undefined') module.exports = { Pace };
