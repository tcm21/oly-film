# XZ-1 camera test 5: the first film looks

Written Dec 23, 2026, **not run**. `plugin/xzlook` from the card as `FILMDEV.BIN`; nothing is flashed. Steps: `flashtest/xz1/5-first-look/README.txt`.
sha256 `43721715b04fc6f839214503cbca083f9f084449ddf21c3d7ed62dce921efe44`, 8,200 bytes.

**The picture mode picks the look**, as the XZ-1 has no menu row for it yet: Vivid is Teal Orange (easy to see), Flat is Portra 400, Portrait is Tri-X.
Natural stays stock, so a stock photo is one step away. Monotone, art filters and scene modes are never touched. `FILMFX.CFG` sets other looks
(`xzlook.vivid`, `.natural`, `.flat`, `.portrait`).

## How it works

- Around the two curve block builders, as `filmlook`: the look's matrix on top of the camera's own; its contrast, sharpness and saturation; its warmth on the
  red and blue gains.
- **The build sees Natural, gradation Normal**, whatever mode picked the look. In the builder and what it calls, the tone curve, the 6-colour stage, the saturation and
  the sharpening all read the picture mode from one byte of the work block (+0xC5). It goes back after the build.
- **Gains:** IMG_PARAM +0x26 (R) and +0x2C (B), from the firmware's own print of the fields (0x6EE10FF6). The E-P2's +0x22 and +0x28 moved by 4, not by 12:
  +0x2E to +0x34 are the black levels (`usObr`..). `colourprobe` recorded those and called them white balance; `decode.py` now says black levels.
- **Not in it:** Highlight and Shadow, toning, grain, the look's name. So Cinestill, ReggiePortra, ReggieSuperia, Vision250D, Ektachrome, Kodachrome and Velvia
  are not complete.
- **Card writes:** none without `xzlook.log=on`. With it, one log 60 s after the last still. With the log on, no movies.

## Checked on the PC

`tests/test_xzlook.py`, in the simulator with the XZ-1's addresses, register lists and frames: which look each mode gets, for stills and live view; what the camera's
builder is given; that the work block and the gains are back afterwards; art, scene and unknown modes, a bad setting, odd and too large matrices left stock; the
matrices of all 26 looks on both stock matrices of test 4 equal to the editor's model.

## What the test answers

- Do live view and the JPEG show the same look, and do the looks read right on this sensor?
- Which `ucExpose` the modes A and M have. The plugin takes 8 and up for scene modes (P is 3); if A or M show no look, that is why.
- Does RAW Data Edit take the look of the picture mode set at the time? Then photo 1 gives a stock and a look JPEG from one RAW file.
- Are the purple shadows at ISO 1600 there without a plugin?
