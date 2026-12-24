# GF1: toning

Dec 24, 2026. How to give a look its toning (`toning`: a tint of the shadows and the highlights) on the GF1. Read from the 1.22 firmware and built on the PC; of this only Velvia's gains have been on a camera (GF1 test 7: right, 12-warmth.md).

## Answer

The GF1 has one curve for R, G and B together, and its colour tables leave a grey grey. Two things come near and are built. A third, a black level for each channel, should tint the shadows apart from the highlights; it is built and passes in the simulator, but has not been on a camera (below).

| Looks | Way | Works in | State |
|---|---|---|---|
| Colour | A red and a blue gain, added to the look's warmth ([12-warmth.md](12-warmth.md)) | Every colour film mode and white balance setting | Built: `gf1build`, `looklab gf1` |
| Black and white | One fixed colour for every brightness | All three black and white film modes together | Built: `bw` under `[tint]` in `looks/gf1.toml` |
| Colour, shadows apart | A red and a blue black level, with the gains | Photos only, every colour film mode | Built, off by default: `shadows` under `[toning]` in `looks/gf1.toml`. A second change of code, simulator only |

## Colour looks: gains

A gain before the curve moves the middle tones most and black and white hardly at all, so it can stand in for a tint, but not choose between shadows and highlights. `gf1colour.toning` fits the two gains to the look's toning on
greys, through the RAW-to-RGB matrix of the chart tests, the look's own curve and its colour tables, in whole per cent. Cb, Cr distance from the look's toning, mean over greys, of 255:

| Look | Asked | Left | Red, blue for the toning | With its warmth |
|---|---|---|---|---|
| Kodachrome (warm highlights) | 1.6 | 0.4 | +2 %, -3 % | +4 %, -7 % |
| Ektachrome (cool shadows) | 1.4 | 0.9 | -2 %, +1 % | -3 %, +2 % |
| Velvia (magenta shadows) | 2.2 | 1.2 | +3 %, +2 % | the same, it has no warmth |

- These are small tints, below the colour tables' own miss (about 3). They matter more for looks of your own.
- **Opposite tints (teal shadows, orange highlights) cannot be done:** the best gains would leave the picture as far off as none. Gains that leave more than 80 % are dropped, and the page says that the tint is not in it.
- At most 15 % each. On the camera Velvia's gains came out as +3.1 %, +2.4 % (GF1 test 7), and its greys 1.0 of 255 from the model.
- Of the slots in `looks/gf1.toml`, only Velvia has toning. It is in Vibrant.

## Black and white looks: a fixed colour

- `FUN_7bc78bc3` gives the three modes the pair at file 0x7F94AC, stock (0, 0): red then blue, signed bytes. My Color's Sepia has (19, -16) and Monochrome (6, -16) in the same place of the hardware.
- `bw = "sepia"`, `"monochrome"` or `"RED,BLUE"` (each -32 to 32). Without it a build is the same as before. One pair for all: Standard B&W takes it too, also when its slot is original. The page shows the tint only with a look chosen, not on an original slot.
- For a black and white look with toning, the page gives the pair nearest to it (the mean over greys). None of the looks here has one.
- A tint for each of the three modes could go in by code: `FUN_7bc78bc3` (178 bytes) picks the pair, and the film mode is at hand there. Not built.
- **Not known:** the size of a step (the preview takes 1 of 255), and whether the tint is the same in black, grey and white. The check below settles both.

## Read and ruled out

| Place | What it is | Why it is no way to tone |
|---|---|---|
| Curves at block +0x0C and +0x10 (registers 0x9C002CA6 and 0x9C002CBA, 8 segments each) | Two more tone curves, straight in all film modes; My Color effect 8 has an S curve in the first, Intelligent exposure swaps the second | One curve each, not per channel |
| Tables at 0x9C002400 (`FUN_7bca47ac`, three pairs of 512 bytes at file 0x4A480A) | Intelligent exposure: gains that fall with brightness to about 1 (0x40), picked by its level | Very likely brightness only |
| Registers 0x24 to 0x2E of the colour unit | Six words, one set for Adobe RGB (file 0x7F9174) and one for sRGB (0x7F91A0), all zero. Likely a matrix | Chosen by colour space, not by film mode. Meaning not known |
| Registers 0xAC to 0xB2, after the fixed colour | Two pairs that look like a switch and a value | `FUN_7bc98a46` always writes 0: needs code. Meaning not known |
| Registers 0x76 to 0xA4 (file 0x7F9820 on, by film mode) | Two sets of about ten values, likely limits for strong or bright colours | Not read further |
| White balance gains (0x9C002C04 to 0x9C002C0A) | Four gains and one offset for all channels | No offset per channel here, but there is one in the sensor stage: next section |

The gains for every film mode are a change of code ([12-warmth.md](12-warmth.md), section 3), which carries the toning too.

## Shadows apart from highlights: a black level per channel (built Dec 24, not on a camera)

A gain tints the middle and light tones, a fixed amount added before the curve tints the dark ones. With both, for red and for blue, shadows and highlights can go different ways. The code is there, but **which way a level moves the shadows, and how far, is not known**, so `gf1build` refuses `shadows = true`
(under `[toning]` in `looks/gf1.toml`) until a camera has shown it. Without it a build is the same as before. `gf1fw patch --levels MODE=RED,BLUE` sets the levels by hand.

**What the code shows**

- Registers 0x9C001840, 42, 44 and 46 in the sensor stage take four values (`FUN_7bcb2cc1`). For a photo `FUN_7bca8912` writes one value to all four: 0x200 (0x74275DB8, a constant in `FUN_7bc601af`), or 0 when a flag of the shot is set, very likely long exposure
  noise reduction (both of its frames, `FUN_7bca74a5`). A sensor check (`FUN_400b7031`) also works at 0. Live view gets 0x200 four times, once at its start (`FUN_7bca88b5`).
- **Channel order: green, blue, red, green.** A test routine (`FUN_7bca9351`) gives picked channels 0x200 and the rest 0x3FFF, by tables of red, green and blue masks for each of four sensor layouts. The setting beside them (0x7400A8BA, 0x2211)
  picks layout 2, which is this order, and the RAW files have the same pattern (green blue / red green). An earlier version of this note had it wrong.

**Sign and size: two readings, both fit**

| | The level is what black is set to | The level is taken off the sensor's value |
|---|---|---|
| One step up | Lifts the channel by 1/32 of a 12-bit RAW step | Darkens it by 1/4 of a RAW step (a 14-bit scale) |
| For | 0x200 is then 16, and black in the RAW files is 15 to 16 | 0x3FFF, full scale, blanks a channel in the test routine; 0 for shots that need the dark values whole |

The fit and the page's preview take the first (`gf1colour.LEVEL_RAW`). If the second is right, the looks' levels would come out the wrong way round and 8 times too strong. Also not known: whether later steps (noise reduction, bad
pixels) mind, and the look at high ISO.

**What it should give, whichever reading holds** (the levels are for the first one; `gf1colour.toning`; mean distance from the look's toning on greys, of 255, over tungsten and daylight)

| Toning | Asked | Gains only | Gains and black levels | Red, blue level |
|---|---|---|---|---|
| Kodachrome | 1.6 | 0.4 | not used | |
| Ektachrome | 1.4 | 0.9 | 0.4 | -104, +74 |
| Velvia | 2.2 | 1.2 | 0.7 | +141, +121 |
| Teal shadows, orange highlights (30 per mille) | 3.1 | 3.1 (none) | 1.9 | -256, +203 |
| Warm shadows only (30 per mille) | 4.2 | 2.5 | 1.8 | +218, -159 |

- They are used only where they take away at least 15 % more of the toning than gains alone. A highlight tint such as Kodachrome's needs none: that is what a gain does best.
- At most 8 RAW steps (256 levels by the first reading, 32 by the second). The deepest shadows are the worst place: a black level tints pure black too, which the looks' toning does not.
- The tint goes with the white balance gain: in lamp light blue gets about 1.5 times as much as in daylight and red two thirds. The fit is a compromise of both.
- **It is in the RAW files as well**, as a tint of the shadows that a converter does not know of. The gains are only a tag there.
- Not in live view. If one exposure is saved in several film modes, all get the levels of the mode set at the time. My Color and film mode numbers above 8 get none; the black and white modes stay at 0. A shot with level 0 gets none
  either, only the gains that were fitted to go with them.

**The change of code** (`lumixfw/levels.S`, `patch.levels`)

- The four stores in `FUN_7bca8912` (0x7BCA892E, 12 bytes) become a jump to new code in the test routine, at 0x7BCA94DD (217 bytes; code 69, table 36). That routine runs only if bit 0x1000 of 0x7400A8B6 is set, and this part only if 0x7400A8B8
  has 0x10. Both words (file 0x7FAC02, 0x7FAC04) are 0 in Panasonic's file and on the author's camera, and no code writes them by address. If it ran, a jump takes it past the new code.
- The film mode and the shooting mode come from the settings block that the main shooting step uses (0x74276E30, 0x74276BC8).
- `gf1fw` takes the two pieces only together and only with these exact bytes, and prints a note.
- **Simulator (`tests/gf1/test_gf1_levels.py`, in WSL):** against Panasonic's code over 131,072 cases (every value of the film mode and shooting mode byte, the flag for level 0 or not, four levels), with and without offsets. Green, the other registers and the
  saved registers are always the same; red and blue move by the table's step. A version with red and blue swapped fails.
- It runs when a photo is taken, not at start, so a fault should show at the shutter with the camera still starting. Then the update menu and the recovery keys work. Likely, not proved.

**First camera test: GF1 test 8, image 0x36 built (Dec 24, the author said to), not flashed**

sha256 `465ea22a...68e628`, `out/gf1/levels-0x36/` (not in git); steps and the measuring script are in `flashtest/gf1/08-black-levels/`. A calibration image: image 0x35's looks plus small levels in several film modes, so that neither reading clips (black is only 16).

```
uv run gf1fw patch --stock ../firmware/gf1-1.22/GF1__122.bin --edits out/gf1/slots-0x35/edits.txt --levels nature=32,0 --levels smooth=-32,0 --levels dynamic=0,32 --build 0x36
```

- `--levels` alone would start from Panasonic's file and drop the looks. `last_build` in `looks/gf1.toml` is 0x36 now, so the next build takes another number.
- Shots with the lens cap on, RAW, same ISO and time, in Nature, Smooth, Dynamic and Standard. Average each channel: a step up of 32 moves its channel by +1 (first reading) or -8 (second), the other channels not at all.
- Then set `LEVEL_RAW` and `LEVEL_MEASURED` in `looklab/gf1colour.py`, build a look, and check long exposure and high ISO.

## Camera check, no flash

1. **The tint's step:** My Color, **Monochrome** (and Sepia, if the menu has it): a plain wall or a grey scale from dark to white, one shot each, JPEG. If a step is 1 of 255, Monochrome's greys have Cr +6 and Cb -16. Compare dark, middle and
   white. Do this before building a tint.
2. **The gains:** the check in 12-warmth.md covers them (Nostalgic against Standard, auto white balance).
