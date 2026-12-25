# GF1: warmth

Dec 24, 2026. How to give a look its warmth (`warmth`, red and blue gain) on the GF1. Read from the 1.22 firmware. Confirmed on the camera.

## Answer

`gf1build` and `looklab gf1` give each colour film mode its look's own red and blue gain, with every white balance setting, by a small change of the firmware's code (section 3). It is the first changed code on the GF1 and works on
the camera (image 0x35, GF1 test 7, below).

| Way | Works in | State |
|---|---|---|
| 1. Nostalgic's own two bytes | Nostalgic, auto white balance (and a few flash photos, below) | Set to 100, 100 when Nostalgic holds a look, so Panasonic's warmth is gone. An original slot keeps it |
| 2. The camera's white balance adjustment | Every film mode, one setting for all, by hand | Only named for `--tone-only`; leave it at 0 otherwise |
| 3. The change of code | Every film mode and white balance setting | Works on the camera (Dec 24): `patch.gains`, `gf1build`, `looklab gf1` |

## 1. Nostalgic is warm by itself

- With auto white balance `FUN_7bc7c50f` works out the red and blue gains, and **when the film mode is 4 (Nostalgic) multiplies them by two bytes and divides by 100**: red RAM 0x740093AC, file 0x7F96F8, stock 108; blue
  the byte after it, stock 90. So Panasonic's Nostalgic has red +8 % and blue -10 %. The test at 0x7BC7C957 is `cmp 4`; the other film modes have nothing like it. My Color effect 1 has its own pair (0x7F9702: 108, 65).
- Each byte is named once in the image, by that function. The place is in the block copied to RAM at boot and outside what an update keeps from the camera (0x7F4000 to 0x7F6DFF), like the film tables.
- Live view (parameters 0 and 1) and photos (3, and 4 when bit 3 of 0x74275E88 is set, which is probably flash) both go through it. In live view the light estimate that blends the tungsten and daylight colour tables is worked out again from the gains changed by these two bytes; for photos it is not. A look has 100, 100 there, and the gains of section 3 come later, so this does not touch looks.
- **The other white balance settings do not get it, with one exception:** parameters 2 and 5 take the gains from `FUN_7bc77ffb` and skip the multiplication. The photos agree: in tests 2 to 6 every shot has a preset, and Nostalgic's RAW files
  have the same gains as Standard's (508, 263, 370 in daylight; 341, 263, 547 incandescent).
- The exception, by the code (`FUN_7bc7be59`): a photo with setting 2, 3, 6, 7 or 10 and that flag set takes parameter 4, so it gets the two bytes as well. A white balance adjustment set by hand would then add to them. Settings
  1, 4, 5, 8, 9 and 11 always take 5. These are the firmware's own numbers; their names are not traced.
- **A fault in the images up to 0x34:** a look in Nostalgic also got Panasonic's warmth with auto white balance: Portra 400 (test 3's image) and Bleach Bypass (0x33, 0x34), which should have none. No test shot showed it, as all used
  presets. Now a look in Nostalgic sets the bytes to 100, 100, and its own warmth comes from section 3. An original slot stays Panasonic's.
- `gf1fw` allows these two bytes and still refuses the ones beside them. With `--tone-only` they stay as they are.

## 2. The camera's own adjustment

- `FUN_7bc79f4e` changes the gains last, for every white balance setting, live view and photos: red and blue times a value / 256 from two tables of 19 x 19 words (`FUN_7bc7a056`; file 0x61C234 red, 0x61C506 blue).
  9 steps each way, amber (red up, blue down) to blue, magenta (both up) to green. One step of amber or blue is 1 to 3 %.
- `gf1.adjust` reads the tables from the stock file and picks the nearest step. A2 G1 comes within 0.5 % of Portra 400's warmth, and all looks with warmth within 1.5 %. So no test shots are needed to measure a step.
- It is not tied to the film mode. Whether a custom set (C1, C2) keeps film mode and adjustment together is to be seen on the camera.
- It adds to a look's built-in warmth, so leave it at 0 unless wanted.

## 3. For every film mode: the change of code

- `FUN_7bc79f4e` changes the gains last. Its part from 0x7BC79F75 to 0x7BC7A03D (file 0x589F75, 200 bytes) is written again in 163: the same adjustment and bracket as before, then red and blue times two bytes picked by the film mode
  (128 is 1, so a step is 0.8 %). The nine pairs sit right after the code. No hook and no free space elsewhere. Source: `lumixfw/gains.S`; the assembled bytes are in `lumixfw/patch.py`, and a test compares the two.
- `gf1fw` takes an edit there only if it is exactly this code with gains of a half to one and a half, and prints a note that the file changes code. A build where no look has warmth or toning leaves Panasonic's code alone.
- **Simulator (`tests/gf1/test_gf1_gains.py`, in WSL):** against Panasonic's code over 135,828 cases (film modes 0 to 10, adjustments -10 to 10 both ways, bracket, live view and photo, four pairs of gains). At 128 the result is the same to the
  bit, elsewhere the gain asked for within rounding, and the registers come back. A version broken on purpose fails.
- **Recovery:** the startup task reads the recovery keys itself (0x40001992), and the changed function is called only from the message loop of the camera task (`FUN_7bc7978d` from `FUN_400b353e`), so a fault here should show as a hang once the
  camera mode starts, with the keys still working. Read in the disassembly; that the camera task never runs before the keys are read is likely, not proved.
- **No sum over the changed block:** file 0x510000 to 0x6AB900, never changed on a camera before, is copied to RAM word by word (`FUN_400010e4`) and then jumped to (`FUN_40000700`). The other places that name its ends were read too: none
  adds it up.
- The black and white modes keep 128: a gain there would change the brightness of colours, not tint them.
- Left as Panasonic has it: My Color, which leaves the function earlier, and film mode numbers 9 and 10 (probably My Film; if they are not turned into a real mode first, they get no warmth). Movies get it (GF1 test 9, [15-video.md](15-video.md)).
- The page's preview shows the gains, by the RAW-to-RGB matrix of the chart tests.

## Camera check, no flash: passed (Dec 24, image 0x33)

One scene with a white wall, auto white balance, adjustment 0, fixed exposure, RAW + JPEG, three pairs (P1050046 to 51, `flashtest/gf1/07-warmth/before/`; `tags.py`, `greys.py`).

| | Red, green, blue gain (RAW tags 0x24 to 0x26) | Against Standard | Greys in the JPEG: Cb, Cr |
|---|---|---|---|
| Standard, all three | 497, 263, 379 | | 0.1, -2.3 |
| Nostalgic (Bleach Bypass) | 539, 263, 340 and twice 536, 263, 341 | red +8.0 %, blue -10.1 % (mean) | -4.0, 1.8 |

- So the two bytes do what the code says, and a look without warmth was warmed by them: the fault is real.
- The JPEGs have the same gains as the tags: predicted from the RAW files with the tag's gains, about 3600 grey patches miss by 0.2 to 0.3 of 255 (median); Nostalgic with Standard's gains misses by 5. That also checks how `gf1colour` turns
  a gain into a tint, which the preview and the toning use.

## GF1 test 7: image 0x35, the first changed code (Dec 24): passed

The same scene, contrast 0, fixed exposure per film mode, RAW + JPEG (P1050052 to 67, `flashtest/gf1/07-warmth/after/`, `after.py`). Greys: median distance of Cb, Cr from what the RAW file gives with the look's gains, and without them, of 255.

| Slot | Gains asked | Daylight preset, measured | Auto white balance, measured | Greys: with, without the gains |
|---|---|---|---|---|
| Standard (original) | none | reference (508, 263, 370) | reference (497, 263, 379) | 0.3 |
| Nature, Portra 400 | +2 %, -4 % | +2.4 %, -3.8 % | +2.2 %, -4.0 % | 0.4, 3.2 |
| Vibrant, Velvia | +3 %, +2 % | +3.1 %, +2.4 % | +3.0 %, +2.4 % | 1.0, 2.3 to 3.0 |
| Nostalgic, Bleach Bypass | none | 0, 0 | 0, 0 | 0.3 to 0.4 |

- What is over the asked gain is the rounding to steps of 1/128 and of the tag. Nostalgic no longer has Panasonic's warmth.
- **The RAW tags do show the gains** (an earlier version of this note expected not), so a RAW converter that uses the camera's white balance gets the warmth too.
- The camera's own adjustment still works: A5 gives +8.9 %, -7.4 %, as its table says (279 and 237 of 256). So does the bracket: one shot plain, one amber, one blue.
- **Colours, daylight preset, about 3800 patches of a colourful scene:** Teal Orange in Dynamic is 1.5 of 255 from the model and 2.2 from the look on average (strong reds 10); Bleach Bypass in Nostalgic 0.5 and 0.7. In test 5, another
  scene in lamp light, they missed the look by 12.7 and 15.2. So the corrected colour model (test 6) is right on the camera.
- Live view: the same warmth against Standard by the code ([README.md](README.md), "The looks in live view"), and in the clips of GF1 test 19. Not measured: My Film, flash photos. Movies: right in Nature (GF1 test 9).
