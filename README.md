<h1 align="center"><img src="app/icons/icon.svg" width="112" alt=""><br>Prong</h1>

<p align="center">A Nintendo 64 emulator in a single HTML file.<br>Accurate, fast on phones, and made for playing together.</p>

![The library, and the player upright and on its side](docs/screens.png)

**[Play in your browser](https://powerbeef.github.io/Prong/)** or **[download the file](https://github.com/PowerBeef/Prong/releases/latest/download/prong.html)**

[![Tests](https://github.com/PowerBeef/Prong/actions/workflows/tests.yml/badge.svg)](https://github.com/PowerBeef/Prong/actions/workflows/tests.yml)

Prong runs the [ares](https://ares-emu.net) N64 core as WebAssembly and draws with WebGPU. Everything is in [`dist/prong.html`](dist/prong.html): no install, no server, no account.

## What it does

- **Low-level graphics on the GPU.** paraLLEl-RDP's compute renderer, translated to WebGPU.
- **Recompiled CPU and RSP.** Blocks are turned into WebAssembly while the game runs.
- **Touch controls that fit the screen.** Laid out for phones, foldables and tablets, upright and on their side. Controls can be moved and resized.
- **Controllers.** Picked up as soon as you press a button, up to four, with rumble where the browser allows it.
- **Online play for two to four.** Rollback, direct connections, a six-character room code. Players can join and leave mid-game.
- **Save states, in-game saves and backups**, kept on the device. The last moment of every game is kept by itself, and so is the one from the time before.
- **Ways out when something breaks.** A lost graphics device is replaced while the game waits. After a crash or a hang, the game goes on from its last kept moment.

## The game that comes with it

![Swirlwind](docs/swirlwind.webp)

**Swirlwind** is an original Nintendo 64 game, made for Prong: glass marbles racing through the sky, over eight tracks in eight worlds. Play for a trophy, one race at a time, against the clock, or push each other off the edge, with one to four players and the computer. Online, everybody gets the whole screen.

Its pictures, tracks, instruments and music are all calculated when it starts, so the whole game takes about 100 KB of the page. Its source is in [`game/`](game), next to its cartridge file, [`swirlwind.z64`](game/swirlwind.z64).

## Use it

Open <https://powerbeef.github.io/Prong/>. It needs a browser with WebGPU:

| | |
|---|---|
| iPhone, iPad | Safari on version 26 or later |
| Mac | A current Chrome, Edge or another Chromium browser. Or Safari on macOS 26 or later, not tried yet |
| Windows, ChromeOS, Android | A current Chrome, Edge or another Chromium browser |
| Linux | The same, with a newer Intel card, or an NVIDIA card on Wayland. With others, WebGPU has to be switched on in `chrome://flags` |

On a phone, add it to the Home Screen to play full screen. On a computer, [install it as an app](#as-an-app). Once opened, it also works offline: the stored copy opens at once, and a newer version is fetched behind it for the next time.

On a computer you can also [download `prong.html`](https://github.com/PowerBeef/Prong/releases/latest/download/prong.html) and open it from disk. On a phone, use the address above: phones often only show a preview of a downloaded page. To host it yourself, put the file on an `https` address, with `app/sw.js` next to it if it should work offline.

### On a computer

![The library and the player in the window of a computer](docs/computer.webp)

| Key | What it does |
|---|---|
| Arrows, with <kbd>Shift</kbd> half way | Stick |
| <kbd>X</kbd> <kbd>C</kbd> <kbd>Z</kbd> <kbd>Enter</kbd> | A, B, Z, Start |
| <kbd>A</kbd> <kbd>S</kbd> | L, R |
| <kbd>I</kbd> <kbd>J</kbd> <kbd>K</kbd> <kbd>L</kbd> | C buttons |
| <kbd>T</kbd> <kbd>F</kbd> <kbd>G</kbd> <kbd>H</kbd> | D-pad |
| <kbd>Esc</kbd> | Menu |
| <kbd>Alt</kbd>+<kbd>Enter</kbd>, or a double click on the game | Full screen |
| <kbd>P</kbd>, <kbd>Tab</kbd> held | Pause, fast forward |
| <kbd>F2</kbd>, <kbd>F4</kbd> | Save a moment, go back to it |
| <kbd>M</kbd>, <kbd>+</kbd>, <kbd>−</kbd> | Sound off, louder, quieter |

The bar under the game has the same with the mouse. It disappears after two seconds. In the library and the menus, the arrow keys and <kbd>Enter</kbd> or a controller get you everywhere: A chooses, B goes back, and the View, Create or minus button opens the menu while you play.

Every key can be changed under Controls, and a second player can have keys on the same keyboard. Controllers made like the console's own are known by themselves: Nintendo's for the Switch, 8BitDo's, and the usual adapters. Most of these layouts come from a public list and haven't been tried on the real thing here. "Assign buttons" puts any of them right.

Add your own cartridge files (`.z64`, `.n64`, `.v64` or a `.zip` of one). They stay on your device. **No commercial games are included, and please don't ask for any.**

### As an app

Chrome and Edge can install Prong: choose **Install Prong** below the game in the library, or the icon at the end of the address bar. In Safari on a Mac, choose **File**, then **Add to Dock**. Prong then has its own window and icon, and opens without a connection.

In Chrome and Edge, a double click on a `.z64`, `.n64` or `.v64` file then plays it. The browser may ask for permission the first time. If another program opens these files, choose Prong under "Open with" once.

## Build it

The page itself needs Python 3 and Node:

```sh
npm install
npm run build        # writes dist/prong.html, and docs/ for GitHub Pages
npm start            # serves it on http://localhost:8080
```

Every build gets a name made from its contents, kept in `app/build.json`; commit it together with `dist/` and `docs/`. The page shows it under Settings, with a report of how Prong runs on that device.

The compiled core is in the repository, so that is enough for work on the app. `npm run format` lays out the sources, `npm run lint` checks them. To build the core too, get [Emscripten](https://emscripten.org) 7, then:

```sh
EMSDK=/path/to/emsdk npm run core
```

The first run fetches ares at the commit in `core/ares.commit` and applies `core/ares.patch`. After changing a shader in `core/rdp/shaders`, run `core/rdp/build.py` (needs `glslang` and `naga`). The two games build with `game/build.sh swirlwind.z64` and `demo/build.sh` (they need `clang`, `lld` and `llvm-objcopy` with MIPS support).

## Where things are

| Folder | What is in it |
|---|---|
| `app/` | The page: library, player, touch controls, controllers, online play, sound |
| `core/` | What turns ares into a web core: glue, translation to WebAssembly, WebGPU renderer, rollback |
| `game/` | Swirlwind, the built-in game, with its source |
| `demo/` | Bumper Stars, a smaller game that some tests use |
| `test/` | Tests, in a browser and on the core alone |
| `dist/` | The finished page |
| `docs/` | The same page as a website, for GitHub Pages |

`app/layout.js` decides where every control goes. `app/brand.py` draws the logo and icon.

## Test it

```sh
npx playwright install chromium
npm test                    # everything but the last two, about 25 minutes on a slow computer
npm test -- core            # what needs no browser
npm test -- sheets lag      # only these
npm test -- suites          # test programs by others. The first time, this builds one of them, which needs Rust
npm test -- phone           # the work on an Android phone, on Linux only
npm test -- desktop         # what draws, and the page in Chrome and Edge as installed, on Windows or a Mac
```

GitHub runs all of them with every push. Every night it also builds the core from source and compares it with `core/out`, byte for byte.

| Test | What it looks after |
|---|---|
| `lint`, `packed` | Unused and undefined names. `dist/` and `docs/` belong to their sources, and `CHANGELOG.md` knows the version |
| `core/check` | The one-minute check: the console's memory and the screen at six points, and the work a field takes. It fails when a count grows by more than 5 % |
| `pace` | The right number of the console's fields at every refresh of the display, and making up for delays |
| `core/programs` | 170 processor programs by PeterLemon, by the PASS and FAIL on their screens. `programs.json` lists what doesn't pass yet |
| `core/order` | The graphics chip is never done before the RSP task that sent it its work, over 24,000 small tasks |
| `core/seats` | The built-in game online: two players get two different pictures of one and the same race |
| `core/suites` | [nemu64-test](https://github.com/thelemmy/nemu64-test), [Snapper64](https://github.com/HailToDodongo/snapper64), [Dillon's n64-tests](https://github.com/Dillonb/n64-tests) and [n64_controller_test](https://github.com/Ryzee119/n64_controller_test). They are fetched or built the first time. `suites.json` lists what doesn't pass yet |
| `core/translate` | Interpreted and translated code do the same: 20,000 random pieces of code, 10,000 random programs for the RSP, and a game played seven ways |
| `core/safari` | The core in Safari's engine, with a fault in it that Prong has to notice |
| `core/picture` | What saves work for the graphics chip never shows: pictures that are not made again, and drawing programs kept from before |
| `core/state`, `rollback`, `ports`, `lost` | Kept moments, going back in time, controllers, a graphics device that goes away |
| `keys` | A computer: the keyboard with its shortcuts and its second player, full screen, the pointer, N64-style controllers, and what someone reads whose browser has no graphics |
| `wide` | A computer: the library, the menus and the bar under the game in 16 window sizes, files dropped on the window, and moving around with the arrow keys and with a controller, which also works on phones |
| `failures` | Broken graphics, engines, moments and storage. Nothing good may be lost |
| `builds` | Names of builds, the report, rooms with two versions |
| `code` | Translated code and the list of drawing programs, kept from one session to the next; code of another build or damaged code |
| `lag`, `life`, `relay` | Online play, also over a bad connection |
| `phone` | What a picture costs an Android phone: the ARM instructions of Swirlwind, counted on a make-believe phone that `test/phone/setup.sh` makes the first time. It fails when they grow by more than 3 % |
| `desktop` | On Windows and a Mac: `core/check`, `core/picture`, `core/lost` and Snapper64 through Direct3D and Metal, and the finished page in the Chrome and Edge that are installed there. Every picture has to be the same as on Linux, dot by dot. Safari draws nothing on GitHub's Mac, so only its scripts are tested |
| `site` | The website, with its offline copy, at its real address. Needs `openssl` |
| `app` | Prong as an installed app: a browser really installs it, starts it without a connection, and opens files and links with it. Also the downloaded page, straight from the disk. Runs in Chrome and Edge on Windows and a Mac too. On Windows, files are also opened through the Explorer, as a double click does. Linux needs `xvfb` |

After a change that is meant to change them, `core/check`, `core/programs`, `core/suites`, `desktop` and `phone` write new values with `--write`. After `core/check`, `desktop` is due as well, because the picture it expects comes from the same minute. `node test/phones.cjs before.html` compares 593 phone and tablet screens of two builds, for changes that are meant for computers only. Set `CHROME` to use another browser. On a computer without a graphics card, `VK_DRIVER_FILES` can point to a software Vulkan driver, and `test/software-gpu.sh` makes a browser that uses it.

The core tests need Node 24 with `--experimental-wasm-jspi` for the way that phones with a recent browser take; `npm test` sees to that.

## Release it

GitHub makes the releases. To bring out a new version:

1. Raise the version: `npm version 1.5.0 --no-git-tag-version`.
2. Write what is new under a heading with that version in `CHANGELOG.md`. `.github/release.sh --notes` shows what the release will say.
3. Run `npm run build` and push to `main`.

Once the tests have passed, the version is released with `dist/prong.html`, and the download link at the top leads to it. A push that leaves the version as it is only updates the website.

## How the console's code runs

The code of both processors is interpreted first. What runs 16 times is translated to WebAssembly. Which of the two ways it runs never shows in what the console does, so two players may differ in it.

- **The main processor** (`core/translate.cpp`): a few blocks at a time become one function, with about 30 to 40 bytes for an instruction. One function leads straight to the next. When you leave a game, its translated code is kept in the browser, up to 8 MB, and the next start uses it again.
- **The RSP** (`core/translate-rsp.cpp`): everything that has run of a program becomes one function, with the vector instructions written as WebAssembly's own. The time that each instruction takes only depends on the code, so it is worked out once. The last 64 programs are kept.

## How accurate it is

- The renderer gives the same bits as paraLLEl-RDP in all 127 RDP test programs, and in the six games compared from power-on.
- Going back and running again, as online play does, gives the same result in those games, down to the byte.
- All 4,742 checks of nemu64-test pass: the processor, the RSP, memory and registers, with many oddities of the real console. Of its 1,639 further checks of exact timing, 680 pass, as many as in ares.
- Snapper64 compares pictures with ones that a real console drew. 4,214 of 6,632 are right, among them all 3,888 of ordinary triangles. The others draw triangles in a mode for rectangles, leave out commands or colours that games normally send, or look into the graphics chip itself.
- Of 170 programs that test the processor and the RSP, 146 give the right result. Of the others, 16 compare registers with what one particular console showed after power-on, six use reserved RSP instructions that no known game does, and two want timing that is exact to the cycle. On those two, the middle error is 0.7 % for whole numbers and 1.6 % for floating point.

## Licence and credits

Prong's own code is under the [ISC licence](LICENSE), like ares. It stands on [ares](https://github.com/ares-emulator/ares), [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp) and the fonts Unbounded and Onest. The layouts of N64-style controllers come from [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB). The full list and all licence texts are in [`app/licences.txt`](app/licences.txt).

Prong is not connected with Nintendo. Nintendo 64 is a trademark of Nintendo.
