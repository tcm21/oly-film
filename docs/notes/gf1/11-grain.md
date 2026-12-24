# GF1: grain

Dec 24, 2026. Question from the author: how to get film grain on the GF1? Read from the 1.22 firmware; nothing here has been tried on a camera.

## Answer

The GF1 has no grain effect: no such text or menu in the firmware (searched as ASCII, UTF-16 and Shift-JIS). Three ways, the easiest first:

1. **Its own noise, with noise reduction turned further down.** The film modes' NOISE REDUCTION setting only scales the strength: -2 is half. Two bytes in a table make -2 "none". Data only, like the film looks. Works only
   where the camera has noise to show: ISO 1600 and up, by the tables.
2. **Added grain, as on the E-P2 and XZ-1:** needs our own code in the firmware. There is no loader and no plugin on the GF1; every try would be a flash. A big project with more risk than anything done so far.
3. **On the computer**, from the JPEG or RAW.

## What the NOISE REDUCTION setting does (traced)

- The setting is byte +0x1D of the picture settings (0x74276E4D for the maker note, tag 0x2D), 0 to 4. `FUN_7bc860f4` turns it into two 16-bit ratios at +0x38 and +0x3A of the film mode block. High byte / low byte:

| Setting | Word (RAM, file) | Value | Ratio |
|---|---|---|---|
| -2 | 0x74008A98, 0x7F8DE4 | 0x050A | 5/10 |
| -1 | 0x74008A9A, 0x7F8DE6 | 0x070A | 7/10 |
| 0 | 0x74008AA8, 0x7F8DF4 | 0x0101 | 1 |
| +1 | 0x74008A9C, 0x7F8DE8 | 0x0D0A | 13/10 |
| +2 | 0x74008A9E, 0x7F8DEA | 0x0F0A | 15/10 |

- The second ratio has its own words, in the same order: 0x7F8DEC, 0x7F8DEE, 0x7F8DF6, 0x7F8DF0, 0x7F8DF2. They are 0, which means "same as the first". So the two parts could be set apart.
- `FUN_7bca5361` does strength x high / low. `FUN_7bca07ea` lets some scene modes use a fixed ratio (0x7F8CC0, all 1).
- Two hardware blocks take the strengths, four values each: `FUN_7bc9cead` (first ratio, block +0x108) and `FUN_7bc9eb1f` (second ratio, block +0x114). Which is brightness and which is colour noise is not known.
- Strengths by ISO, eight steps of one stop, blended between them (`FUN_7bca5250`). For photos: first block 0 but for 4 at the seventh step (file 0x7F7400), and 4 at +1 and +2 where the table has 0; second block 0 up to the fifth
  step, then 255 (0x7F7600). If the first step is ISO 50, the second block starts between ISO 800 and 1600. The ISO of the first step is not traced.
- So below about ISO 800 the setting should change next to nothing. Other processing steps were not read: the camera may also reduce noise elsewhere, where this setting does not reach.

## The edit (not built)

- 0x7F8DE4: 0x050A to 0x000A makes -2 "0/10": both blocks at strength 0, in every film mode set to -2. The other four settings stay. Each film mode keeps its own setting, so grain could be chosen per look.
- With a second word at 0x7F8DEC (such as 0x0101) only the first block goes to 0 and the other stays normal.
- `gf1fw` refuses these places now (not a film mode table). They are plain data in the area an update writes; the recovery path does not read them.

## Test first, no flash

One scene with a plain wall, Standard, A mode, RAW + JPEG: ISO 800, 1600 and 3200, each with NOISE REDUCTION -2, 0 and +2 (nine shots). It shows what the setting does now, from which ISO, and how much noise the RAW still has to give.
