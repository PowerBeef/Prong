// The one-minute check: Swirlwind, played by a fixed hand. What the hand does depends only on the field and is made from
// whole numbers, so that every device plays exactly the same game.
const Check = {
  fields: 1800, // half a minute on the console
  every: 300, // how often the console's memory is compared
  ports: [1, 0, 0, 0],
  hand(field, player) {
    if (player || field < 240) return 0;
    const turn = Math.imul(Math.floor(field / 24) + 1, 2654435761) >>> 0, // another direction every 24 fields
      x = ((turn >>> 8) & 127) - 64,
      press = field % 90 < 5 ? 0x80000000 : field > 800 && field % 200 < 60 ? 0x20000000 : 0; // through the menus, later jumps, and boosts
    return field < 800 ? press >>> 0 : (press | ((x & 255) << 8) | 80) >>> 0;
  },
};
if (typeof module != 'undefined') module.exports = { Check };
