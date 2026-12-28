<h1 align="center"><img src="app/icons/icon.svg" width="112" alt=""><br>Prong</h1>

<p align="center">A Nintendo 64 emulator in a single HTML file.<br>Accurate, fast on phones, and made for playing together.</p>

![The library, and the player upright and on its side](docs/screens.png)

Prong runs the [ares](https://ares-emu.net) N64 core as WebAssembly and draws with WebGPU. Everything is in [`dist/prong.html`](dist/prong.html): no install, no server, no account.

## What it does

- **Low-level graphics on the GPU.** paraLLEl-RDP's compute renderer, translated to WebGPU.
- **Recompiled CPU and RSP.** Blocks are turned into WebAssembly while the game runs.
- **Touch controls that fit the screen.** Laid out for phones, foldables and tablets, upright and on their side. Controls can be moved and resized.
- **Controllers.** Picked up as soon as you press a button, up to four, with rumble where the browser allows it.
- **Online play for two to four.** Rollback, direct connections, a six-character room code. Players can join and leave mid-game.
- **Save states, in-game saves and backups**, kept on the device. The last moment of every game is kept by itself, and so is the one from the time before.
- **Ways out when something breaks.** A lost graphics device is replaced while the game waits. After a crash or a hang, the game goes on from its last kept moment.

One small original game, Bumper Stars, is built in, so there is something to play right away.

## Use it

Open `dist/prong.html` in a browser with WebGPU:

| | |
|---|---|
| iPhone, iPad, Mac | Safari on version 26 or later |
| Android, Windows, ChromeOS | A current Chrome or another Chromium browser |

For online play, and to keep it on the Home Screen, host the file on an `https` address. Put `sw.js` next to it and it also works offline: the stored copy opens at once, and a newer version is fetched behind it for the next time.

Add your own cartridge files (`.z64`, `.n64`, `.v64` or a `.zip` of one). They stay on your device. **No commercial games are included, and please don't ask for any.**

## Build it

The page itself needs Python 3 and Node:

```sh
npm install
npm run build        # writes dist/prong.html, and docs/ for GitHub Pages
npm start            # serves it on http://localhost:8080
```

The compiled core is in the repository, so that is enough for work on the app. To build the core too, get [Emscripten](https://emscripten.org) 7, then:

```sh
EMSDK=/path/to/emsdk npm run core
```

The first run fetches ares at the commit in `core/ares.commit` and applies `core/ares.patch`. After changing a shader in `core/rdp/shaders`, run `core/rdp/build.py` (needs `glslang` and `naga`). The demo game builds with `demo/build.sh` (needs `clang`, `lld` and `llvm-objcopy` with MIPS support).

## Where things are

| Folder | What is in it |
|---|---|
| `app/` | The page: library, player, touch controls, controllers, online play, sound |
| `core/` | What turns ares into a web core: glue, WebAssembly recompiler back end, WebGPU renderer, rollback |
| `demo/` | Bumper Stars, the built-in game, with its source |
| `test/` | Tests, in a browser and on the core alone |
| `dist/` | The finished page |
| `docs/` | The same page as a website, for GitHub Pages |

`app/layout.js` decides where every control goes. `app/brand.py` draws the logo and icon.

## Test it

```sh
npx playwright install chromium
npm test             # or: npm test -- plan touch
```

`test/failures.cjs` breaks things on purpose: the graphics device, the engine, kept moments, storage. `test/site.cjs` checks the website version, with its offline copy, at its real address; it needs `openssl`. Set `CHROME` to use another browser. On a computer without a GPU, `VK_DRIVER_FILES` can point to a software Vulkan driver.

`test/core` checks the core without a browser, for example `node --experimental-wasm-jspi test/core/state.cjs demo/bumper.z64`. `test/core/lost.cjs` takes the graphics device away again and again while a game runs.

## How accurate it is

- The renderer gives the same bits as paraLLEl-RDP in all 127 RDP test programs, and in the six games compared from power-on.
- Going back and running again, as online play does, gives the same result in those games, down to the byte.
- Two CPU timing tests fail: some instruction loops run about 9 % too fast. In the wider CPU and RSP picture tests, 68 of 114 and 36 of 56 match exactly. The differences looked at so far were in how the picture is scaled, but not all have been looked at.

## Licence and credits

Prong's own code is under the [ISC licence](LICENSE), like ares. It stands on [ares](https://github.com/ares-emulator/ares), [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp), [sljit](https://github.com/zherczeg/sljit) and the fonts Unbounded and Onest. The full list and all licence texts are in [`app/licences.txt`](app/licences.txt).

Prong is not connected with Nintendo. Nintendo 64 is a trademark of Nintendo.
