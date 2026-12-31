# GF1: how to use the tools

What the looks do on the GF1, the usual way from the backup to the update on the camera, and the details of each tool.
What the numbers mean: [README.md](README.md). Commands run from the repository's root. Coding agents need the author's go-ahead to build an image meant for a camera or to flash one. The risks are those in [the README](../../../README.md#warning-use-at-your-own-risk); read [10-recovery.md](10-recovery.md) first.

## What works

On one camera ([status](../README.md#status)):

- **A look in each film mode.** Six colour film modes, and three black and white ones for the tone of a black and white look. All 25 looks are in the image, as film mode curves and colour tables; on the FILM MODE button's screen the rear dial picks the look, without a flash, and the camera keeps it. `looks/gf1.toml` gives the first choice. No loader and no plugin as on the Olympus cameras.
  With `looks = ""` under `[card]` there, only the slots' looks are built in (Standard B&W then goes with Standard), and a change of look is a flash.
  Portra 400 on a colour chart is about 3 of 255 from the look on average, in daylight and in lamp light; strong reds, blues and cyans miss most.
- **A look's warmth and toning,** by small changes of code (`gains.S`, `levels.S`). See [What each camera applies](../../looks.md#what-each-camera-applies).
- **Grain without a flash:** NOISE REDUCTION -2 at ISO 1600 to 3200 leaves most of the sensor's own noise, nearly all in brightness (GF1 test 13, [docs/notes/gf1/11-grain.md](11-grain.md)). Its size cannot be chosen. There is no grain at low ISO.
- **Backup and recovery:** the whole flash read over USB, and written back from the card with keys held at power-on. This does not help after a flash that stopped halfway.
- **The looks in movies too:** Portra 400 in Motion JPEG HD is 2 of 255 from the model (GF1 test 9). Live view gets the same curves and colour tables, and clips and photos agree within 1 to 3 of 255 (GF1 test 19); it has more noise, and the photo is slightly warmer. Not tried: AVCHD movies.
- **Manual exposure in movies,** with the dial on C1: aperture, shutter (1/30 to 1/4000) and ISO as set, and changed with the rear dial while recording. C1 is then a movie position: the shutter button starts a movie there.
- **ISO AUTO with a minimum shutter speed, and up to ISO 3200:** MIN. SHTR SPEED in the REC menu, and ISO LIMIT SET at OFF for the higher limit ([20-min-shutter.md](20-min-shutter.md)).
- **The built-in flash's power by hand:** in the quick menu, on FORCED FLASH ON, the rear dial (yellow sign) goes through metered, full, 1/2, 1/4, 1/8, 1/16 and 1/32, and the camera keeps the choice. Aperture, ISO and distance then decide the brightness; FLASH ADJUST does nothing ([22-flash-power.md](22-flash-power.md)).
- **Open gate, tried and dropped (Dec 25), left as an experimental option, off:** Motion JPEG VGA can record the 4:3 frame at 1216 x 912. The last rows are black and need a crop, and the camera cannot play these clips, so it gains little over HD. Both are set under `[movie]` in `looks/gf1.toml` (`manual`, `open_gate`; [docs/notes/gf1/15-video.md](15-video.md)).

![The FILM MODE screen over live view, four times: Portra 400 in Nature, Velvia 50 in Vibrant, Tri-X 400 in Dynamic B&W, and Nature one row down](../../images/gf1-film-mode-screen.png)

*The FILM MODE button's screen: left and right pick the film mode, the rear dial (yellow sign) the look in it. Bottom right: one row down the dial changes the contrast, so the sign is gone.
Drawn in the simulator by the camera's own code, in English (`tests/gf1/gf1_screens.py`). Live view is a drawing with the looks worked out from their files; all colours are approximate. A Japanese camera shows its menus in Japanese.*

## The usual way

From the repository's root:

1. Back up the camera first: `uv run --group usb gf1usb read --stock <GF1__122.bin>`, and make a recovery file from the backup with `uv run gf1ahx make` ([docs/notes/gf1/10-recovery.md](10-recovery.md)).
2. Pick the looks in `looks/gf1.toml`, by hand or with `uv run looklab gf1pick [GF1 JPEG ...]`: a page on this computer that shows them on photos taken in Standard, contrast 0. Looks saved in the look editor can be used too.
3. `uv run looklab gf1build` (or the page's button) makes `out/gf1/slots/GF1__122.bin`. It counts the build number up each time, since the camera takes only an image with another number than its own.
   `uv run looklab gf1build --check` writes nothing: it says whether the slots file still gives the last image that passed on the camera (`lumixfw/known.toml`).
4. Copy the file to the card, put the card back in and check the copy with `uv run gf1fw check`. Then install it from the camera's update question in playback, with a full battery.
   Panasonic's own file goes back on the same way.

## The tools

- `looklab/gf1slots.py`, `gf1.py`, `gf1colour.py`: the slots, a look's tone as curves, its colour as colour tables. They stay in `looklab/` because they use the looks and the E-P2 camera model. `uv run looklab gf1` converts a single look to a text file.
  Do not commit such files: they are computed from the cameras' own curves.
- `lumixfw/patch.py` (`uv run gf1fw`): patches and checks the update file, a separate format. It changes the film modes' tables and a few known pieces of code, nothing else.
- `lumixfw/cardlooks.py` and `lumixfw/card/`: every look in the image, picked with the rear dial on the FILM MODE button's screen, and the film modes show the looks' names; `FILMFX.CFG` on the card says which looks the dial offers. **The dial, the names and the look beside the film mode work on the camera (GF1 tests 20 to 22, Dec 25); reading the card is tested in the simulator only** ([docs/notes/gf1/16-card-looks.md](16-card-looks.md)). `uv run looklab gf1card` writes the file.
- `lumixfw/minshutter.py` and `lumixfw/shutter/`: a minimum shutter speed for ISO AUTO, in Panasonic's own menu row MIN. SHTR SPEED (`min_shutter` in `looks/gf1.toml`). Works on the camera (GF1 test 23, Dec 26) ([docs/notes/gf1/20-min-shutter.md](20-min-shutter.md)).
- `lumixfw/isomax.py` and `lumixfw/isomax/`: ISO LIMIT SET at OFF lets ISO AUTO go up to 3200, not 400 (`off_is_max` in `looks/gf1.toml`). Works on the camera (GF1 test 24, Dec 26) (same page).
- `lumixfw/flashpower.py` and `lumixfw/flashpower/`: the built-in flash's power set with the rear dial on FORCED FLASH ON in the quick menu (`set_power` in `looks/gf1.toml`). Works on the camera (GF1 tests 25 and 26, Dec 31) ([22-flash-power.md](22-flash-power.md)).
- `lumixfw/usbread.py` (`uv run --group usb gf1usb`): read-only backup of the flash over USB.
- `lumixfw/ahx.py` (`uv run gf1ahx`): recovery file from a backup or the stock file.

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
- Also `--flash-power`, whole and with its exact bytes only: the flash's power in the quick menu ([22-flash-power.md](22-flash-power.md)).
- Since Dec 25 two changes for movies, each whole and with its exact bytes only: `--manual-movies` and `--open-gate 960x720|1216x912|1344x1008` ([15-video.md](15-video.md)). Open gate is experimental: black rows at the bottom, off in `looks/gf1.toml` since image 0x3C.
- Not included: tables shared with other features or not read (block +0x0C, +0x10, +0x1C, +0x20, +0x2C, +0x30). The My Color tints at 0x7F94A0 and 0x7F94A8 stay shut too.
- A second patch for a camera that already has one needs another `--build` (0x32 and up).
- With no edit and `--stock-header` it gives Panasonic's file back byte for byte. One edit changes its own frame, the header frame and the last frame only. The tests (`tests/gf1/test_gf1.py`) repeat the camera's checksums separately.
- The tests delete their images.

## Way back

Panasonic's own file goes back on from the update menu. From a bad flash: [10-recovery.md](10-recovery.md).
