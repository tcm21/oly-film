# XZ-1: next steps (open items only)

Dec 22, 2026. Findings: [README.md](README.md). Camera tests: [01](01-stock-reflash-test.md), [02](02-loader-hello-test.md).

**Where it stands:** the loader and the `hello` plugin are on the camera (test 2). They load from flash, wait for the card and write a log.
There are no hooks yet, so nothing changes a picture.

**Goal of the first stage:** one film look in the JPEG and in live view, chosen in a card file. Menu, on-screen name and grain come later.

Order: 1, then 3 and 4 (PC work), then 5. Item 2 can be done at any time. Every flash needs the author's go-ahead. A plugin run from the card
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

## 3. Find the image functions (PC only)

A first search by byte pattern (`tools/xmatch.py`, Dec 22) went better than expected. **Leads, not findings:** only the exact ones are likely
to be right as they stand, and each needs its callers, register list and frame read in `xz1_mn103` (`tools/xz1/ghm.sh`).

| What | E-P2 | XZ-1 | Match |
|---|---|---|---|
| Start an image pass (`img_exec`) | 0x6F1EDDC0 | 0x6ED36527 | exact |
| 3x3 matrix multiply | 0x6F1FF366 | 0x6ED43B8E | exact |
| Matrix normaliser (rows sum to 1.0) | 0x6F1FF5C5 | 0x6ED43DED | exact |
| Write the matrix to the image processor | 0x6F1F4D97 | 0x6ED380F8 | exact |
| Build the matrix | 0x6F1FEFF7 | about 0x6ED43810 | strong |
| Tone setup | 0x6F1FEED5 | about 0x6ED436A0 | fair |
| Upload the tone curve (`img_curve_upload`) | 0x6F1F5B0F | about 0x6ED38E80 | strong |
| Build the curve, stills and modes 8/9 | 0x6F1FD3A7, 0x6F1FE82F | about 0x6ED40610 and 0x6ED42E80 (which is which is open) | weak |
| Noise filter setup (`nr_build`, grain) | 0x6F1FD4C2 | about 0x6ED40750 or 0x6ED42FB0 | weak |
| Write the EXIF (`exif_serialize`) | 0x6F59364C | about 0x6F07FF20 | strong |
| Read a camera setting (`camera_info_get`) | 0x6F373A3A | not found | |
| Send a button event (`queue_send`) | 0x6F190232 | about 0x6EC90230 | fair |

- [ ] Confirm the first eight rows, and where the matrix, curve and sharpening sit in the block the builder fills (E-P2: matrix +0x38 to +0x49).
- [ ] Which image modes the XZ-1 uses for live view, stills, movies and RAW Data Edit.
- [ ] Is the hook site in RAM or flash when our plugin starts, and does any code jump into its first bytes? (The E-P2 table in
      `cameras/ep2/arch/firmware.toml` shows what to record.)
- [ ] An instruction-form table for the XZ-1, as `cameras/ep2/arch/insn-forms.tsv`.

## 4. The camera's own colour (PC and photos)

The XZ-1 has another sensor (10 MP CCD), so its stock matrices and curves are not the E-P2's.

- [ ] Read-only probe plugin, from the card (camera test 4): log the matrix, curve address, sharpening and mode of each pass. Shoot each Picture Mode,
      a few ISO values and white balances, and one Art Filter.
- [ ] Compare the logged stock matrix with the E-P2's. The 26 looks multiply the camera's own matrix, so they may carry over; the photos decide.
- [ ] A camera model for the preview (`looklab/camera.py` knows only the E-P2), from RAW plus JPEG pairs.

## 5. First film look on the camera

- [ ] `cameras/xz1/arch/hooks.c` and the hook entries in `firmware.toml`, with simulator tests.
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

- [ ] `olyfw check` stops on an XZ-1 image: it walks the E-P2's menu rows. Make the loader, plugin and "only these bytes differ" part work for any camera.
- [ ] `tools/mkflashtest.py` is for the E-P2 only (paths, file names, text). Give it `--camera`.
- [ ] `olyfw --camera xz1 build` writes the E-P2's `FILMFX.CFG` beside the image. `hello` ignores it; leave it off the card.
- [ ] The simulator runtime tests link the E-P2's `file.c` only. The request-size bug fixed on Dec 22 would have shown with an XZ-1 one whose
      mock writes what the XZ-1 firmware writes.
