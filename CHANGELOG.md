# What is new

A version is released by itself once its part below is written and it has passed the tests. See "Release it" in the [README](README.md).

## 1.11.0

A new game comes with Prong: **Swirlwind**. Glass marbles race through the sky, over eight tracks in eight worlds.

- Grand Tour: four races for a trophy. Quick Race: any track, or a surprise that is new every time. Knockout: push the others off the edge. Time Trial: against the clock and your own best run.
- Jump, boost, and six things to pick up. Four levels, from easy to expert.
- For one to four players. The computer plays the marbles that nobody has chosen.
- Online, everybody gets the whole screen instead of a part of it. Other games show everybody the same picture, as the console does.
- Best times and trophies are kept with your saves.
- Controllers shake, and Android phones vibrate, when something hits you.
- All of it, with its music, takes about 100 KB of Prong. Everything is calculated when the game starts.
- Prong itself is smaller than before, 0.97 MB instead of 1.15 MB, because it is packed more tightly.
- The one-minute check under "How Prong runs here" now plays the new game. Results from before can't be compared with it.
- The old game, Bumper Stars, has left the page. Moments you kept of it are gone.

## 1.10.1

- Resident Evil 2 no longer freezes when you start a new game. The graphics chip could report that it was done a moment before the chip that sends it its work, which never happens on the console. It now takes the time a small drawing takes, as the real one does. Other games that wait for both could have stopped the same way.

## 1.10.0

Prong as an app on a computer. Phones and tablets look and install as before.

- Chrome and Edge install Prong with its own window and icon. The library and the settings offer it. In Safari, it is "Add to Dock".
- A double click on a .z64, .n64 or .v64 file plays it in the installed Prong (Chrome and Edge only). It uses the window that is open. What you were playing is kept, and nobody is taken out of a game with others.
- A link to a room opens in that window as well.
- An icon with round corners for Windows and Linux.

## 1.9.0

The look for computers. Phones and tablets look as before.

- A wide library: your last game on the left, all the others on the right, and what you add or do together at the top right. Windows narrower than 1,000 dots keep the single column.
- One bar under the game with the menu, pause, fast forward, save, volume and full screen. It disappears after two seconds without the mouse. Point at a button and it shows its key.
- Drop cartridge files anywhere on the library. The right mouse button opens a cartridge's page.
- The arrow keys move through the library and every menu. So does a controller, on phones too: A chooses, B goes back, and the View, Create or minus button opens the menu of the game.
- What you press on a controller in a menu doesn't reach the game any more.
- On a computer, Prong says "click" and leaves out the touch controls, unless it has a touch screen.

## 1.8.0

For computers. Phones look and play as before.

- Full screen: with its button, a double click on the game, or Alt and Enter.
- Esc opens the menu and leaves it open. Until now the same press closed it again.
- New keys: Shift for half the stick, P to pause, Tab for fast forward, F2 and F4 to save a moment and go back to it, M, + and − for the sound.
- A page under Controls shows the whole keyboard. Every key can be changed there, and a second player can have keys on it.
- Keys no longer stay pressed when you switch to another window.
- The pointer and the buttons disappear after two seconds without a movement.
- Controllers made like the console's own work without setting them up: Nintendo's for the Switch, 8BitDo's, and adapters by Raphnet, Hyperkin and Mayflash. Not tried on the real ones yet.
- "Assign buttons" hears every kind of D-pad, and a controller only joins when someone presses something on it.
- Sharp pictures on 4K screens.
- When a computer can't run Prong, it says what helps.

## 1.7.1

- Prong now passes all 4,742 checks of nemu64-test, a program that checks an emulator against what the real console does. Version 1.7.0 failed 38 of them. They were about rare things: filling memory by repetition, unusual addresses, errors right after two jumps in a row, and one flag after a division.
- No game is known to need this. Seven games play exactly as before.

## 1.7.0

- From its second start on, a game has its small drawing programs ready from the first picture. Until now a big one had to draw everything for the first seconds. That should matter most on phones, but it is not measured there yet.
- Less work for the graphics chip when a picture stays the same, when a game draws only a part of it, and when it changes many small pieces of memory.
- In games with a high resolution, a tiny piece could be wrong in the first pictures after a kept moment was opened.

## 1.6.0

- Games that calculate a lot with decimals are faster. On the test computer a picture takes a third less time in Bumper Stars. In most other games it is about the same as before. Not measured on phones yet.
- On iPhones, less work to get from one piece of a game's code to the next.

## 1.5.0

- Much less work for the processor, above all on Android phones. A picture takes 40 % fewer instructions there, counted over seven games on a make-believe phone. Not measured on a real one yet.
- Games also start with less work.

## 1.4.1

- Games no longer stop on iPhones with a message about "JSPI" in its details, as Killer Instinct Gold did in its menus.
- Lighter on the graphics chip: Prong now draws with small programs made for what a game uses, instead of one that can do everything. That matters most on Android phones.
- When the graphics chip can't keep up, the game slows down instead of falling further and further behind.
- The report under "How Prong runs here" shows how busy the graphics chip is.

## 1.4.0

- Faster in heavy games. On the test computer a picture takes about 40 % less time in Rogue Squadron and Killer Instinct Gold, 30 % less in Super Smash Bros. and 20 % less in Perfect Dark. Not measured on phones yet.
- Closing the window while a room is still being looked for no longer brings it back.

## 1.3.0

- Games start with much shorter stops and take less work to run.
- The next start of a game is quicker, because Prong keeps what it has translated.
- Bumper Stars no longer freezes.

## 1.2.0

- Less work for every picture, and shorter stops when a scene starts.
- The console's timing is closer to the real one.
- Time that is lost during a long stop is made up for.

## 1.1.0

- Prong recovers by itself when the graphics or the engine stop, and offers the last kept moment.
- A damaged save never replaces a good one.
- Once opened, Prong also opens without a connection.
- Settings show how Prong runs on your device, with a one-minute check.
- A room tells you when two players have different versions.

## 1.0.0

- The first version.
