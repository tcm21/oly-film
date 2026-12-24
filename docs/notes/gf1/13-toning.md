# GF1: toning

Dec 24, 2026. How to give a look its toning (`toning`: a tint of the shadows and the highlights) on the GF1. Read from the 1.22 firmware and built on the PC; of this only Velvia's gains have been on a camera (GF1 test 7: right, 12-warmth.md).

## Answer

The GF1 has one curve for R, G and B together, and its colour tables leave a grey grey. Two things come near and are built. A third, a black level for each channel, should tint the shadows apart from the highlights; it is traced, not built (below).

| Looks | Way | Works in | State |
|---|---|---|---|
| Colour | A red and a blue gain, added to the look's warmth ([12-warmth.md](12-warmth.md)) | Every colour film mode and white balance setting | Built: `gf1build`, `looklab gf1` |
| Black and white | One fixed colour for every brightness | All three black and white film modes together | Built: `bw` under `[tint]` in `looks/gf1.toml` |
| Colour, shadows apart | A red and a blue black level, with the gains | Photos only, every colour film mode | Traced (Dec 24): needs a second change of code and a camera test |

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

## Shadows apart from highlights: a black level per channel (traced Dec 24, not built)

A gain tints the middle and light tones, a fixed amount added before the curve tints the dark ones. With both, for red and for blue, shadows and highlights can go different ways.

**What the code shows**

- Registers 0x9C001840, 42, 44 and 46 in the sensor stage take four values (`FUN_7bcb2cc1`). For a photo `FUN_7bca8912` writes one value to all four: 0x200 (0x74275DB8, a constant in `FUN_7bc601af`), or 0 when a flag is set, which is probably the
  dark frame of long exposure noise reduction. Live view gets 0x200 four times, once at its start (`FUN_7bca88b5`).
- A test mode (`FUN_7bca9351`, tail at 0x7BCA9668) gives picked channels 0x200 and the rest 0x3FFF, by a table with one, two or one channel set. So the order is red or blue, green, green, blue or red.

**Read from that, not proved**

- It is the level black is set to, in 1/32 of a 12-bit RAW step: 0x200 is 16, and the RAW files have black at 15 to 16. A level of 0 for the dark frame then leaves 16 after the subtraction. More would lift that channel's shadows.
- Not known: the sign and unit for certain, which end is red, whether later steps (noise reduction, bad pixels) mind, and the look at high ISO.

**What it would give** (`flashtest/gf1/toning-study/offset.py`; mean and worst distance from the look's toning on greys, of 255)

| Toning | Asked | Gains only (now) | Gains and black levels |
|---|---|---|---|
| Kodachrome | 1.6 / 2.7 | 0.4 / 1.0 | 0.3 / 1.2 |
| Ektachrome | 1.4 / 2.4 | 0.8 / 1.7 | 0.5 / 1.3 |
| Velvia | 2.2 / 3.8 | 1.2 / 2.4 | 0.5 / 1.6 |
| Teal shadows, orange highlights (30 per mille) | 3.1 / 4.7 | 3.0 / 5.3 | 1.8 / 5.0 |
| Warm shadows only (30 per mille) | 4.2 / 7.2 | 2.5 / 4.8 | 1.7 / 4.2 |

- The levels move by 0.7 to 8 RAW steps. The worst places are the deepest shadows: a black level tints pure black too, which the looks' toning does not.
- **It would be in the RAW files as well**, as a tint of the shadows that a converter does not know of. The gains are only a tag there.
- Not in live view, unless its code is changed too.

**How it could be built**

- `FUN_7bca8912` is 52 bytes and has no room. The test mode's code at 0x7BCA94DD (217 bytes) never runs: the setting 0x7400A8B8 (file 0x7FAC04) is 0 in Panasonic's file and on the author's camera, and nothing in the code writes it.
- Same steps as for the gains: source, comparison with Panasonic's code in the simulator, an exact-bytes rule in `gf1fw`, then an image. The first image should have the levels changed in one film mode only, to read sign, unit and channel
  order from its RAW files.

## Camera check, no flash

1. **The tint's step:** My Color, **Monochrome** (and Sepia, if the menu has it): a plain wall or a grey scale from dark to white, one shot each, JPEG. If a step is 1 of 255, Monochrome's greys have Cr +6 and Cb -16. Compare dark, middle and
   white. Do this before building a tint.
2. **The gains:** the check in 12-warmth.md covers them (Nostalgic against Standard, auto white balance).
