# Highlight and Shadow in the look editor (plan)

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Asked for Dec 20, 2026. Steps 1 to 3 built Dec 20 (`oly-film` lookfile.c, card.py, editor.py, editor.html, export.py;
host tests pass). Step 4, the camera test, passed Dec 20 as test 64 (plugin `ce5cf201…`, flashed). Editor: [14-lut-editor.md](14-lut-editor.md).
Card file of looks: [16-card-looks](../ep2/16-card-looks.md).

## Before this was built (all fixed since)

The flashed looks' Highlight and Shadow work on the camera (tests 53 and 56; the model is within 0.22 Oklab x100).
The editor knows nothing about them:

- **Its preview of CineStill, Vision3, Superia and Portra is wrong:** `render()` passes no curve. Saving or exporting
  from one of them drops it (`controls_of`, `_look`).
- **A curve cannot reach the camera from the editor:** the editor's looks go through `FILMFX.LKS`, which has no curve
  field. `card.read` sets `curve={}` and `lookfile.c` sets both to 0.

Sliders alone would show something the camera does not do, so the card format changes too.

## The card field

An optional 8th field, after warmth: `|h,s`, Highlight and Shadow in tenths, -40..40.

```
Gold200|MyFilm|My Film|MY FILM|3700,...,3896|127,0,0|0,0|-35,5
```

- **The plugin on the camera now (test 56) refuses a line with 8 fields**, and drops that look without a word. So the
  field is written only when Highlight or Shadow is not 0: other files keep working on it.
- The field is by position, so warmth is written as `0,0` when only the curve is set.
- A file with curves needs the new plugin.
- As for flashed looks, the camera scales the curve by FILM STRENGTH. The preview is at 100%.

## Steps

1. **Card format.** `plugin/filmlook/lookfile.c` (6, 7 or 8 fields) and the comment in `lookfile.h`;
   `looklab/card.py` (`generate`, `read`, the range check in `replace`). Tests in `tests/test_lookfile.py`, which runs
   the C parser on what Python writes; `test_a_look_from_the_file_has_no_highlight_or_shadow` turns into its opposite.
2. **`looklab/editor.py`.** `curve` in `controls_of`; `_look` writes `"curve"` when not 0; `render()` passes it to
   `camera.render`. The round trip test over all looks covers the curve too. `.cube` and `.xmp` export then have it
   with no further change (`export.render` goes through `camera.look`, which applies it).
3. **`looklab/editor.html`.** Highlight and Shadow sliders, -4..4 in steps of 0.1. `slider()` shows whole numbers
   (`toFixed(0)`); these need one decimal.
4. **Camera test from the card** (`FILMDEV.BIN` and `FILMFX.LKS`): a look made in the editor with a strong curve, in
   live view and on a JPEG; one RAW developed with it and with FILM LOOK OFF, compared with the model as in test 56.
   Also a file without curves. This would be the first editor look on the camera. Then flash.

Steps 1 to 3 need no camera.

## Later, on its own

`looklab fit` searches Highlight and Shadow too (Dec 20, host only). Brightness was the largest part of what
the "classic chrome" fit missed ([14](14-lut-editor.md), step 7).
