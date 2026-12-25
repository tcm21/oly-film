# XZ-1 camera test 5: the first film looks

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Written and run Dec 23, 2026: **passed**. `plugin/xzlook` from the card as `FILMDEV.BIN`; nothing is flashed. Steps: `flashtest/xz1/5-first-look/README.txt`.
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

## Result (Dec 23)

Log and photos: `flashtest/xz1/5-first-look/result/` (PC230132 to PC230145). Hooks 0/0, all five settings lines read, slowest own code 1.1 ms, nothing refused
(rows, range, pointer all 0). An indoor scene in dim light, without skin and with few strong colours.

- **The looks are in the JPEG.** `python ../tools/xz1/look_check.py` predicts each one from the stock photo 1, with the editor's model and the XZ-1's own curves and
  Sunny matrix. Mean difference (Oklab x 100), model against photo, beside the stock photo against it:

  | Photo | Look | Model | Stock |
  |---|---|---|---|
  | 142, RAW Data Edit of photo 1 | Portra 400 | 0.26 | 1.00 |
  | 143, RAW Data Edit of photo 1 | Teal Orange | 0.38 | 1.28 |
  | 134 | Portra 400 | 0.38 | 1.00 |
  | 133 | Teal Orange | 0.59 | 1.36 |
  | 135 | Tri-X | 1.38 | 2.92 |

  Tri-X is exactly grey, but the photo is 3.7 levels of 255 darker than the model. Not explained (another shot, not the same RAW file).
- **RAW Data Edit takes the look** of the picture mode set at the time: the copies match the photos taken with the look (134, 133).
- **Modes A and M show the look** (photos 137, 138), as do ISO 1600 and Tungsten. So their `ucExpose` is below the limit of 8.
- **Natural is stock:** no look on any of its passes, and photo 5 is like photo 1 after three looks. Pop Art got no look.
- **Live view:** the look went onto every pass of Vivid, Flat and Portrait and onto none of Natural and Monotone (log). How the screen looked was not reported.
- **The purple shadows at ISO 1600 are the camera's own.** Without `FILMDEV.BIN` (PC230145) the dark parts have red 10 and blue 7 levels above green; with Portra 400
  (PC230139) 8 and 4.
- Without the plugin, Flat (PC230144) is stock again.

Not shown: skin, daylight, strong colours; movies; a long time in use.
