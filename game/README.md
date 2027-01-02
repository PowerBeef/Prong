# Swirlwind

The game that comes with Prong: glass marbles racing through the sky. It is a Nintendo 64 program in C, with a 3D program of its own for the signal processor, and uses no library.

```sh
./build.sh swirlwind.z64     # needs clang, lld and llvm-objcopy with MIPS support, and Python 3
```

## Why it is so small

The cartridge holds 181 KB of program and no data files. Packed, that is 79 KB. Everything else is calculated when it starts:

- **Pictures.** The swirls in the marbles, the road patterns and the clouds are formulas (`paint.h`, `world.h`). The letters are a few strokes each, drawn with round ends and a shadow (`ui.h`).
- **Tracks.** A track is a list of 21 to 28 pieces of six bytes: this long, this much of a turn, this steep, this wide (`tracks.h`). `track.h` turns it into a smooth surface. The surprise track makes its own list (`surprise.h`).
- **Scenery.** Trees, towers, gears and planets are outlines turned on a lathe (`models.h`).
- **Sound.** Fourteen instruments and eight noises are made from waves (`sound.h`). The ten pieces of music are written as notes in text (`songs.h`).

## How it works

The race and the pictures are two separate things. The race moves on exactly 60 times a second, in the interrupt that the television causes, and depends on nothing but the controllers (`race.h`, `game.h`). In the time that is left, the main program draws the latest state of it (`draw.h`, `menu.h`). If a picture takes too long, one is missing, and the next ones become a little simpler. The race never slows down.

That is also what makes it good online. Prong runs the same game on every device and sends only what the players press. So the race has to be the same everywhere, but the pictures don't: everybody gets the whole screen for their own marble. Prong leaves a note in the cartridge for that, at `0x10000ff0`: whose screen this is, and for how many fields nobody will look. Those are not drawn at all. In return, the game leaves a checksum of the race at `0x300` in memory, with which Prong notices if two devices have come apart.

`swirl.rsp` is the program for the signal processor: 763 of the 1024 instructions that fit. It moves corners onto the screen, turns triangles into commands for the graphics chip, and mixes the sound. `rsp.py` assembles it and puts the instructions into an order in which they wait less for each other.

## Files

| File | What is in it |
|---|---|
| `main.c` | Start, interrupt, controllers, saving, and the loop that draws |
| `race.h` | Rolling, bumping, falling, things to pick up, and the computer's players |
| `game.h` | Title, menus, races and what comes after them |
| `track.h`, `tracks.h`, `surprise.h` | Tracks: how they are made, the eight of them, and made-up ones |
| `gfx.h`, `swirl.rsp`, `rsp.py` | Drawing triangles: the lists, the signal processor's program, its assembler |
| `draw.h`, `menu.h`, `ui.h` | What is seen: the world, the screens, letters and bars |
| `world.h`, `models.h`, `paint.h` | The eight worlds: colours and sky, scenery, pictures |
| `sound.h`, `songs.h`, `listen.h` | Instruments, music, and what a race sounds like |
| `start.S`, `boot.S`, `link.ld`, `mkrom.py` | From the cartridge into memory, and the cartridge file itself |

For trying things out, `EXTRA` passes flags to the compiler: `EXTRA="-DAUTO -DCOURSE=3"` starts right on the fourth track with the computer playing, `-DPLAYERS=15` splits the screen for four, and `-DCOURSE=23` is the knockout in that world. `DEBUG=1` keeps measuring how long everything takes.
