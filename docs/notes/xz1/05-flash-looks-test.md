# XZ-1 camera test 6: flash the first film looks

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 23, 2026. **Both parts passed** (Dec 23): the looks are flashed. Steps: `flashtest/xz1/6-flash-looks/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (8,200 bytes) | `43721715b04fc6f839214503cbca083f9f084449ddf21c3d7ed62dce921efe44`, the file that passed test 5 |
| New image `DCOLYMP/E0719999.BIN` | `624605d9c7eff9b536a7f98e936f010195919377a9ecf1772a430433296df901` |
| Fallback (on the camera before, test 2) | `77705ccc97f7575659b604b96ad686d0fd2fc754f5f65b9d0ee1e7e8a08c3389` |

- **Checked on the PC:** `olyfw --camera xz1 check` passes: the two loader edits and the plugin are in the image, everything else is stock. Against the image of
  test 2 only the plugin's bytes differ (0x6F4C0008 to 0x6F4C2007), so the loader is the one that ran in tests 2 to 5.
- **Looks:** Vivid Teal Orange, Natural stock, Flat Portra 400. Portrait is Reggie Portra by `FILMFX.CFG` (`cameras/xz1/FILMFX.CFG`, the author's choice);
  without the file it is Tri-X, the plugin's default. Reggie Portra is not complete: its Highlight -1 is missing. No plugin change, so test 5 still stands for it.
- **Part A is there for what test 5 left out:** movies (the log was on, so none were allowed), a burst, flash, scene modes, sleep and wake, daylight and skin.
- **Part B:** the looks without a file on the card, after a restart, and with the settings file. The loader waits for a card, so without one there are no looks.

## Result of part A (Dec 23)

The author reports it passed. Photos and movies: `flashtest/xz1/6-flash-looks/result/` (PC230146 to PC230159). The log was off, so there is none.

- **Movies:** Flat and Natural, 20.4 s each, 1280 x 720 at 30 fps. All 612 and 611 frames are there and decode, with no jump in brightness or colour. The look is
  in the movie: the brown leather is orange in Flat, red-brown in Natural.
- **Burst** (3 photos, ISO 1600), **flash** and a photo **after sleep** (PC230159): saved, with the look.
- **Scene mode and iAUTO** (PC230152, 153): no look seen, as intended. PC230152 reads Vivid in its EXIF and does not have Teal Orange's colours.
- **Skin by a window** (a hand in shade against the light), median of one patch. The model starts from the Natural photo, with its exposure matched, as each photo had its own:

  | Photo | Look | Hue, photo | Hue, model | Chroma, photo | Chroma, model |
  |---|---|---|---|---|---|
  | 155 | Natural | 28 | | 0.041 | |
  | 154 | Teal Orange | 45 | 42 | 0.044 | 0.057 |
  | 156 | Portra 400 | 44 | 43 | 0.034 | 0.037 |
  | 157 | Reggie Portra | 26 | 29 | 0.033 | 0.039 |

  The hues agree within 3 degrees. The photos have less chroma than the model; the hand moved and the patch is dark, so this is not a finding yet.
- Not shown: bright, direct daylight and strong colours.

## Result of part B (Dec 23)

Flashed; the author saw nothing wrong. Photos: `flashtest/xz1/6-flash-looks/result/b/` (PC230165 to PC230170).

- **Without a file on the card:** Vivid Teal Orange, Natural stock, Flat Portra 400, Portrait Tri-X (exactly grey), all four by the plugin's defaults.
- **After a restart** (PC230169): Flat is still Portra 400.
- **With `FILMFX.CFG`** (PC230170): Portrait is Reggie Portra, in colour, so the flashed plugin reads the settings.

The image on the camera is now `624605d9...`: use it as the fallback of the next flash (`flashtest/xz1/6-flash-looks/DCOLYMP/E0719999.BIN`).
