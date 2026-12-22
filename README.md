# flipper-wasm

The official [Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware)
(release 1.4.3) compiled to WebAssembly, so its real desktop, dolphin animations, menus,
settings and apps run in a browser tab.

> **Unofficial.** This project is not affiliated with, endorsed or sponsored by Flipper
> Devices Inc. "Flipper" and "Flipper Zero" are trademarks of Flipper Devices Inc. The
> firmware, its artwork and its dolphin animations are Copyright (C) Flipper Devices Inc. and
> contributors, used here under the GPL-3.0. This build is modified.

It is not an emulator of the STM32 chip: the firmware's own C sources are built for wasm32
against a small port layer that stands in for the hardware. Try it by building and serving
`dist/` (below), or grab a [release](https://github.com/yassinsolim/flipper-wasm/releases).

## What works

- Boot to the desktop in well under a second, with the idle dolphin animations.
- Main menu, Settings (LCD and notifications, storage, power, desktop, passport, system, clock
  and alarm, about), the Archive, the Apps browser, and Snake.
- The six buttons behave like the real switches: the firmware's own input service does the
  debounce and short, long (300 ms) and repeat (150 ms) timing, so holds work (hold Up to lock,
  three Backs to unlock, hold Back for 5 s to power off).
- Settings and the dolphin's progress are saved in IndexedDB and come back on the next visit,
  including the ones the firmware keeps in RTC backup registers (left handed mode, log level,
  units and time and date formats, the clock). A reload clears what a reset would: boot mode,
  fault data, the lock flag and the PIN.
- The piezo speaker plays through Web Audio once the page has had a user gesture (a key or a
  button press). The firmware timestamps every change of the PWM, so notes keep their length
  to the millisecond, including ones shorter than a frame; there is a mute button.
- LCD backlight, the RGB LED and the vibro motor are reported to the page.
- Clock alarms are wired to the emulated RTC (checked every 250 ms; not yet tested end to end).
- The About screen opens with a notice for this build (GPL-3.0, modified, no warranty, source).

## What doesn't

A browser has none of the Flipper's radios or ports, so these apps open a screen saying so:
Sub-GHz, 125 kHz RFID, NFC, Infrared, GPIO, iButton, Bad USB, U2F, Bluetooth and Expansion
Modules. Also missing: qFlipper, the CLI and RPC over USB or BLE, loading `.fap` files from the
SD card (they are ARM ELF binaries; apps have to be compiled into the wasm build), the mJS
script runner, and formatting the SD card. A PIN set on the lock screen lives in the emulated
RTC, so a reload forgets it (on purpose: a visitor can't lock the next one out).

## How it works

- **Scheduler.** FreeRTOS 10.5.1, the firmware's own kernel, runs unmodified on a new port
  (`port/freertos/`) where every task is an Emscripten fiber (Asyncify). There is no
  preemption: switches happen where the kernel asks for a yield, which is where furi code
  blocks anyway. JavaScript owns the clock and calls `flipper_step(ms)`, which feeds one kernel
  tick per millisecond and runs whatever became ready. When every task blocks, the idle hook
  hands control back to the browser, so nothing busy waits and pausing is free.
- **Furi and services** (gui, input, notification, storage, dolphin, desktop, loader,
  dialogs, power, locale), the settings apps, the archive and Snake are compiled as they are.
  The patch to firmware sources (`patches/ofw-1.4.3-wasm.patch`) is small: `furi_crash` can't
  use the ARM `r12` trick, one debugger breakpoint, and the About notice.
- **HAL** (`port/target/`): the `furi_hal_*` calls those services make. Buttons are GPIO pins
  with EXTI callbacks. The display is read through the GUI's framebuffer hook (the one qFlipper
  screen streaming uses).
- **Storage.** The SD card is a folder in Emscripten's filesystem
  (`port/services/storage_ext_posix.c` replaces the FatFS backend).
- **Apps.** `port/services/wasm_apps.c` replaces the `.fap` ELF loader with a static registry,
  so the loader, the Apps browser and the Archive run unmodified.

## Build

Needs macOS or Linux with git, Python 3, CMake, Ninja and Node. Emscripten is installed into
`toolchain/` (about 1.8 GB) on the first run. On Windows, run the same commands from Git Bash
with an Emscripten that is already on the `PATH` and `FLIPPER_WASM_SYSTEM_EMSDK=1` set, which
skips the install (that is the Windows setup that has been tried).

```sh
./tools/build.sh                 # emsdk, firmware 1.4.3 + patch, assets, release wasm, sd image
./tools/export_web.sh dist       # flipper.mjs, flipper.wasm, flipper-worker.js, sd.img, demo page
python3 -m http.server -d dist 5391   # then open http://127.0.0.1:5391/
npm run smoke                    # boots the build in node, prints ascii frames in a terminal
```

## Tests

The tests run against `build/wasm-release`, so build first. They use Node's own test runner
and, for the page, Playwright's Chromium (`npm install`, then `npx playwright install chromium`).

```sh
npm run test:node      # firmware in node: boot, clock, speaker timing, heap; lcd and buzzer units
npm run test:browser   # the demo page: keyboard, touch, pause, saving, error recovery, layout
npm test               # both
node tools/browser_check.mjs http://127.0.0.1:5391/ shots   # screenshots of a served dist/
```

Pinned inputs: firmware tag `1.4.3` (commit `8622f1a`), submodules `lib/mlib`,
`lib/FreeRTOS-Kernel`, `lib/heatshrink` at the commits that tag records, Emscripten 6.0.10.

Release output: `flipper.wasm` 630 KB (204 KB gzip), `flipper.mjs` 71 KB, `sd.img` 270 KB
(gzipped tar, 20 level 1 dolphin animations). It runs 3 s of firmware time in about 33 ms on
an Apple M5, so well under 1% of one core in a browser worker.

## Embedding

`flipper-worker.js` runs everything in a module Web Worker; the page only talks to it through
`postMessage`. The worker needs `script-src 'self' 'wasm-unsafe-eval'` and
`connect-src 'self'`, and no COOP/COEP headers (no SharedArrayBuffer).

Messages to the worker: `init` (`moduleUrl`, `wasmUrl`, `sdUrl`, `name`, `storageKey`,
`resetStorage` to start from an empty store), `input` (`key` 0 to 5 = up, down, right, left,
ok, back; `pressed`), `pause`, `resume`, `awake` (keep the backlight on), `wake` (backlight on
like a key press), `battery`, `flush` and `reset-storage` (both take an `id` and are answered
with `flushed` and `storage-cleared` once IndexedDB has finished).

Saved state lives in the IndexedDB database `flipper-wasm-<storageKey>`: the SD files under
`/sd/.int` and `/sd/apps_data`, plus the RTC backup registers under the key `rtc:backup`.
Changes are written every two seconds; send `flush` and wait for the answer before ending
the worker. Where the browser refuses to store site data the firmware still runs and the
worker says so with `storage` (`available: false`).

Messages from it: `ready`, `frame` (1024 bytes in u8g2 tile layout, plus the canvas
orientation), `hw` (LED, backlight, vibro), `speaker` (`frequency`, `volume`, and `time`: when
the firmware made the change, in milliseconds on the `performance.timeOrigin` clock, so a
page can schedule it), `power`, `storage`, `stats` (every two seconds: `busy` share of the
worker's time, firmware `tick`, `heapUsed`, `threads`), `crash`, `error`, `log`.

`web/demo/` has a small page that uses it. `flipper-device.js` wraps the worker in a
`FlipperDevice` (options `storageKey`, `sound`, `scale`, `name`): `press`, `release` and `tap`
for buttons, `pause(reason)` and `resume(reason)` (it runs while nobody wants it paused, so a
hidden tab and the user's pause button don't undo each other), `flush()`, `restart()` (saves
first), `resetStorage()` (restarts from the factory state), `muted`, and `lcd.setScale(n)` to
draw `n` canvas pixels per LCD pixel. `bindKeyboard` maps arrows, Enter, Space and Backspace,
and leaves browser shortcuts, form fields and focused buttons alone.

## License

GPL-3.0-or-later, the same license as the firmware (see `LICENSE`). If you ship a build, ship
this source (or a link to it) and the license with it.
