# GF1: how to use the tools

The usual way, from the backup to the update on the camera, is in [oly-film/README.md](../../../README.md#panasonic-lumix-gf1). This page has the details of each tool.
What the numbers mean: [README.md](README.md). Commands run from the repository's root. Building an image meant for a camera, and flashing it, need the author's go-ahead.

## Looks in slots

`looks/gf1.toml` says which look each film mode gets, or with `[card] looks` set, which one it starts with ([16-card-looks.md](16-card-looks.md)); `looklab gf1pick` (page) and hand edits both change that one file, and `looklab gf1build` makes the image from it. The page refuses to
save over a change made elsewhere. `last_build` in the file goes up with each build, since the camera only takes an image with another build word than its own.
Until the correction of test 6, the slots file of test 3 gave the image of that test byte for byte. The page's preview then of Nostalgic differs from the camera's own photo of test 3 by 2.9 of 255 on average.

`uv run looklab gf1build --check` writes nothing: it says whether the slots file still gives the last image that passed on the camera.

## Convert one look

```
uv run looklab gf1 LOOK --mode MODE --stock <E-P2 image> --gf1 <GF1__122.bin>
```

This writes the look as one film mode's curves and colour tables, in a text file for `gf1fw patch --edits`. It makes no update file.
Do not commit the text file: it is computed from the cameras' own curves.

### Tone

It writes the five curves of the film mode, one for each contrast level.

- The look goes on top of Standard's curve of the same contrast level (`--base own`: the mode's own curve). The look's tone is its change of a grey
  on the E-P2: the contrast step, Highlight / Shadow, and also the fitted maps, which the E-P2 plugin does not apply.
- Result for all 26 looks in all 8 modes: within 3.3 of 255 of the wanted tone past the first segment, except Rose Matte (7) and Coral Haze (19).
  The largest word in the stock curves is 82, so larger ones are held there. That affects looks that lift black: a GF1 curve starts at 0, so the
  darkest tones rise steeply instead (those two looks).
- The hardware applies the curve to R, G and B each (GF1 test 2).
- Best modes to replace: Dynamic or Nature; Dynamic B&W or Smooth B&W for black and white looks. Standard also changes Standard B&W.

### Colour

`looklab gf1` also writes the mode's ten colour tables (`looklab/gf1colour.py`; `--tone-only` leaves them alone). It takes the base mode's stock picture (Standard's), puts the look on it with the
E-P2 model, and fits the 4 gains, 4 cross terms and 24 hue values for each contrast level and light, with the look's own curve in place.

- Values stay inside the ranges the stock tables use. "Off" gives the base mode's tables back exactly.
- Muted colours count more than strong ones, and skin and wood hues double. Without that, the fit made strong colours right and brown shadows slightly worse.
- By the model, Portra 400 in Dynamic, daylight, contrast 0: 2.7 of 255 from the look on average (12.8 with Dynamic's stock colour). Strong blues miss most (16). On the RAW of test 1's scene: median 0.3, 95 % within 2.0.
- No table tints a grey. Warmth ([12-warmth.md](12-warmth.md)) and part of the toning ([13-toning.md](13-toning.md)): by a red and a blue gain for each film mode, a change of code.
- The tungsten tables are made with the same model, which holds for them (test 4).
- How near the camera comes to the look: [the camera tests](README.md#camera-tests-of-the-looks).

## Patch the update file

`gf1fw` (`lumixfw/patch.py`) makes the edits, then sets the header, the frame checks and the trailer:

```
uv run gf1fw patch --stock ../firmware/gf1-1.22/GF1__122.bin --edit 0x7FA00E=1234
uv run gf1fw check out/gf1/GF1__122.bin --camera ../firmware/gf1-1.22/GF1__122.bin
```

- Offsets are in the deframed image. `--edit OFFSET=@file` takes the bytes from a file.
- It edits only the film mode tables, and takes only the stock file. `uv run gf1fw tables` lists them: 40 tone curves of 70 bytes, 62 colour
  tables of 16 and 60 of 24. They are in 0x7F9C00 to 0x7FABF7, with unused gaps that are refused too, in 0x4A3640 to 0x4A3C4D without gaps, and Standard's second set at 0x7F72E0 to 0x7F72FF.
  A test compares the list with the table addresses in the film mode code that lie in those three areas; it would not see a table elsewhere. An earlier version of these notes ended the second area at
  0x4A3C1D; it missed the fifth level of mode 4 (`FUN_7bc871d6`).
- Also the black and white tint and, since Dec 24, Nostalgic's two white balance bytes at 0x7F96F8 and one change of code, with its exact bytes only: a red and a blue gain for each film mode ([12-warmth.md](12-warmth.md)). Since Dec 25 also three 2-byte edits that take out a film mode's own exposure shift ([14-cross-check.md](14-cross-check.md)).
- Since Dec 26 `--min-shutter`, whole and with its exact bytes only: the menu row MIN. SHTR SPEED, for ISO AUTO ([20-min-shutter.md](20-min-shutter.md)). On the camera since image 0x40.
- Also `--iso-max`, whole and with its exact bytes only: ISO LIMIT SET at OFF up to ISO 3200 ([20-min-shutter.md](20-min-shutter.md#iso-limit-set-at-off-up-to-iso-3200)). On the camera since image 0x41.
- Since Dec 25 two changes for movies, each whole and with its exact bytes only: `--manual-movies` and `--open-gate 960x720|1216x912|1344x1008` ([15-video.md](15-video.md)). Open gate is experimental: black rows at the bottom, off in `looks/gf1.toml` since image 0x3C.
- Not included: tables shared with other features or not read (block +0x0C, +0x10, +0x1C, +0x20, +0x2C, +0x30). The My Color tints at 0x7F94A0 and 0x7F94A8 stay shut too.
- A second patch for a camera that already has one needs another `--build` (0x32 and up).
- With no edit and `--stock-header` it gives Panasonic's file back byte for byte. One edit changes its own frame, the header frame and the last frame only. The tests (`tests/gf1/test_gf1.py`) repeat the camera's checksums separately.
- The tests delete their images.

## Way back

Panasonic's own file goes back on from the update menu. From a bad flash: [10-recovery.md](10-recovery.md).
