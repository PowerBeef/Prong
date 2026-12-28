// The one-minute check: Bumper Stars, played by a fixed hand. What the hand does depends only on the field and the
// player, and is made from whole numbers, so that every device plays exactly the same game.
const Check = {
  fields: 1800, // half a minute on the console
  every: 300, // how often the console's memory is compared
  hand(field, player) {
    if (field < 60) return 0;
    if (field % 600 < 66 && !player) return 0x10000000; // Start, also after a round has ended
    const turn = Math.imul(Math.floor(field / 24) + 1 + player * 977, 2654435761) >>> 0, // another direction every 24 fields
      x = ((turn >>> 8) & 127) - 64,
      y = ((turn >>> 16) & 127) - 64,
      dash = field % 40 < 4 ? 0x80000000 : 0;
    return (dash | ((x & 255) << 8) | (y & 255)) >>> 0;
  },
};
if (typeof module != 'undefined') module.exports = { Check };
