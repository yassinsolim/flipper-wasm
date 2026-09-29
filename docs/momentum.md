# Momentum build (planned)

Goal: a second build from [Momentum](https://github.com/Next-Flip/Momentum-Firmware)
(GPL-3.0), switchable next to the official one. Not started; the official build ships first.

## License check first

Momentum bundles community work with its own licenses, and everything linked into a GPL wasm
build has to be GPL compatible:

- `applications/external` is a submodule (`Next-Flip/Momentum-Apps`) of community apps. Make a
  table of each app we'd link: upstream repo, license file, author. Only GPL-3.0 compatible ones
  (GPL, LGPL, MIT, BSD, Apache 2.0) go in. No license means leave it out.
- `assets/packs` holds asset packs (animations, icons, fonts) by community artists. Same table;
  ship Momentum's default pack only unless a pack's license allows redistribution.
- Keep the table in this repo (`docs/momentum-licenses.md`) with the commit it was checked at.

## Port

The port layer should carry over: same FreeRTOS, furi and HAL surface. Expected extra work:

- Momentum's own libraries (`lib/momentum`, `lib/uzlib`) and settings app
  (`applications/main/momentum_app`), plus any `furi_hal` calls they add.
- Its asset pack loader reads packs from `/ext/asset_packs`; the SD image gets the default pack.
- Its main menu styles and desktop keybinds are settings, stored on the SD card like the rest.
- Pick games to link from the checked app table (Snake, Tetris, 2048, Flappy and similar).
- Pin a release tag (currently `mntm-012`) and keep a separate patch file.

## Switching

- Build output goes to `dist/momentum/` next to `dist/ofw/`; each has its own `sd.img`.
- The worker's `storageKey` keeps the two firmwares' saved settings apart (`ofw`, `mntm`).
- The page switches by restarting the worker with the other build. On the site that's a small
  toggle by the device (or an entry in the About screen), remembered in localStorage.

Estimate: 3 to 5 days for the port, plus the license table.
