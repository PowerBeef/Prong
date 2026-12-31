# What is new

A version is released by itself once its part below is written and it has passed the tests. See "Release it" in the [README](README.md).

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
