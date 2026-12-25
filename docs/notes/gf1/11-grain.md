# GF1: grain

Dec 24, 2026. Question from the author: how to get film grain on the GF1? Read from the 1.22 firmware; the camera's own setting was measured on Dec 25 (GF1 test 13).

## Answer

**Use the camera as it is: NOISE REDUCTION -2 at ISO 1600 to 3200, best in black and white (GF1 test 13).** It leaves fine grain in brightness with little colour noise. Switching the noise reduction off would add only about a fifth to a
half more, so the edit below is not worth a flash for now.

What was thought before the test:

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
- So below about ISO 800 the setting should change next to nothing (wrong for ISO 800: test 13; ISO 200 and 400 were not tried). Other processing steps were not read: the camera may also reduce noise elsewhere, where this setting does not reach.

## The edit (not built)

- 0x7F8DE4: 0x050A to 0x000A makes -2 "0/10": both blocks at strength 0, in every film mode set to -2. The other four settings stay. Each film mode keeps its own setting, so grain could be chosen per look.
- With a second word at 0x7F8DEC (such as 0x0101) only the first block goes to 0 and the other stays normal.
- `gf1fw` refuses these places now (not a film mode table). They are plain data in the area an update writes; the recovery path does not read them.

## GF1 test 13: measured (Dec 25)

Standard, nine shots. Noise in flat mid tones, standard deviation of 255; "kept" is the brightness noise at half size against the RAW rendered without any noise reduction:

| ISO | -2: brightness, colour, kept | 0 | +2 |
|---|---|---|---|
| 800 | 3.3, 0.5, 88 % | 2.8, 0.3, 74 % | 2.0, 0.3, 54 % |
| 1600 | 4.4, 0.6, 71 % | 3.0, 0.4, 49 % | 2.0, 0.3, 33 % |
| 3200 | 6.5, 0.9, 60 % | 5.0, 0.4, 48 % | 3.4, 0.4, 38 % |

- The setting does scale the brightness noise reduction, already at ISO 800.
- **Colour noise is nearly all removed at every setting** (2 to 9 % kept), so another step does that, out of this setting's reach. In deep shadows at ISO 3200 and -2 some colour specks show.
- The grain is fine: neighbours match by 0.6 at 1 pixel, 0.1 at 2 pixels. The size cannot be chosen.
- None instead of -2: at most 1 / kept, so up to 1.1, 1.4 and 1.7 times as strong; from the steps between the settings rather 1.2 to 1.4. The camera's sharpening is in the JPEG numbers, not in the RAW ones.

## The test as planned

One scene with a plain wall, Standard, A mode, RAW + JPEG: ISO 800, 1600 and 3200, each with NOISE REDUCTION -2, 0 and +2 (nine shots). It shows what the setting does now, from which ISO, and how much noise the RAW still has to give.

## Fovea's way (grain added to the raw image): is it feasible? (Dec 25, read only)

**Verdict: possible in principle, not fast enough to be worth it as it is.** The raw image is very likely compressed in the GF1's memory, so the pass would have to unpack and repack every pixel.

**What it costs elsewhere**

| Camera | Raw in memory | Grain on the whole image |
|---|---|---|
| E-PL3 (fovea) | 12-bit, two pixels in 3 bytes | 8.5 to 9.2 s on one core, 32 instructions a pixel |
| E-P2 (test 32) | the same | 5.8 to 9.7 s; 2.5 s only to read and write it |

**On the GF1**

- *For it:* a photo is captured into a frame in memory and developed in a separate step (`FUN_400b39ba`, messages 0x30 to 0x39; `FUN_400b422e`, then `FUN_7bc98929`). So there is a moment for a hook. The flash image has empty places that
  code could run from: 171,308 bytes at 0x4E62D4, 42,508 at 0x6A12F4, 32,734 at 0x758022.
- *Against it, 1: the raw is compressed.* The pool for photo frames (pool 1 at file 0x4D7854 + 0x24, taken by `FUN_400cae69`) has eight frames of 16 MB. 4060 x 3016 pixels are 17.5 MB at 12 bits, and 13.3 MB in Panasonic's format of 14 pixels
  in 16 bytes. The RW2 files have 16.016 bytes for 14 pixels. That the frame already has this format is concluded from the sizes, not seen.
  In it, most pixels are stored as a difference from the one before, with a shared shift, so a pixel cannot be changed alone.
- *Against it, 2: the frames are not at plain addresses.* They are at virtual addresses (0x40000000, 0x50000000 ...) with 1 MB pages mapped by registers at 0x9C00F000 and 0x9C00F200. The processor would have to look every page up.
- *Against it, 3: no loader.* Every version of the code would be a flash, and a hang in this place would stop the camera on every photo.
- **Time, estimated:** 6 to 10 s if the raw were as simple as on the E-P2 and the processor alike; two to three times that with unpacking and repacking, so 15 to 30 s for each photo. The GF1's processor speed was not measured, and no second
  processor that could help was looked for.

**Cheaper ideas, not looked into further**

- Changing the stored differences in pairs (+n on one, -n on the next of the same colour) would move one pixel without unpacking. Perhaps as quick as fovea's pass; the strength would follow the block's shift, not the brightness.
- Letting the hardware blend, as on the XZ-1 (0.37 s). The firmware has a menu text MULTI EXPO. (0x39FDD2) and AUTO GAIN; the author's GF1 does not show that item
  (Dec 25), so the text is probably left from shared code. Whether the hardware can blend two images all the same is not known.
