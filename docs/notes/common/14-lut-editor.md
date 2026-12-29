# Look editor and .cube / XMP conversion

Added Dec 13, 2026. A computer tool to make and change looks, and to move them to and from `.cube` and Lightroom
`.xmp`. Built: look files (Dec 14), `.cube` and Lightroom profile export, fitting, and the editor. How to use them: [docs/looks.md](../../looks.md).

## The limit that shapes it

No 3D LUT stage is known on the E-P2. A look is built from what the image pipeline has, so a `.cube` cannot be copied
to the camera, only approximated.

| Camera control | State |
|---|---|
| Colour matrix (L × the camera's) | Used by filmlook, passed on the camera (test 8) |
| Sharpness, contrast, saturation (picture mode -2..+2) | Sharpness and contrast passed (test 10); saturation is Cb/Cr gains in the colour unit, x0.80 0.90 1.00 1.10 1.20 for -2..+2 (tables read Dec 16; +1 was measured as 1.09). The model has 0 and +1 only |
| Tone curve, 256 entries (curve block +0xE0) | filmlook sets a look's Highlight and Shadow (tests 53, 56). The editor, `.cube` and `.xmp` carry it since Dec 20; from the card since camera test 64 ([22](22-editor-curve.md)) |
| R, G and B curves (0x9B610400 / 0800 / 0C00) | Static only; the camera uses them for Cross Process |
| White balance shift | A look's `warmth` scales the red and blue gains (tests 40 to 43); the recipe's own `wb_shift` is only stored |

The camera also has a 6-colour saturation and hue stage. It runs in the colour unit for every Picture Mode, not only
for Art Filters (static, Dec 16: below).

### The 6-colour stage (static, Dec 16; nothing tried on the camera)

- **Where:** in the same curve block as the matrix (+0x38). Saturation is 6 x s16 at block +0x88, hue at
  +0x94 (their registers were not traced). Order R, Y, B, G, C, M; the E-P1 card format gives -128..127, with -128 on all six saturations
  used for monochrome ([pen-ep-mods](https://github.com/Ilia/pen-ep-mods/blob/main/docs/look-files.md)).
- **Who writes it:** `FUN_6f1ff91f` (saturation, called from `FUN_6f1feed5`) and `FUN_6f1ff97f` (hue, from
  `FUN_6f1fd3a7`). Picture Mode pointers are at RAM 0x6038ACF4 / 0x6038ADB4 (flash 0x6F36A614 / 0x6F36A6D4),
  Art Filter ones 0x28 further on. Which is which follows
  ep1-film-mod's names: its saturation table (0x6F3102A4) is in the +0x88 array. Index: ctrl-local +0x25 (mode), +0x24 (one of two sets), +0x1B (art filter).
- **Picture Mode values are not zero.** Index 1, taken to be Natural: saturation 8 4 -5 -8 1 0, hue 0 0 6 -1 -5 -5.
  A look must start from the shot's own values.
- **A hook can set it** where filmlook already writes the matrix. Saturation is rewritten only when the mode changes,
  so a look would have to put the stock values back itself. The modes 8/9 builder (live view) was not read for this.
- **Unknown:** units, the hue direction, whether it changes brightness, and where it acts relative to the matrix
  and curves.

`film_looks.h` also holds tint, highlight/shadow curves, Color Chrome, toning and fitted maps from fovea. filmlook
reads only the matrix and the tone fields, so on the E-P2 the four fitted looks (Rose Matte, Coral Haze, Nineties,
Cold Static) get the matrix and tone fields only.

## Design

- **The editor edits camera controls**, not a free 3D LUT, so it cannot make a look the camera cannot show.
- **What a look's cube maps:** a stock E-P2 JPEG (P / Natural, sRGB) to the look's JPEG, the chain `lr_fit.py`
  inverts. Applied to a RAW developed elsewhere (the [fallback](21-fallback.md)) it assumes a neutral develop, so
  the result will differ somewhat.
- **What a matrix cannot reach:** L's rows sum to 1, so it leaves greys alone. A LUT that warms, cools or tones
  greys (many film LUTs) keeps that error until the R, G, B curves or the white balance shift work (step 7). The fit
  reports the grey-axis error on its own, so a high total is explained.
- **Look → `.cube` / `.xmp`:** run a model of the camera over the LUT grid (17, 33 or 65). The error is the model's
  error, so it needs checking against camera JPEGs.
- **`.cube` → look:** fit the controls to the LUT and report the error (Oklab ΔE mean and 90th percentile). No
  before/after photos are needed.
- **`.xmp` → look:** two different files share the extension.
  - A profile with `crs:RGBTable` holds a real table: decode it to a cube, then fit.
  - A slider preset (Exposure2012, ToneCurvePV2012, HSL and so on) has no exact decode outside Adobe's software. Best:
    export before/after pairs from Lightroom and fit them, as fovea's `lr_fit.py` does. Otherwise, an approximate
    slider model, labelled as approximate.
- **Where:** a new `ep2look/` package in `ep2-film/`, command line first (`ep2look convert`, `fit`, `preview`). Then
  a local browser page on top: sliders and curves, a sample photo before and after, import and export.

## Steps

1. ~~**Look file.**~~ Done Dec 14 (`ep2-film` `1ef1bfa`). `looks/<id>.json` holds the values the camera gets (the
   fields are described in `ep2look/looks.py`), `looks/index.json` their order, and `uv run ep2look header` writes
   `film_looks.h`. Apart from its first line the header is byte for byte the old one, and the built plugin and image are
   identical to test 36's, so no camera test is needed. Left open:
   - ~~The menu name of each look is still in `main.c`.~~ Moved into the look files (Dec 14, `ep2-film` `b8a3cc4`, identical
     bytes), so a new look is now a file and a line in `looks/index.json`.
   - The recipes the values came from (skin and foliage turns, fit targets) stay in fovea's `film_looks.py`; a look is
     now changed by its numbers.
   - The "x cam max" comments in the header use the E-PL3's camera matrix, as fovea did (step 2 has the E-P2's).
2. ~~**Camera model for the E-P2.**~~ Done Dec 15 (`ep2-film` `ff532de`): `ep2look/camera.py`, and
   `uv run ep2look check <photos> --stock <stock .BIN>`. Photos stood in for a colour chart.

   | Part | E-P2 | E-PL3 (fovea) |
   |---|---|---|
   | Gamma curve, R, G, B | curve 6 of the 56 (10 and 14 are the same, 2 nearly) | 0x6E9409B8 |
   | Contrast curve, on brightness (Y) | 37, **38**, **27**, 39, **40** for -2..+2 | 0x6E94A0EC at 0 |
   | Cb, Cr gains | 1.03, 1.11 | 1.12, 1.49 near grey |
   | Saturation +1 | both gains x 1.09 | |
   | Matrix, P / Natural (Q7) | 166 -26 -12 / -16 168 -24 / -1 -36 165 in these shots | |

   Curve n is at 0x6F305888 + 0x200 n. Bold contrast curves were fitted on the first photos; -2 (37) and +1 (39), from the
   pointer table at 0x6F36A7F8 (37, 38, 26, 39, 40), were confirmed on the second set (the camera logged 27 for contrast 0, and it fits a little better
   than 26). The matrix moves a little with white balance; an earlier log had 165 -24 -13 / -16 168 -24 / -1 -38 167.

   **Photos:** `flashtest/ep2/cameramodel/` (not in any repository), Dec 15, ISO 200, manual white balance, P / Natural.
   PC154914-916 are stock shots (hand and leaflet; the same 2 stops darker; a car park), then the same three RAWs
   developed with Gold (917-919), CineStill (920-922), Portra (923-925) and Tri-X (926-928).

   **Result**, Oklab error x100 of 16 x 16 block means, JPEG to JPEG:

   | Look | Mean | p90 | Stock against look |
   |---|---|---|---|
   | Kodak Gold | 0.17 | 0.30 | 0.82 |
   | CineStill 800T | 0.14 | 0.25 | 0.41 |
   | Portra 400 | 0.14 | 0.25 | 1.08 |
   | Tri-X 400 | 0.10 | 0.24 | 4.10 |

   G was picked by running the RAW (lens distortion matched) forwards to the stock JPEG: 0.31 and 0.35-0.38 on the
   two indoor shots, 1.9 on the car park (cause not found). The gains come from the same fit. That script was a one-off
   and is not kept.

   **Second set** (`ep2-film` `ccce1db`; `flashtest/ep2/cameramodel2/`, Dec 15: a printed calendar on a mat; PC154929 stock, then Ultramax,
   Pro 400H, Aerochrome and Gold), not used to build the model:

   | Look | Mean | p90 | Stock against look |
   |---|---|---|---|
   | Kodak Gold | 0.18 | 0.30 | 0.96 |
   | Ultramax 400 (contrast +1) | 0.16 | 0.27 | 1.62 |
   | Pro 400H (contrast -2) | 0.19 | 0.31 | 2.35 |
   | Aerochrome (contrast +1, saturation +1) | 0.41 | 0.59 | 3.03 |

   Of all the monotonic curves, 39 (the same as 28) fits Ultramax and Aerochrome best and 37 alone fits Pro 400H.
   An extra Cb / Cr factor fitted per look is 1.00 within 0.012 for the first three, and 1.08 / 1.03 for Aerochrome
   (error 0.35).

   **Saturation +1** (`ep2-film` `3652a0c`): PC154934, the PC154929 RAW developed with FILM LOOK OFF and saturation +1,
   is the stock shot with Cb and Cr x 1.09 (the same at every chroma, brightness unchanged; error 0.11 against 0.29,
   on the shot the factor was taken from). With it Aerochrome is 0.38, so most of its error has another cause (not
   found; its matrix is by far the strongest). -2, -1 and +2 were measured on the camera on Dec 21 (04, saturation steps): chroma x0.81, 0.90, 1.21 against a look with 0; `SATURATION` in `looklab/camera.py` has all five steps. The model assumes the saturation the plugin writes
   reaches the camera; Aerochrome's photo fits better with it than without (0.38 against 0.41), which is weak evidence.

   Limits:
   - On the first set, the curves were chosen on the same photos the errors are from.
   - Neither set has many strong colours, and the gains are barely pinned down (no gain at all does almost as well).
   - Sharpness, the noise filter and saturation -2, -1 and +2 are not modelled.
   - Only P / Natural, gradation Normal.
3. ~~**`.cube` read and write**, then export of the current looks.~~ Done Dec 15 (`ep2-film` `5dbfc48`):
   `ep2look/cube.py` and `uv run ep2look cube --stock <stock .BIN>`, which writes the 25 looks to `out/cubes/`
   (not committed). Own code, not colour-science, which reads all 25 files the same, table and interpolation.

   Exported cubes of the four photographed looks, applied to the stock JPEGs, against the camera's (mean Oklab x100):

   | Points | Gold | CineStill | Portra | Tri-X |
   |---|---|---|---|---|
   | 17 | 0.22 | 0.15 | 0.16 | 0.11 |
   | 33 (default) | 0.18 | 0.14 | 0.14 | 0.10 |
   | 65 | 0.17 | 0.14 | 0.14 | 0.10 |

   What the cubes are:
   - **The camera's look, not the recipe's.** The plugin applies only the matrix and the picture mode fields, so
     recipe curves, toning, Color Chrome, white balance shift and the fitted maps (Rose Matte, Coral Haze, Nineties,
     Cold Static) are not in them. These look weaker than fovea's E-PL3 versions or the Lightroom presets.
   - Every contrast setting the looks use, and saturation +1 (Aerochrome), are measured.
   - The model run with no look is up to 5 levels off at the edges of sRGB; the export takes that out, so Off is
     exactly the identity. The errors above do not change with it. Black-and-white looks skip it, so they stay grey (`26178d2`).
4. ~~**Fit from `.cube`.**~~ Done Dec 15 (`ep2-film` `7ba76f5`): `uv run ep2look fit <cube> --stock <stock .BIN>`
   (`ep2look/fit.py`). It tries contrast -2..+2 with saturation 0 and +1, fits the matrix for each in Oklab, and
   writes a look file and its cube to `out/fits/`. The composed matrix is held within 0xE8, the largest the 25
   looks reach. Saturation +1 is taken only when it is much better (error at 0.6 of the other or less).
   - All 25 looks come back from their own exported cubes with the same contrast and saturation and the same matrix
     as the camera composes it (Q7). The file's Q12 numbers can differ slightly: a cube cannot pin them down. This
     shows the fit works; it says nothing about how near the camera comes to a cube made elsewhere.
   - Made-up cubes the camera cannot show exactly (mean Oklab x100, with no change at all in brackets): warm cast
     1.8 (1.9), matte lifted blacks 1.3 (2.5), teal and orange grade 1.1 (1.2), vivid S-curve 1.2 (3.3). Casts and
     toning of greys stay almost whole: that needs step 7.
     **Dec 20, with warmth, Highlight and Shadow and toning in the fit** (`oly-film`, `out/fit_madeup.py`, not
     committed). The four cubes were rebuilt from the descriptions in the table, so their numbers differ from the
     Dec 15 ones (matte, teal and vivid especially); the "before" column is the Dec 15 fit (matrix, contrast,
     saturation) run on those same cubes:

     | Cube (33 points) | Before: matrix, contrast, saturation | After: + warmth, curve, toning | No change |
     |---|---|---|---|
     | Warm cast (+0.04 R, -0.04 B) | 1.77 (p90 2.17) | 0.33 (p90 0.58) | 1.84 |
     | Matte lifted blacks (0.92x + 0.06) | 1.27 (p90 1.95) | 0.49 (p90 0.78) | 1.67 |
     | Teal and orange (shadows teal, highlights orange) | 0.69 (p90 1.08) | 0.37 (p90 0.63) | 0.77 |
     | Vivid S-curve (S-curve, saturation x1.25) | 3.96 (p90 6.65) | 0.78 (p90 1.40) | 5.78 |

     The fitted warmth and toning are large where the cube needs them (warm cast: warmth R +260, B -254; vivid:
     toning at the ±100 bound), so a fit of a real film cube may use values a look would not. The fit is about
     ten times slower: 15 to 22 s a cube, where it took about 2 s.
   - Not tried yet: a real film `.cube`. The error is over an even grid of colours, not the colours of photos.
   - A fitted look is not added to `looks/`: that changes the plugin and needs a camera test (open decisions below).
5. **XMP import and export.** Tables done Dec 15 (`ep2-film` `43a5909`); slider presets not.
   - ~~Export:~~ `ep2look xmp` writes a look as an `RGBTable` profile (32 points, sRGB). Asked for Dec 15, to use
     the looks in Lightroom.
   - ~~Import of `RGBTable`:~~ `ep2look fit` reads a profile's table and converts its colour space. The reader was
     checked on the 485 table files of a Lightroom Classic install: all read, the text re-encodes the same.
   - **Lightroom loads our profiles (checked Dec 15, `flashtest/ep2/xmp-check`).** One shot, Kodak Gold at Amount 100,
     exported from Lightroom, against the camera's Gold JPEG of the same capture (`PC154917`; the stock JPEG PC154914
     is not in `cameramodel`), block Oklab error x100:
     | export | error mean (p90) |
     |---|---|
     | stock JPEG with the profile | 0.18 (0.33); the camera's other looks 1.3 to 4.9 |
     | RAW, Lightroom's own base profile | 1.28 (2.11) |
     | RAW, base "Camera Natural" | 1.47 (3.35) |

     The table, its axis order and the footer work. For RAW files Lightroom's own base is the nearer, so `--base`
     stays off. The red-to-blue axis check profile also behaved as expected (user, Dec 15).
   - **Edits made in Lightroom: built Dec 16** (`ep2-film` `1da10b3`: `ep2look chart`, then `ep2look fit` on the export).
     The chart holds an 18-point cube and six colours repeated at nine places; edits that depend on the place are
     refused. **Checked in Lightroom Dec 16** (`flashtest/ep2/chart-check`):
     | export | fit |
     |---|---|
     | unedited chart | no change: matrix within 2 Q12 of identity, c+0 s+0, error 0.08 |
     | "E-P2 Kodak Gold" only | Gold200: matrix within 30 Q12, c+0 s+0, error 0.16 (p90 0.28) |

     The user's own edits (Dec 16): a "classic chrome" one fits with error 2.19 (p90 3.86) against 5.40 untouched,
     so about 60% of the change is kept (`ep2-film/out/fits/ClassicChrome.json`); a "clean minimal" one was refused,
     its repeated patches differing by up to 20 levels (it uses a control that depends on the place or the picture).

     Export full size, sRGB, JPEG quality 100, no output sharpening, no watermark. Slider preset files are not read
     directly; apply one to the chart instead.
6. ~~**Editor page.**~~ Built Dec 16 (`ep2-film` `9109218`): `uv run ep2look edit`, a page served from this computer. Channel mixer,
   strength, hue turn, mono, contrast and saturation 0 / +1; the preview is the step 2 model (0.18 against the camera's
   Gold, as before), with an optional target picture. Saves to `out/edits/`. Not yet used for a look on the camera.
7. **More controls on the camera**, each with its own flash test, which lowers the fit error:
   What the user's "classic chrome" edit is missing (Dec 16, over the chart's colours): mostly brightness (mean Oklab
   x100 residual L 1.7, a 0.9, b 0.7), growing with chroma (0.6 near grey, 2.7 for strong colours) and differing by hue;
   greys are near. So a tone curve alone would not close it.
   **The 6-colour stage would help little, if it only scales and turns Cb/Cr** (an assumption; a rough fit of matrix
   plus 12 free values on a 13-point grid): error 2.27 with a matrix alone, 2.04 with saturation, 1.99 with both.
   Brightness, the largest part, stays (L 1.67 to 1.46). It could do more if it changes brightness, which only a
   camera test would show.
   1. ~~a look's own tone curve~~ built (tests 53, 56), flashed looks only; the editor and card: [22](22-editor-curve.md);
   2. the R, G, B curve stage outside Cross Process (not known to work);
   3. white balance shift (`film_looks.h` already holds each look's steps, `main_film_tint`, unused today).

Steps 1 to 6 are computer-only. A look made with them reaches the camera by rebuilding and reflashing, which needs a
new camera test.

**Dec 20 (`oly-film`):** the editor, the `.cube` and `.xmp` export and the card file now carry what a look can hold
that the camera model reads: Highlight and Shadow, toning, and warmth. A saved look keeps the fields the editor does
not edit (grain, halation, Color Chrome, white balance shift, colour maps), and the export lists grain and halation
as not in the cube. Preview, cube and card agree in the tests (host, 504 passed in WSL).

**Dec 23 (`oly-film`):** the editor's sliders have Lightroom names and signs (Temp and Tint, Shadows + brightens, Color
Grading, B&W Mix; the table is in [docs/looks.md](../../looks.md#the-look-editor)). Only the page converts: the look files and the card format are as
before. New: Sharpness (not in the preview), Camera Saturation -2 to +2, warmth to the look file's +-300. The channel
mixer is under Advanced. Not remade as Lightroom's Calibration, which would need a conversion of the matrix.
Passed card test 89 the same day ([04](../ep2/04-camera-tests.md)): eight editor looks within 0.11 to 0.37 of the preview.

**Dec 20 (`oly-film`, fit):** `looklab fit` (cube to look) now searches warmth (R and B), Highlight and Shadow and
the six toning values as well as the matrix, contrast and saturation, and writes them to the look file. The fitted
look goes through `card.check_range`, `card.generate` and `card.read` in `tests/test_fit.py`. The round trip of the 25
looks, with their warmth, curve and toning, comes back within 0.05 (mean Oklab x100) and with the same contrast and
saturation. Made-up cubes: see step 4. The fit now takes about 20 s a cube (it was about 2 s), so `test_fit` alone
takes about 10 minutes in WSL.

## Open decisions

- ~~**How user looks reach the camera**~~ Decided Dec 15: the 25 stay flashed as defaults, and a file on the card
  replaces them ([16-card-looks](../ep2/16-card-looks.md)). Built; passed camera test 39.
- **More than 25 looks:** not in the first version (see [16-card-looks](../ep2/16-card-looks.md)).
- ~~**XMP export**~~ Decided Dec 15: an `RGBTable` profile.

## Existing repositories

Read on Dec 13, 2026 from the repository pages; most code files were not opened, and none was run. ep2-film is MIT.

**Code we can use** (permissive licences; keep their notices in `NOTICE.md`):

| Repository | Licence | Use |
|---|---|---|
| [colour-science/colour](https://github.com/colour-science/colour) | BSD-3-Clause | `.cube` read and write (`colour.io`), LUT interpolation |
| [ImDeokyong/pf3-converter](https://github.com/ImDeokyong/pf3-converter) | MIT | `xmp_bridge.py`: `RGBTable` decode and encode, slider preset keys and an approximate sampler. Closest to our case: it also fits LUTs to a camera with a limited pipeline (Canon Picture Style) |
| [OwenWhw/CUBE-to-XMP](https://github.com/OwenWhw/CUBE-to-XMP) | MIT | `lut_core.py`: `RGBTable` ↔ `.cube`; no slider presets |
| [alfanick/mini-film](https://github.com/alfanick/mini-film) | MIT | Rust; `RGBTable` to HaldCLUT |
| [sadziu/Fuji-Recipe-Converter](https://github.com/sadziu/Fuji-Recipe-Converter) | MIT | The editor's shape: a browser recipe editor with photo preview, exporting `.xmp` and `.cube` |
| fovea (`lr_fit.py`, `film_looks.py`) | MIT, already credited | The fit itself and the look generator |

**Read for the format or ideas only** (GPL or no licence, so copy no code):

| Repository | Licence | What it shows |
|---|---|---|
| [mvimercati/xmp2cube](https://github.com/mvimercati/xmp2cube) | GPL-3.0 | A second `RGBTable` decoder, to cross-check |
| [cameramanben/LUTCalc](https://github.com/cameramanben/LUTCalc) | GPL-2.0 | A mature browser LUT generator |
| [o-l-l-i/lut-maker](https://github.com/o-l-l-i/lut-maker) | none (README forbids copying) | Editor controls: curves, levels, channel mixer |
| [prathvirajkodachadri/LUTSMaker](https://github.com/prathvirajkodachadri/LUTSMaker) | none | Local browser grading, `.cube` export |
| [lee11lee/3DLUT-Editor](https://github.com/lee11lee/3DLUT-Editor) | none | Loads a `.cube` and edits its curves |
| [chrisperkles/LightroomPresetsToLUTS](https://github.com/chrisperkles/LightroomPresetsToLUTS) | MIT in the README, no licence file | Slider preset to `.cube`; ask or skip before copying |

For test input, [cyangraphics/clut](https://github.com/cyangraphics/clut) has HaldCLUT film looks (CC BY-SA 4.0 per
its README). Do not ship them in ep2-film.
