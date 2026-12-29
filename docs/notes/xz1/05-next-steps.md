# XZ-1: next steps (open items only)

Findings: [README.md](README.md). Camera tests: [01](01-stock-reflash-test.md), [02](02-loader-hello-test.md), [03 (both parts passed)](03-memory-and-colour-test.md), [04 (test 5, passed)](04-first-look-test.md), [05 (test 6, passed)](05-flash-looks-test.md), [06 (test 7, passed)](06-highlight-shadow-test.md), [07 (test 8, passed)](07-toning-test.md), [08 (test 9, passed)](08-grain-room-test.md), [09 (test 10, passed)](09-grain-test.md), [10 (test 11, passed)](10-grain-looks-test.md), [12 (test 12, passed)](12-menu-rows-test.md), [13 (test 13, passed)](13-kept-choices-test.md), [14 (test 14, passed)](14-grey-grain-test.md).
Done work: [15-done.md](15-done.md). Section numbers are those of the old list; missing ones have nothing open.

**Where it stands:** the image on the camera is in [the status table](../README.md#status). The loader still runs a `FILMDEV.BIN`
from the card first. Suggested next: the two gaps in the grain (item 6.5), then the look's name in EXIF (item 6.2).
The fallback of the next flash is `flashtest/xz1/14-grey-grain/DCOLYMP/E0719999.BIN`.
Every flash needs the author's go-ahead. A plugin run from the card as `FILMDEV.BIN` flashes nothing.

## 2. Recovery and the updater

- [ ] What is the byte at 0x60621518? Read who writes it. It probably says whether OK is held (test 2: a normal start had key state 0xC, which is
      an update state, and no update began).
- [ ] Not shown: recovery from an image that does not start. The update check runs before our hook, so it should work. Do not break an image on
      purpose to test it.
- [ ] A power cut while the main code is written: no known way back. Full battery for every flash.

## 3. The image functions

[README](README.md), "The image functions".

- [ ] What the extra tone curve step is for (IMG_PARAM flag 0x2, `FUN_6ed4a78b`). A look's curve replaces its result. It never ran in test 4.
- [ ] Only if a look is to be chosen with a button: which settings the ids of `camera_info_get` name, and which queue carries
      the buttons ([11](11-menu-map.md) has a likely one).

## 4. The camera's own colour

- [ ] A camera model for the preview (`looklab/camera.py` knows only the E-P2). The E-P2's model with the XZ-1's gamma, tone curves and matrix is already
      close (test 5, `tools/xz1/look_check.py`); its chroma gains are still the E-P2's, and Tri-X comes out 3.7 levels too bright. The XZ-1's tone and gamma curves are its own
      (addresses in the test 4 log).

## 5. The look plugin

- [ ] Photos in bright daylight with strong colours.
- [ ] One toning took 53 ms while photos were taken, usually 2 (test 8). The reason is not known; no effect was seen.
- [ ] Looks from `FILMFX.LKS`.

## 6. Features

In the order suggested; each is its own piece of work. The numbers are those of the old list.

1. **Menu rows:**
   - [ ] Not known: whether the camera's own Reset clears the film looks too.

2. [ ] **The look's name in EXIF.** `exif_serialize` has a strong lead.

3. [ ] **The look's name on the screen.** The menu's layer, its palette and the picture formats are known ([11](11-menu-map.md), "How a screen is drawn"). Not known: what the shooting screen uses, and when it is drawn again.

4. [ ] **Choosing a look on RAW Data Edit.** It takes the look of the picture mode set at the time (test 5).

5. **Grain** (details in [10](10-grain-looks-test.md); a changed plugin has to run from the card again):
   - [ ] RAW + JPEG taken fast: the second, sometimes the third photo has no grain. Let `gr_take_frames` borrow raw frames 5 to 8 too, after 1 to 4 (`GR_FRAMES_OURS`).
   - [ ] In a sequence, a photo without grain after one with it is compressed too hard (it takes over the quality number): let it measure first (mode 1, +0x8E = 3).
   - [ ] Not known whether other sizes and ISO above 800 get the noise filter grain or none.

## 7. Tools

- [ ] The simulator runtime tests link the E-P2's `file.c` only. The request-size bug fixed on Dec 22 would have shown with an XZ-1 one whose
      mock writes what the XZ-1 firmware writes.
