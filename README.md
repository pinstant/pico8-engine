# fake-08 for Pinstant

Engine package `org.pinstant.engine.pico8`: runs PICO-8 carts (`.p8`, `.p8.png`)
with [fake-08](https://github.com/jtothebell/fake-08) by jtothebell (MIT) and its
z8lua interpreter. Not official PICO-8 and not affiliated with Lexaloffle Games;
no Lexaloffle files are included.

- Format id: `pico8` (kind `runtime`). Manifest `extensions` are `.p8` and `.png`
  (the SDK does not accept the two-dot `.p8.png`); both kinds of cart load.
- A game hands over its cart as the first `content` entry, e.g.
  `content/<slug>.p8` or `content/<slug>.p8.png`, with
  `"requires": {"format": "pico8"}`. Other files next to it (for `#include` or
  `load()`) are read from the same folder.
- Video: 128x128, nearest scaling, centred: integer by default (8x = 1024x1024
  at 1080p), or the full screen height with Engine settings > Scaling > Fit
  screen. Screen modes from `poke(0x5f2c, n)` (stretch, mirror, flip, rotate)
  are applied.
- Engine settings (v3; `settings` in `pin.json`, Home > Engine settings):
  Scaling (Pixel perfect / Fit screen) and Volume (0-10). They apply at once,
  also behind the open mini-dash, and the OS keeps them for every cart. Needs
  an OS with engine settings (PES1); on an older one the defaults are used.
  Building needs an SDK with `pin_engine_setting_get` (SDK branch
  `engine-settings`).
- Audio: fake-08's synth, 22050 Hz mono, pushed to the SDK audio stream.
- Input: keyboard arrows, Z/C/N = O, X/V/M = X, Enter/P = pause menu;
  controllers 1-4 D-pad or left stick, A/Y = O, B/X = X, Start = pause menu.
  Player 0 only. Escape quits.
- Cart data (`cartdata`/`dset`) goes to the game's save folder as
  `cartdata-<key>.p8d.txt` (fake-08's text format), written atomically when it
  changes (checked every 2 s), on suspend and on quit.
- Enter/Start opens the cart pause menu: Continue, the cart's own menuitem()
  entries and Reset cart (fake-08's "exit to menu" and "exit to settings" are
  removed; quit through Home).
- Home opens the system menu (with "Reset cart"); suspend and resume are handled
  like the other engines (audio stops and the clock resyncs).

## Layout

| Path | What |
|---|---|
| `src/main.cpp` | Pinstant platform layer (fake-08 `Host`, main loop, overlay) |
| `src/compat/` | Small STL subset the SDK lacks (`string`, `vector`, `map`, `tuple`, ...) |
| `src/z8lua/` | One-line wrappers that compile z8lua's `.c` files as C++ |
| `vendor/fake-08/` | fake-08 `source/` at 814991a2, z8lua at e6928578, lodepng |
| `games/fake08-demo/` | CC0 test cart package (`org.pinstant.test.fake08demo`) |
| `host/` | Host smoke test (runs a cart with the real core, prints the screen) |

Local changes to fake-08 are marked `#ifdef PINSTANT`: no `<regex>` (cart
`#include` matching and UTF-8 glyph conversion rewritten by hand), no
`<fstream>` (stdio instead), and `Vm::flushCartData()`. `hostCommonFunctions.cpp`
and `logger.cpp` are replaced by `src/main.cpp`.

## Build

```sh
python <pinstant>/sdk/tools/pin.py package .
python <pinstant>/sdk/tools/pin.py package games/fake08-demo
sh host/build_smoke.sh <pinstant>/sdk && host/out/smoke.exe test/carts/pinstant-test.p8 120 16
```

Licences: our platform layer is MIT (`LICENSE`). Third-party code keeps its own
licences: see `THIRD_PARTY.md` and `licenses/`.

## Tested

2026-12-11, Pi 400 (OS build Dec 11 2026), quick test only: the CC0 test cart
draws at 60 fps with integer 8x scaling, keyboard and pad input reach the cart,
cart data is written to the save folder and read back, Hold Home suspends
(frozen 67 ms after SUSPENDING) and the cart resumes where it was, a `.p8.png`
cart loads, and Escape quits cleanly. Sound was not checked by ear; the
22050 Hz stream opens and is fed. Not tested: real community carts, `#include`,
multi-cart `load()`, mouse/devkit mode, player 2.
