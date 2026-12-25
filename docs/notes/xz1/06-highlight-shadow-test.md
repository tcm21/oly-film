# XZ-1 camera test 7: Highlight and Shadow, Reggie Portra by default

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 23, 2026. **Both parts passed** (Dec 23): it is flashed. Steps: `flashtest/xz1/7-highlight-shadow/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (9,112 bytes) | `6559ef8f94ba53d3f31079261d92c96d508f6f8908ea94701f7165317a5fc10f` |
| New image `DCOLYMP/E0719999.BIN` | `c7a447072e5a30ec41fbd6af1c992c30c5d4ef79b1f719a5856ddcccbc3583e2` |
| Fallback (on the camera before, test 6) | `624605d9c7eff9b536a7f98e936f010195919377a9ecf1772a430433296df901` |

## What is new in `plugin/xzlook`

- **Highlight and Shadow** of the four looks that have them: Reggie Portra (-1, 0), Reggie Superia (-1, +0.5), CineStill (-3.5, +0.5) and Vision3 250D
  (+2.5, +3). In photos, live view, movies and RAW Data Edit. Looks without them keep the camera's own curve.
- **Portrait is Reggie Portra by default**, not Tri-X (the author's choice). `FILMFX.CFG` is no longer needed for it.
- **The log** also has the camera's curve and ours: both addresses, and the values at inputs 64, 128 and 192.

## How it works

- The code is `filmlook`'s (`plugin/filmlook/tonecurve.c`, unchanged; on the E-P2 since test 53). After the stock build, the curve at block +0xE0 goes through the look's
  Highlight and Shadow into one of four buffers, and the block points at that.
- **Nothing compounds:** the tone setup (0x6ED43690) writes +0xE0 anew in every build, for stills and live view (read in the C).
- **The upload** (0x6ED38E70) sends the curve again only when its address differs from the last one, at 0x60621DA4 (`OLY_CURVE_LOADED`; the E-P2's is
  0x6038A170). So a new curve gets a new address, and the buffer the hardware has is never written over. No new hook is needed.
- **From ISO-dependent curves too:** at higher ISO the selector (0x6ED449A3) puts its curve through another table, into RAM at 0x60873FD0. This one, and the result of
  the extra step (0x6ED4A78B), is what the look's Highlight and Shadow then start from.

## Checked on the PC

- Simulator (`tests/test_xzlook.py`), for stills and live view: Reggie Portra's and Vision3's curves are the camera's with their Highlight and Shadow, once; Portra 400,
  Natural and Monotone keep the camera's; the same curve keeps its address; eight other curves in a row never take the loaded buffer; a bad curve address is left alone.
- All four test parts pass. `olyfw --camera xz1 check`: the two loader edits and the plugin are in the image, everything else is stock.
- Not shown on the PC: that 0x60621DA4 is what the C says, and how the curves look. The log and RAW Data Edit of one photo, before and after, show both.

## Result of part A (Dec 23)

**Passed** (the author's report, the log and the photos). `flashtest/xz1/7-highlight-shadow/result/`: PC230171 to PC230185, one movie, the log.

- **Log:** hooks 0/0, five settings lines read, nothing refused (rows, range, pointer, curve pointer all 0). Every build of Vivid, Flat and Portrait had the look, stills and
  live view; Natural had none. The camera's curve was 0x6EE76986 each time. Its values at inputs 64, 128 and 192 are 269, 538, 805; ours:
  Reggie Portra 258, 511, 778, Vision3 250D 207, 532, 851, CineStill 217, 431, 706.
- **RAW Data Edit of photo 171** (`python ../tools/xz1/highlight_check.py`), mean difference to the model in Oklab x 100:

  | Copy | Look | Model | Model without Highlight and Shadow | Stock photo |
  |---|---|---|---|---|
  | 172, plugin of test 6 | Reggie Portra | 1.65 | 0.19 | 0.64 |
  | 173 | Reggie Portra | 0.19 | 1.66 | 1.52 |
  | 174 | Vision3 250D | 0.31 | 3.57 | 3.63 |
  | 175 | CineStill 800T | 0.28 | 6.54 | 6.83 |

  Reggie Portra's Highlight -1 makes copy 173 darker than 172 by 0.5, 3.6, 6.2, 7.3 and 6.4 levels of 255 (from the darkest fifth of the brightness range to the
  brightest), exactly as in the model.
- **Movie** (`tools/xz1/movie_check.py`), Portrait: 628 frames at 30 a second, all there and decode, no jump (largest step 0.75 of 255 in brightness).
- **Burst** (182 to 184) and one more photo (185): saved, with the look.
- **Slowest own code 7.0 ms** (test 5: 1.1 ms; the E-P2 2.3 ms). It is wall time, so it includes other tasks that broke in; the usual time was not measured. The movie lost no frame.
- **Not shown:** the camera's high-ISO curve in RAM. A photo at ISO 1600 (180) is fine, but the log keeps only the last pass, and that one had the usual curve.

## Result of part B (Dec 23)

**Flashed, passed** (the author's report and the photos). `flashtest/xz1/7-highlight-shadow/result/b/`: PC230186 to PC230190, no log.

- **Without a file on the card:** Vivid Teal Orange (186), Natural stock (187), Flat Portra 400 (188), Portrait Reggie Portra in colour (189), the plugin's new default. After a
  restart (190) Portrait is the same.
- **The Highlight is in the flashed looks** (`python ../tools/xz1/shot_check.py`). These are separate shots, and those from 188 on are about 10 % brighter than the Natural photo:
  Portra 400, which has no Highlight, needs the same gain. Without allowing for that, photo 189 looks closer to the model *without* Highlight. With the
  exposure fitted, median difference in Oklab x 100:

  | Photo | With Highlight | Without | Gain fitted (with) |
  |---|---|---|---|
  | 188 Portra 400 (has none) | 0.38 | | 1.09 to 1.12 |
  | 189 Reggie Portra | 0.38 | 0.66 | 1.07 to 1.11 |
  | 190 Reggie Portra | 0.46 | 0.69 | 1.07 to 1.10 |

  To compare looks, use RAW Data Edits of one photo, as in part A.

The image on the camera is now `c7a44707...`: use it as the fallback of the next flash (`flashtest/xz1/7-highlight-shadow/DCOLYMP/E0719999.BIN`).
