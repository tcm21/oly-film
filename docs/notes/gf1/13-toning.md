# GF1: toning

Dec 24, 2026. How to give a look its toning (`toning`: a tint of the shadows and the highlights) on the GF1. Read from the 1.22 firmware and built on the PC; nothing here has been tried on a camera.

## Answer

No part of the GF1 found so far tints shadows and highlights apart: there is one curve for R, G and B together, and the colour tables leave a grey grey. Two things come near:

| Looks | Way | Works in | State |
|---|---|---|---|
| Colour | A red and a blue gain, added to the look's warmth ([12-warmth.md](12-warmth.md)) | Nostalgic with auto white balance; elsewhere by hand, with the camera's white balance adjustment | Built: `gf1build`, `looklab gf1`; `gf1pick` says the step |
| Black and white | One fixed colour for every brightness | All three black and white film modes together | Built: `bw` under `[tint]` in `looks/gf1.toml` |

## Colour looks: gains

A gain before the curve moves the middle tones most and black and white hardly at all, so it can stand in for a tint, but not choose between shadows and highlights. `gf1colour.toning` fits the two gains to the look's toning on
greys, through the RAW-to-RGB matrix of the chart tests, the look's own curve and its colour tables, in whole per cent (what Nostalgic's bytes hold). Cb, Cr distance from the look's toning, mean over greys, of 255:

| Look | Asked | Left | Red, blue for the toning | With its warmth |
|---|---|---|---|---|
| Kodachrome (warm highlights) | 1.6 | 0.4 | +2 %, -3 % | +4 %, -7 % |
| Ektachrome (cool shadows) | 1.4 | 0.9 | -2 %, +1 % | -3 %, +2 % |
| Velvia (magenta shadows) | 2.2 | 1.2 | +3 %, +2 % | the same, it has no warmth |

- These are small tints, below the colour tables' own miss (about 3). They matter more for looks of your own.
- **Opposite tints (teal shadows, orange highlights) cannot be done:** the best gains would leave the picture as far off as none. Gains that leave more than 80 % are dropped, and the page says that the tint is not in it.
- At most 15 % each. The model has not been checked with a gain other than white balance itself.
- Of the slots in `looks/gf1.toml`, only Velvia has toning. It is in Vibrant, so it needs the adjustment M2 by hand, or to go in Nostalgic. The adjustment is one setting for all film modes.

## Black and white looks: a fixed colour

- `FUN_7bc78bc3` gives the three modes the pair at file 0x7F94AC, stock (0, 0): red then blue, signed bytes. My Color's Sepia has (19, -16) and Monochrome (6, -16) in the same place of the hardware.
- `bw = "sepia"`, `"monochrome"` or `"RED,BLUE"` (each -32 to 32). Without it a build is the same as before. One pair for all: Standard B&W takes it too, also when its slot is original. The page shows the tint only with a look chosen, not on an original slot.
- For a black and white look with toning, the page gives the pair nearest to it (the mean over greys). None of the looks here has one.
- **Not known:** the size of a step (the preview takes 1 of 255), and whether the tint is the same in black, grey and white. The check below settles both.

## Read and ruled out

| Place | What it is | Why it is no way to tone |
|---|---|---|
| Curves at block +0x0C and +0x10 (registers 0x9C002CA6 and 0x9C002CBA, 8 segments each) | Two more tone curves, straight in all film modes; My Color effect 8 has an S curve in the first, Intelligent exposure swaps the second | One curve each, not per channel |
| Tables at 0x9C002400 (`FUN_7bca47ac`, three pairs of 512 bytes at file 0x4A480A) | Intelligent exposure: gains that fall with brightness to about 1 (0x40), picked by its level | Very likely brightness only |
| Registers 0x24 to 0x2E of the colour unit | Six words, one set for Adobe RGB (file 0x7F9174) and one for sRGB (0x7F91A0), all zero. Likely a matrix | Chosen by colour space, not by film mode. Meaning not known |
| Registers 0xAC to 0xB2, after the fixed colour | Two pairs that look like a switch and a value | `FUN_7bc98a46` always writes 0: needs code. Meaning not known |
| Registers 0x76 to 0xA4 (file 0x7F9820 on, by film mode) | Two sets of about ten values, likely limits for strong or bright colours | Not read further |
| White balance gains (0x9C002C04 to 0x9C002C0A) | Four gains and one offset for all channels | An offset per channel would tint the shadows; there is none here. The sensor stage before it was not read |

So the next step up would be code: gains for every film mode (12-warmth.md, way 3), which would carry the toning too. Real split toning would first need a meaning for 0xAC to 0xB2.

## Camera check, no flash

1. **The tint's step:** My Color, **Monochrome** (and Sepia, if the menu has it): a plain wall or a grey scale from dark to white, one shot each, JPEG. If a step is 1 of 255, Monochrome's greys have Cr +6 and Cb -16. Compare dark, middle and
   white. Do this before building a tint.
2. **The gains:** the check in 12-warmth.md covers them (Nostalgic against Standard, auto white balance).
