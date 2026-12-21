# Toning (split toning) on the E-P2

Asked Dec 19, 2026. **Steps 1 (static) and 2 (card probe) are done (Dec 20): P mode takes a tint from the three tables. Step 3 is built and passed its card test (test 58, Dec 20). Flashed (test 62, Dec 20).**

## Goal

A tint on the shadows or the highlights only, as three looks already store it (`"toning"` in `looks/`):

| Look | Where | R, G, B (per mille of full scale) | About, in 8-bit JPEG levels |
|---|---|---|---|
| Ektachrome | shadows | -8, +2, +12 | -2, +0.5, +3 |
| Kodachrome | highlights | +8, -1, -15 | +2, 0, -4 |
| Velvia | shadows | +15, -11, +15 | +4, -3, +4 |

The plugin does not apply it. The matrix and warmth cannot stand in: the matrix keeps greys grey, and the white
balance gains tint every tone alike.

## How fovea does it on the E-PL3

`fovea/sdk/projects/main/main_rgb.c`, `main_rgb_px.h`, `main_curve.c`, `main_film.c` (`main_film_toning`):

- Stills only. The camera's R, G and B curves go through a new packed table before the brightness curve.
- Each channel gets `s * B_lo(x) + h * B_hi(x)`, with `B_lo = 27/4 x (1-x)^2` and `B_hi = 27/4 x^2 (1-x)`: peaks
  at 1/3 and 2/3, nothing at black and white. Scaled by the look's strength.
- Color Chrome uses the same three curves, applied first.

The formula carries over. The hardware path does not.

## What is known on the E-P2

Static, from the disassembly (Dec 20). **Not tried on the camera.** Dumps: `research/ep2/ghidra/out/tone_*.txt`.

The E-P2 has no separate toning stage to switch on. The three channel tables are most likely the camera's normal
RGB gamma, loaded with the same curve in normal passes and with three curves for Cross Process.

- The curve block builders (`FUN_6f1fd3a7`, `FUN_6f1fe82f`, `FUN_6f1fea0d`) set **either** +0xE4 (one curve,
  `FUN_6f1ffb8f`) **or** +0xE8/+0xEC/+0xF0 (three curves, Cross Process), never both.
- Those three builders set +0xE4 to a ROM curve picked by `ucType`, `ucTcp` and local+0x29. Grainy Film only swaps in
  its adaptive curve. The handler for modes 16 and 21–23 (`FUN_6f1fec7f`) sets +0xE4 to **0**: no curve is loaded and
  the tables keep the last one. Mode 21 is the thumbnail pass of every still. These curves are gamma-shaped, as the Cross Process three are (at input 16 of 256: 239 of 1023).
  The tone curve at +0xE0 is near-linear (64 at input 16).
- The upload `FUN_6f1f5b0f` sends +0xE4 to `0x9B612800` and the three to `0x9B610400` / `0800` / `0C00`. Each path
  clears the other's "already loaded" mark, which is what a program does when both loads write the same memory.
  So `0x9B612800` most likely writes all three tables at once (**inferred, not proven**).
- No register of the colour unit is set only for Cross Process as an on/off switch. The differences found are the
  curve pointers and sets of values picked by look class (+0x88..+0x9C).
- The flag `0x20000000` is the art filter flag: the capture code sets it for `ucExpose` 0x45..0x58
  (`FUN_6f59c70c`). It gates the three-curve upload in software; nothing has to set it for toning.

So toning is: after the stock upload, write the three tables with the current +0xE4 curve plus the tint.

Order: the RGB gamma most likely comes before the tone curve (as on the E-PL3), so the tint is applied to the
gamma-encoded value and the tone curve follows. Not checked.

## Hook

`FUN_6f1f5b0f` (in RAM from boot; `A0` = ctrl; only caller `FUN_6f1f3f6c`). It runs between the engine writes
`0x9B600008 = 0x20` and `0x9B600004 = 0x20`, so the tables are written there and nowhere else.

1. Call the original.
2. Stop if the pointer at `0x603F56A0` (+0xE4) is 0, if the look has no toning, or if the pass is Cross Process.
3. Write the three tables, with `g` read from that pointer:
   `t(i) = clamp(g(i) + 1023 * strength * (s * B_lo(x) + h * B_hi(x)))`, **`x = g(i) / 1023`** (not `i / 255`: the
   input is linear, and on it the shadow bump would land in the highlights).
4. Write only when the `g` pointer, the look or the strength changed, or the original reloaded (`0x6038A174` changed
   during the call). When toning turns off, set `0x6038A174` to 0, so the next stock pass loads +0xE4 again. The
   stock upload clears the three-curve marks, so a later Cross Process pass loads its own.

## Plan

### 1. Static: what enables the stage (no camera): done

Result above.

### 2. Card probe: passed (test 57, Dec 20)

Card: `flashtest/ep2/toneprobe` (log, 8 RAW + JPEG). Contrast 0 for the five steps, then contrast +2 for steps 1 to 3.

- **The tables can be read and written.** In every normal pass, modes 8, 1, 0 and 4, all three read back equal to
  +0xE4; with the tint on, the written values read back without error.
- **`0x9B612800` writes all three:** after a Cross Process pass (three different curves in the tables) the next
  normal pass left all three equal to +0xE4 again. Reading that address gives the red table.
- Mode 23 (no +0xE4) left the Cross Process curves in the tables, as the static analysis says.
- **The pictures are tinted in P mode,** in dark tones only, by up to R-G -18 JPEG levels. The edge is at about
  level 110 of luma (130 of red) in the untinted JPEG, near the curve's half. With the tint off again the pictures
  are as before (R-G 0.0).
- **Cross Process with a tint on is not tested on the camera:** the CP shot was taken with the tint off (`wrote 0`).
  The log shows only that the CP curves loaded and that the next normal pass put +0xE4 back in all three tables.
- Live view (mode 8) switches between two +0xE4 curves, `6f306488` (404 at input 16) and `6f306088` (239 at 16),
  several times in 90 s. Stills (modes 1, 0, 4) used a third, `6f305c88`.
- Contrast +2 does not change the +0xE4 curves (same pointers).
- **The order against the tone curve is not settled by the photos.** Contrast +2 pivots near mid grey and moves the
  brightness at the edge by only about 3 levels, about the size of the light's change between shots. The measured
  shift of the edge (+2 levels of luma, in contrast 0 terms) is between "before" (0) and "after" (+3.5). Compare the
  preview with a camera photo after the build will not settle it either while the tint's edge sits near mid grey.
  **The way to settle it:** rebuild the probe with the threshold at g < 256 instead of 512 and run steps 1 to 3 at
  contrast 0 and +2. Contrast +2 moves level 64 to about 51.5, so a tint applied after the tone curve would move the
  edge by about 11 levels, and one applied before would leave it on the same pixels.
- The hook took at most 9.1 ms in a pass, the probe's read back included.
- **Live view changed colour with Fn** (the author), with no lag or stutter noticed. Not done: a RAW developed both ways.

How it was run:

`plugin/toneprobe` (simulator-tested, the tables stood in by memory). It hooks the upload, does 2a on every
pass, and does 2b while the tint is on. From the card, nothing flashed, spare card:

```
uv run olyfw plugin --name toneprobe
```

Copy `out/toneprobe/FILMFX.BIN` to the card root as `FILMDEV.BIN` and delete any old `FILMFX.LOG`. The plugin always
logs, and replaces filmlook (no looks) until the file is deleted.

Before it, set Custom Menu B > Fn FUNCTION to OFF, as for the looks: the camera then does nothing with the button
itself. There is no panel; Fn only switches the tint. The log is written only 30 s after the last photo, Fn press or switch-on,
so **take each photo within 30 s** of the step before it, and do not pause longer in the middle.

1. Switch on in P mode, wait in live view a few seconds, take a photo (RAW + JPEG). This is 2a.
2. Press Fn: the tint is on. Note whether live view changes. Take the same photo.
3. Press Fn: the tint is off. Live view should be back. Take the same photo.
4. ART Cross Process: one photo. Then P mode: one photo.
5. **Wait 35 s**, switch off, send `FILMFX.LOG` and the photos.
6. A second round, to learn whether the tint goes in before or after the tone curve: set the picture mode's contrast
   to +2 and repeat 1 to 3 on the same scene, same framing and exposure, with a smooth gradient in it (a lit wall).
   Compare the red edge in the two tinted photos: on the same spot of the wall, the tint is before the tone curve;
   moved to where the brightness is what it was at the edge before, it is after. Set contrast back afterwards.

If the camera stops (a table read might, if they are write only): take the battery out, and set
`toneprobe.read=off` in `FILMFX.CFG`. Switch off and on after the probe, so that no table stays written.

With the tint on, red steps down by about 77 of 1023 where the curve passes 512, so a smooth gradient shows a hard
red edge. That edge marks where the tint stops; it is not a fault.

What the log says: each block is one change in what a ucMode found. `r unlike N: a b c` is the number of entries that
differ from the expected curve and the table's values at 16, 64 and 128; `want r` gives the expected ones.

- **2a, read only.** In the hook, read `0x9B610400` / `0800` / `0C00` and `0x9B612800` back: after a normal P pass, in
  live view, after a Cross Process pass, and after the next normal pass. Compare with `*(0x603F56A0)`.
  - After Cross Process the three hold its three curves, and after the normal pass all equal +0xE4: the reading is
    confirmed.
  - Only one table equals +0xE4: P mode most likely uses one table for all channels.
  - The Cross Process curves are still there after the normal pass: the tables are separate and a switch was missed.
  - Zeros or nonsense: the tables are write only, and 2b decides.

  Log the hook's time too.
- **2b, image.** Write the current +0xE4 curve to all three, with red lowered by about 15 % where the curve's output is under half (g(i) < 512). (Not an
  identity curve: that would take the gamma out and darken the whole picture.) Shoot a scene with dark, mid and
  bright greys, probe on and off, and develop one RAW both ways.

Read from the photos: whether the picture tints in P mode (darker but still neutral is one table for all channels,
not a pass); whether only the dark tones do; where the tint falls with a
strong tone curve on (order); whether black and white stay neutral; live view. Also check that a Cross Process shot,
then a normal one with the probe off, look stock.

**Stop here if the tint does not show in P mode.** Toning then stays unapplied. A CPU pass over the developed image is
no way out: it takes seconds (grain, test 9).

### 3. Build: done (Dec 20), not run on the camera

`plugin/filmlook/toning.c` and the hook `fl_upload` in `main.c`; `camera.toning` in the preview and `.cube`.

- After every upload with a curve of its own, outside art filter passes, the three tables are written with +0xE4
  plus the look's tint at its strength, and `0x6038A174` is cleared, so the next pass loads the stock curve. No
  state and no cache of toned tables: 768 words a pass. The cost is not measured (the probe did far less work per
  word); test 58's log gives it (`toned N, slowest T us`).
- `filmlook.toning=off` in FILMFX.CFG. A look from `FILMFX.LKS` has none. The `.cube` and XMP exports have the tint;
  known gaps: the editor's preview does not, and saving a toned flashed look as a card look drops it.
- The preview puts the tint before the contrast curve (test 58 agrees). By the camera model the other order would differ
  by 0.2 to 0.4 JPEG levels on average and at most 1.7 (Velvia; 0.7 to 0.8 the others).

### 4. Card test (58): passed; then flash

Result in [04-camera-tests.md](04-camera-tests.md), test 58: the tint matches the preview, it comes before the tone
curve, hook at most 2.3 ms. Open: the look pick missing once on RAW Data Edit. The steps as run:

Nothing is flashed: the camera keeps the test 56 image; the plugin comes from the card (hash ed32fd6d...).

Card: copy FOVEADEV.BIN and FOVEA.CFG from flashtest/ep2/58-toning to the card root (keep your own
FOVEA.CFG aside). It puts VELVIA in slot 2 and KODACHROME in slot 5. Remove or rename FOVEA.LKS if the card
has one (a look from it has no toning). Delete an old FOVEA.LOG. FILM GRAIN off, strength 100%.

1. Log run: in FOVEA.CFG set `filmlook.debuglog=on`. Switch on, set VELVIA, stay in live view about 2.5
   minutes (half-press now and then so it stays awake), take NO photo, switch off.
2. Set the line back to `filmlook.debuglog=off` and switch on. VELVIA: look at live view, take one RAW + JPEG
   of a scene with darks, mids and lights (a wall in shadow).
3. In RAW Data Edit develop that RAW twice: with VELVIA, then with KODACHROME (LEFT / RIGHT on the dialog).
4. Add the line `filmlook.toning=off` to FOVEA.CFG, switch off and on, and develop the same RAW the same two
   ways.
5. Remove that line, switch off and on. FILM LOOK OFF: one photo, which must look stock. ART Cross Process:
   one photo, also as stock.
6. Send FOVEA.LOG and the photos, and say whether live view lagged.

Measure the JPEGs in pairs (on and off): Velvia tints the dark tones by up to about 4 levels, Kodachrome the light
ones. Tune the values only after that. Then the flash, with the author's go-ahead.

## Also on this stage

- The fitted maps' `r`, `g`, `b` curves (ColdStatic, CoralHaze, Nineties, RoseMatte): composed into the same three
  tables, after the toning.
- Color Chrome: fovea's lift on the same tables, with the tone curve taking the lift back for greys. It needs the
  tone curve from test 53.

Both are separate steps after toning; step 2 decides for all three.
