# XZ-1: next steps (open items only)

Dec 23, 2026. Findings: [README.md](README.md). Camera tests: [01](01-stock-reflash-test.md), [02](02-loader-hello-test.md), [03 (both parts passed)](03-memory-and-colour-test.md), [04 (test 5, passed)](04-first-look-test.md), [05 (test 6, part A passed)](05-flash-looks-test.md).

**Where it stands:** the loader and the `hello` plugin are on the camera (test 2). They load from flash, wait for the card and write a log.
The plugin's memory stayed untouched
in test 3, and the loader runs `FILMDEV.BIN` from the card. The hooks work on the camera
(test 4). The first looks work from the card (test 5): the JPEG matches the editor's model, RAW Data Edit takes them too.

**Goal of the first stage:** one film look in the JPEG and in live view, chosen in a card file. Menu, on-screen name and grain come later.

**Next: part B of test 6** ([05](05-flash-looks-test.md), `flashtest/xz1/6-flash-looks/`): flash `xzlook` in place of `hello`. Part A, from the card with movies, passed. 1 and 3 are done. Item 2 can be done at any time. Every flash needs the author's go-ahead. A plugin run from the card
as `FILMDEV.BIN` flashes nothing.

## 1. Memory check (camera test 3, passed Dec 23)

Is the plugin's memory, 0x6F4C0000 to 0x6F4FE000, and the loader's stack above it (to 0x6F502000) left alone while the camera is used?
Everything below depends on it.

- [x] The plugin is `plugin/memcheck`, with simulator tests (Dec 23).
- [x] Run: 369 checks in 390 s, nothing changed; the loader takes `FILMDEV.BIN` ([03](03-memory-and-colour-test.md), part A).

## 2. Recovery and the updater

- [ ] What is the byte at 0x60621518? Read who writes it. It probably says whether OK is held (test 2: a normal start had key state 0xC, which is
      an update state, and no update began).
- [ ] Not shown: recovery from an image that does not start. The update check runs before our hook, so it should work. Do not break an image on
      purpose to test it.
- [ ] A power cut while the main code is written: no known way back. Full battery for every flash.

## 3. The image functions (done on the PC, Dec 22)

Found and compared with the E-P2's: [README](README.md), "The image functions". The hook points for the matrix, tone curve and sharpening are in
`cameras/xz1/arch/firmware.toml`, in RAM, with bytes that can be moved. Left open:

- [x] RAW Data Edit (MENU, Playback Menu, Edit, Sel. Image) uses the still builder, modes 1, 0 and 4 (test 4). It was not used in the memory check.
- [ ] What the extra tone curve step is for (IMG_PARAM flag 0x2, `FUN_6ed4a78b`). A look's curve replaces its result. It never ran in test 4.
- [ ] Which settings the ids of `camera_info_get` name, and which queue carries the buttons (for choosing a look on the camera).

## 4. The camera's own colour (PC and photos)

The XZ-1 has another sensor (10 MP CCD), so its stock matrices and curves are not the E-P2's.

- [x] The read-only probe is `plugin/colourprobe`, with simulator tests and `decode.py` for its log (Dec 23).
- [x] Run (Dec 23): hooks in place, all 15 photos and one RAW Data Edit in the log ([03](03-memory-and-colour-test.md), part B).
- [x] The test's photos are as they should be, and the RAW Data Edit has the same pixels as the camera's JPEG.
- [x] The purple shadows at ISO 1600 are the camera's own (test 5, a photo without the plugin).
- [x] Stock matrix against the E-P2's: much stronger (265 on the diagonal, not 166), and it follows the white balance. All looks stay below `filmlook`'s limit
      (largest entry 371 of 512). Three looks match the model on this sensor (test 5).
- [ ] A camera model for the preview (`looklab/camera.py` knows only the E-P2). The E-P2's model with the XZ-1's gamma, tone curves and matrix is already
      close (test 5, `tools/xz1/look_check.py`); its chroma gains are still the E-P2's, and Tri-X comes out 3.7 levels too bright. The XZ-1's tone and gamma curves are its own
      (addresses in the test 4 log).

## 5. First film look on the camera

- [x] `cameras/xz1/arch/hooks.c`: the E-P2's code (Dec 23). Works on the camera (test 4).
- [x] The plugin is `plugin/xzlook`, a small one of its own with simulator tests (Dec 23). `filmlook` is left alone: it is the E-P2's flashed plugin and needs parts
      the XZ-1 lacks. The picture mode picks the look; `FILMFX.CFG` says which.
- [x] Run it: camera test 5, passed (Dec 23), [04](04-first-look-test.md).
- [x] Skin by a window, movies, burst, flash, sleep (test 6, part A).
- [ ] Photos in bright daylight with strong colours.
- [ ] Highlight and Shadow, and toning, for the seven looks that need them. For toning the upload hook and the three tables are open on the XZ-1.
- [ ] Looks from `FILMFX.LKS`.
- [x] The image is built, checked and laid out with its fallback (Dec 23).
- [ ] Flash it: camera test 6. After it passes, put its hashes in `cameras/xz1/camera.toml`.

## 6. Later, once a look works

In the order suggested; each is its own piece of work.

1. **Choosing a look on the camera.** The E-P2's rows sit in its Shooting Menu and use its Fn button. The XZ-1's menu tables are not found, and a
   search of its English menu text found no "Fn" or "Function", so the way to choose is open: menu rows, or another button.
2. **The look's name in EXIF.** `exif_serialize` has a strong lead.
3. **The look's name on the screen.** Needs the display layers and their pixel format.
4. **Looks on RAW Data Edit.** Works: it takes the look of the picture mode set at the time (test 5). Choosing one there is open.
5. **Grain.** The E-P2's way weakens the noise filter. The search found no "Noise Filter" text in the XZ-1's menu, so it may have no such setting.
6. **Highlight and Shadow, toning.** They need the curve upload and the three channel tables.

## 7. Tools

- `hello` built today is 3,100 bytes (`307baf91...`), not test 2's 3,076: the shared runtime changed in `d030ded`. The camera has test 2's image, so `[known.*]` stays, and `build` (now
  `xzlook`) says "differs" until test 6 has passed.

- [x] `olyfw check` works for the XZ-1: loader, plugin, all else stock (Dec 23).
- [x] `tools/mkflashtest.py --camera xz1` (Dec 23).
- [x] `olyfw --camera xz1 build` writes to `out/xz1/`, with the XZ-1's own `cameras/xz1/FILMFX.CFG` (Dec 23).
- [ ] The simulator runtime tests link the E-P2's `file.c` only. The request-size bug fixed on Dec 22 would have shown with an XZ-1 one whose
      mock writes what the XZ-1 firmware writes.
