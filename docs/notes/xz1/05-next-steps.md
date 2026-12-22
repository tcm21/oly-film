# XZ-1: next steps (open items only)

Dec 22, 2026. Findings: [README.md](README.md). Camera tests: [01](01-stock-reflash-test.md), [02](02-loader-hello-test.md).

**Where it stands:** the loader and the `hello` plugin are on the camera (test 2). They load from flash, wait for the card and write a log.
There are no hooks yet, so nothing changes a picture.

**Goal of the first stage:** one film look in the JPEG and in live view, chosen in a card file. Menu, on-screen name and grain come later.

Order: 1 and the probe of 4 (written together, run in one session), then 5. 3 is done. Item 2 can be done at any time. Every flash needs the author's go-ahead. A plugin run from the card
as `FILMDEV.BIN` flashes nothing.

## 1. Memory check (camera test 3, from the card)

Is the plugin's memory, 0x6F4C0000 to 0x6F4FE000, and the loader's stack above it (to 0x6F502000) left alone while the camera is used?
Everything below depends on it.

- [ ] Write the plugin: fill the free part of the area with a pattern, check it about once a second, log the count and any changed address. On the
      E-P2 this was `testpayload` (tests 2 and 3, [ep2-port](../../ep2-port.md), "Second camera test"); it is not in `plugin/` any more.
- [ ] Simulator test: a changed word is found and logged.
- [ ] Run it as `FILMDEV.BIN` with sleep off: stills, a burst, a movie, playback, zoom, menus, an Art Filter, RAW Data Edit. HDMI if there is a cable.
- Passed when no word changed over at least 240 checks. This also shows that the loader takes `FILMDEV.BIN` (not tried on the XZ-1).
- If a word changed: its address says what to avoid. The blank run goes on to 0x6F663000, so there is room to move.

## 2. Recovery and the updater

- [ ] What is the byte at 0x60621518? Read who writes it. It probably says whether OK is held (test 2: a normal start had key state 0xC, which is
      an update state, and no update began).
- [ ] Not shown: recovery from an image that does not start. The update check runs before our hook, so it should work. Do not break an image on
      purpose to test it.
- [ ] A power cut while the main code is written: no known way back. Full battery for every flash.

## 3. The image functions (done on the PC, Dec 22)

Found and compared with the E-P2's: [README](README.md), "The image functions". The hook points for the matrix, tone curve and sharpening are in
`cameras/xz1/arch/firmware.toml`, in RAM, with bytes that can be moved. Left open:

- [ ] Whether RAW Data Edit uses the same builders, and in which mode.
- [ ] What the extra tone curve step is for (IMG_PARAM flag 0x2, `FUN_6ed4a78b`). A look's curve replaces its result.
- [ ] Which settings the ids of `camera_info_get` name, and which queue carries the buttons (for choosing a look on the camera).

## 4. The camera's own colour (PC and photos)

The XZ-1 has another sensor (10 MP CCD), so its stock matrices and curves are not the E-P2's.

- [ ] Read-only probe plugin, from the card (camera test 4): log the matrix, curve address, sharpening and mode of each pass. Shoot each Picture Mode,
      a few ISO values and white balances, and one Art Filter. It needs `cameras/xz1/arch/hooks.c` first (5).
- [ ] Compare the logged stock matrix with the E-P2's. The 26 looks multiply the camera's own matrix, so they may carry over; the photos decide.
- [ ] A camera model for the preview (`looklab/camera.py` knows only the E-P2), from RAW plus JPEG pairs.

## 5. First film look on the camera

- [ ] `cameras/xz1/arch/hooks.c`, with simulator tests (the hook entries in `firmware.toml` are there). The cache
      control register is the E-P2's (0x8070, the same driver code), so the E-P2's file should do. `filmlook` reads the work block at the E-P2's offsets; the XZ-1's differ (README).
- [ ] Camera test 5, from the card: one obvious look, to see that live view and the JPEG change together. Then Portra 400 against a stock pair.
- [ ] `filmlook` split so that the colour part builds without the parts the XZ-1 lacks (menu rows, Fn, panel, on-screen name, grain, EXIF).
- [ ] The look chosen in `FILMFX.CFG`; the looks from `FILMFX.LKS`.
- [ ] Flash it only after the card test passes.

## 6. Later, once a look works

In the order suggested; each is its own piece of work.

1. **Choosing a look on the camera.** The E-P2's rows sit in its Shooting Menu and use its Fn button. The XZ-1's menu tables are not found, and a
   search of its English menu text found no "Fn" or "Function", so the way to choose is open: menu rows, or another button.
2. **The look's name in EXIF.** `exif_serialize` has a strong lead.
3. **The look's name on the screen.** Needs the display layers and their pixel format.
4. **Looks on RAW Data Edit.** The menu text exists on the XZ-1.
5. **Grain.** The E-P2's way weakens the noise filter. The search found no "Noise Filter" text in the XZ-1's menu, so it may have no such setting.
6. **Highlight and Shadow, toning.** They need the curve upload and the three channel tables.

## 7. Tools

- `hello` built today is 3,100 bytes (`307baf91...`), not test 2's 3,076: the shared runtime changed in `d030ded`. So `build` says "differs". Nothing
  to flash: the camera keeps test 2's image, and `[known.*]` stays.

- [ ] `olyfw check` stops on an XZ-1 image: it walks the E-P2's menu rows. Make the loader, plugin and "only these bytes differ" part work for any camera.
- [ ] `tools/mkflashtest.py` is for the E-P2 only (paths, file names, text). Give it `--camera`.
- [ ] `olyfw --camera xz1 build` writes the E-P2's `FILMFX.CFG` beside the image. `hello` ignores it; leave it off the card.
- [ ] The simulator runtime tests link the E-P2's `file.c` only. The request-size bug fixed on Dec 22 would have shown with an XZ-1 one whose
      mock writes what the XZ-1 firmware writes.
