# Olympus firmware mod plan (film looks)

Started Dec 12, 2026 · TCM

Film looks for Olympus cameras. How to install and use them: [oly-film/README.md](../../README.md). In detail: [the E-P2's features](../e-p2.md), [looks and the look tools](../looks.md), [toolchain, layout, tests and plugins](../development.md). Addresses and evidence: [E-P2 port notes](../ep2-port.md), [menu row map](../menurow.md). This folder holds the status of each camera, the camera test results and the open work.

## Status

| Camera | On the camera now | Last passed camera test | Open work |
|---|---|---|---|
| PEN E-P2 (firmware 1.3) | Image `4785478e…` flashed (test 96): a look and grain for each picture mode, set in two rows on the Picture Mode pages or on the Fn panel, from the eight looks a card file names or all 25; the photo on RAW Data Edit's dialog changes to the picked look, the camera's own grain texture in full-size JPEGs, also of RAW + JPEG, the Fn panel stays shut while an ISO, AF, WB or Drive menu is open and flickers only rarely on a change, Highlight, Shadow and toning from the card file, split toning, the look pick on RAW Data Edit, the look tag, and the look name in each photo's EXIF, also on a shot right after switch-on. Its plugin is `f9bfef16…`. Its card files are `FILMFX.CFG` and `FILMFX.LKS`. The hashes are `[known.*]` in `cameras/ep2/camera.toml`. | Test 96 (Dec 26) | [ep2/05-next-steps.md](ep2/05-next-steps.md) |
| XZ-1 (firmware 1.5) | Image `18b8fcdc…` flashed: the film looks (`plugin/xzlook`, `70fb1658…`) with Highlight, Shadow, toning and the camera's own grain texture (HIGH, full-size photos up to ISO 800), picked by the picture mode (Portrait is Reggie Portra), in photos, live view, movies and RAW Data Edit. Film Look and Grain rows on the Picture Mode pages of the menu, kept over power-off; Grain is grey without a look. | XZ-1 test 14 (Dec 24) | [xz1/05-next-steps.md](xz1/05-next-steps.md) |
| Lumix GF1 (firmware 1.22) | The author has one (Dec 23), backed up over USB; recovery from the card works; film looks work on it: it runs image 0x43 (test 26), all 25 looks, picked with the rear dial on the FILM MODE screen, with their own warmth, Velvia with a shadow tint, auto exposure as in Standard, manual exposure in movies on C1, and a minimum shutter speed for ISO AUTO in the REC menu, with ISO up to 3200, and the flash's power set in the quick menu (open gate was tried and dropped). The film mode curves and colour tables are traced to the hardware (saturation, hue and colour regions, no per-channel curves), every film mode is matched to its tables, and an image patcher exists (`gf1fw` in `lumixfw/`). `looklab gf1` turns a look's tone and colour into a film mode's curves and colour tables. `gf1fw` sets the two checksums and the build number the updater's header check wants (no crypto). The firmware can also reflash itself from the card at power-on, if it still starts, `gf1usb` can back up its flash over USB, and `gf1ahx` makes the recovery file. | GF1 test 26 (Dec 31) | [gf1/05-next-steps.md](gf1/05-next-steps.md) |

Camera test results, with dates and hashes: E-P2 in [ep2/04-camera-tests.md](ep2/04-camera-tests.md), XZ-1 in the test notes in `xz1/`, GF1 in [gf1/18-done.md](gf1/18-done.md).

## Contents

Shared (`common/`):

| File | What it holds |
|---|---|
| [03-card-flash-procedure.md](common/03-card-flash-procedure.md) | How to flash from the SD card (confirmed on the E-P2) |
| [14-lut-editor.md](common/14-lut-editor.md) | Look editor and `.cube` / XMP conversion |
| [20-risks.md](common/20-risks.md) | Risks |
| [21-fallback.md](common/21-fallback.md) | Film looks without a firmware mod |
| [22-editor-curve.md](common/22-editor-curve.md) | Highlight and Shadow, and toning, in the look editor and the card: built Dec 20, passed camera test 64 |

Olympus PEN E-P2 (`ep2/`):

| File | What it holds |
|---|---|
| [01-firmware-and-cpu.md](ep2/01-firmware-and-cpu.md) | Firmware image, container format, CPU (MN10300), run address, Ghidra setup, E-PL3 reference image |
| [02-card-updater.md](ep2/02-card-updater.md) | Card updater read in the disassembly; fovea packer round trip |
| [04-camera-tests.md](ep2/04-camera-tests.md) | Results of the camera tests (the only place for results) |
| [05-next-steps.md](ep2/05-next-steps.md) | Open work |
| [06-port-notes.md](ep2/06-port-notes.md) | E-P2 loader port: firmware functions, tasks, files, stub area |
| [07-lessons.md](ep2/07-lessons.md) | Failed tests, dead ends, renames and the old commits the notes name |
| [10-phase0-feasibility.md](ep2/10-phase0-feasibility.md) | Phase 0: feasibility check (passed) |
| [11-phase1-loader.md](ep2/11-phase1-loader.md) | Phase 1: loader port (decision point met) |
| [12-phase2-film-simulation.md](ep2/12-phase2-film-simulation.md) | Phase 2: film simulation |
| [13-phase3-shooting-aids.md](ep2/13-phase3-shooting-aids.md) | Phase 3: shooting aids |
| [15-in-camera-editor.md](ep2/15-in-camera-editor.md) | Editing looks on the camera: how it works and what is open |
| [16-card-looks.md](ep2/16-card-looks.md) | Your own looks from a file on the card |
| [17-look-tag.md](ep2/17-look-tag.md) | The current look always on the shooting screen: how it works |
| [18-look-in-exif.md](ep2/18-look-in-exif.md) | The look's name in each photo's EXIF: how it works |
| [19-toning.md](ep2/19-toning.md) | Split toning: built and flashed (tests 57, 58, 62) |
| [20-done.md](ep2/20-done.md) | Done, decided and shelved items, moved out of the open work |
| [21-looks-by-picture-mode.md](ep2/21-looks-by-picture-mode.md) | Looks in the Picture Mode menu, one for each mode, and no strength: how it works; flashed (test 96) |

Records of finished or dropped work, kept for reference:

| File | What it holds |
|---|---|
| [23-remove-fovea-names.md](common/23-remove-fovea-names.md) | Removing the fovea name from code and config naming: done (camera test 63) |
| [artlooks/README.md](ep2/artlooks/README.md) | Film looks in place of the Art Filters, by tables only: worked, removed Dec 13 |
| [artlooks/pasm-route-a.md](ep2/artlooks/pasm-route-a.md) | The same looks in P/A/S/M through the Picture Mode: a static map, never built |
| [menurow/README.md](ep2/menurow/README.md) | The first FILM LOOK row, in Custom Menu A (later in Shooting Menu 1, then on the Picture Mode pages) |

Olympus XZ-1 (`xz1/`): [README.md](xz1/README.md), [05-next-steps.md](xz1/05-next-steps.md) (open work), [15-done.md](xz1/15-done.md) (done work), tests [01](xz1/01-stock-reflash-test.md), [02](xz1/02-loader-hello-test.md) and [03](xz1/03-memory-and-colour-test.md) (memory and colour, both passed), [04](xz1/04-first-look-test.md) (first film looks, passed), [05](xz1/05-flash-looks-test.md) (flash them, passed), [06](xz1/06-highlight-shadow-test.md) (Highlight and Shadow, flashed, passed), [07](xz1/07-toning-test.md) (toning, flashed, passed), [08](xz1/08-grain-room-test.md) (room for grain, passed), [09](xz1/09-grain-test.md) (grain in colour photos, passed), [10](xz1/10-grain-looks-test.md) (the looks with grain, flashed, passed), [11](xz1/11-menu-map.md) (the menu and the buttons, static), [12](xz1/12-menu-rows-test.md) (Film Look and Grain in the menu, from the card, passed), [13](xz1/13-kept-choices-test.md) (the choices kept over power-off, flashed, passed), [14](xz1/14-grey-grain-test.md) (Grain grey without a look, flashed, passed).

Panasonic Lumix GF1 (`gf1/`): [README.md](gf1/README.md) (findings), [19-how-to.md](gf1/19-how-to.md) (the tools in detail), [05-next-steps.md](gf1/05-next-steps.md) (open work), [18-done.md](gf1/18-done.md) (done work, settled facts, tools), [10-recovery.md](gf1/10-recovery.md), [11-grain.md](gf1/11-grain.md), [12-warmth.md](gf1/12-warmth.md), [13-toning.md](gf1/13-toning.md), [14-cross-check.md](gf1/14-cross-check.md), [17-language.md](gf1/17-language.md) (menu languages on a Japanese camera, read only), [20-min-shutter.md](gf1/20-min-shutter.md) (a minimum shutter speed for ISO AUTO, in the camera's menu: on the camera), [21-raw-read-back.md](gf1/21-raw-read-back.md) (can it read an RW2 back: over USB yes, to develop it no; read only), [22-flash-power.md](gf1/22-flash-power.md) (how the flash is metered; its power set by hand in the quick menu: on the camera), [15-video.md](gf1/15-video.md) (movies: manual exposure, on the camera; open gate, tried and dropped; 1080p, a plan), [16-card-looks.md](gf1/16-card-looks.md) (looks picked with the rear dial, and their names on the screen: on the camera; reading the card: not yet).

## Dated history

Each note says what it covers, not when it was last changed. Dated results of every camera test:

- E-P2: [ep2/04-camera-tests.md](ep2/04-camera-tests.md); failures, dead ends and renames are in [ep2/07-lessons.md](ep2/07-lessons.md).
- XZ-1: the test notes in `xz1/`, listed above.
- GF1: [gf1/18-done.md](gf1/18-done.md).

For the rest, use `git log`. The history before Dec 21, 2026 was squashed into the first commit; the lessons file says what each named commit was.

## What is not here

The helper scripts that sat beside `ep2/artlooks/` and `ep2/menurow/` (Python and a JSON draft) are not included: they
import the upstream `fovea` package from a sibling checkout and use paths of the author's machine. The notes in those
folders describe what they did. Stock firmware images and the author's research folders (`research/`, `flashtest/`,
`tools/`) are not in this repository either.
