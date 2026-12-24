# GF1: warmth

Dec 24, 2026. How to give a look its warmth (`warmth`, red and blue gain) on the GF1. Read from the 1.22 firmware; the built-in part has not been tried on a camera.

## Answer

| Way | Works in | Where the look's warmth is set | State |
|---|---|---|---|
| 1. Nostalgic's own two bytes | Nostalgic, **auto white balance** (and a few flash photos, below) | In the image | Built: `gf1build` and `looklab gf1` write them. Not in any image yet |
| 2. The camera's white balance adjustment | Every film mode and white balance setting | By hand on the camera, one setting for all film modes | `gf1pick` and `looklab gf1` say which step |
| 3. A code change | All film modes and white balance settings | In the image | Tried in the simulator, not in `gf1fw`; the author's decision (below) |

So a look whose warmth matters goes in Nostalgic, with auto white balance.

## 1. Nostalgic is warm by itself

- With auto white balance `FUN_7bc7c50f` works out the red and blue gains, and **when the film mode is 4 (Nostalgic) multiplies them by two bytes and divides by 100**: red RAM 0x740093AC, file 0x7F96F8, stock 108; blue
  the byte after it, stock 90. So Panasonic's Nostalgic has red +8 % and blue -10 %. The test at 0x7BC7C957 is `cmp 4`; the other film modes have nothing like it. My Color effect 1 has its own pair (0x7F9702: 108, 65).
- Each byte is named once in the image, by that function. The place is in the block copied to RAM at boot and outside what an update keeps from the camera (0x7F4000 to 0x7F6DFF), like the film tables.
- Live view (parameters 0 and 1) and photos (3, and 4 when bit 3 of 0x74275E88 is set, which is probably flash) both go through it. In live view the light estimate that blends the tungsten and daylight colour tables is worked out again from the changed gains; for photos it is not.
- **The other white balance settings do not get it, with one exception:** parameters 2 and 5 take the gains from `FUN_7bc77ffb` and skip the multiplication. The photos agree: in tests 2 to 6 every shot has a preset, and Nostalgic's RAW files
  have the same gains as Standard's (508, 263, 370 in daylight; 341, 263, 547 incandescent).
- The exception, by the code (`FUN_7bc7be59`): a photo with setting 2, 3, 6, 7 or 10 and that flag set takes parameter 4, so it gets the two bytes as well. A white balance adjustment set by hand would then add to them. Settings
  1, 4, 5, 8, 9 and 11 always take 5. These are the firmware's own numbers; their names are not traced.
- **A fault in the images up to 0x34:** a look in Nostalgic also got Panasonic's warmth with auto white balance: Portra 400 (test 3's image) and Bleach Bypass (0x33, 0x34), which should have none. No test shot showed it, as all used
  presets. Now every look put in Nostalgic sets the bytes: 100, 100 without warmth, 102, 96 for Portra 400. An original slot stays Panasonic's.
- `gf1fw` allows these two bytes and still refuses the ones beside them. With `--tone-only` they stay as they are.

## 2. The camera's own adjustment

- `FUN_7bc79f4e` changes the gains last, for every white balance setting, live view and photos: red and blue times a value / 256 from two tables of 19 x 19 words (`FUN_7bc7a056`; file 0x61C234 red, 0x61C506 blue).
  9 steps each way, amber (red up, blue down) to blue, magenta (both up) to green. One step of amber or blue is 1 to 3 %.
- `gf1.adjust` reads the tables from the stock file and picks the nearest step. A2 G1 comes within 0.5 % of Portra 400's warmth, and all looks with warmth within 1.5 %. So no test shots are needed to measure a step.
- It is not tied to the film mode. Whether a custom set (C1, C2) keeps film mode and adjustment together is to be seen on the camera.
- In Nostalgic use one or the other: with auto white balance leave the adjustment at 0, or the two add up.

## 3. For every film mode: a code change (not built)

- **It fits, and works in the simulator (Dec 24).** `FUN_7bc79f4e` changes the gains last, for every white balance setting, live view and photos. The part from 0x7BC79F75 to 0x7BC7A03D (file 0x589F75, 200 bytes) written again takes 163
  bytes, with a table of one red and one blue byte for each of the nine film modes (128 is 1, so a step is 0.8 %). No hook and no free space elsewhere is needed. Nostalgic's own two bytes would then go to 100, 100, or auto white balance adds them.
- Compared with Panasonic's code in the GDB simulator: 135,828 cases (film modes 0 to 10, adjustments -10 to 10 both ways, white balance bracket, live view and photo, four pairs of gains). Where the table says 128 the result is the same to
  the bit; elsewhere it is the gain asked for, within rounding. A version broken on purpose fails. Source and test: `../research/gf1/warmcode/` (`new.S`, `sim.sh`).
- Left as Panasonic has it: My Color (it leaves the function earlier), and film mode numbers 9 and 10 (probably My Film; if they are not turned into a real mode first, they get no warmth). Not run: the camera, movies.
- A smaller choice, auto white balance only: 0x7BC7C94E to 0x7BC7C9B2, Nostalgic's test itself. Not worth it now.
- The recovery keys are read early at start ([10-recovery.md](10-recovery.md)), before the camera sets a white balance, so a fault here should be recoverable. Check that again in the disassembly first. It would be the
  first changed code on the GF1; `gf1fw` edits tables only.

## Camera check, no flash

One scene with a grey or white in it, steady light, **auto white balance**, adjustment 0, RAW + JPEG: Standard and Nostalgic in turn, three pairs. With an image up to 0x34 on the camera Nostalgic should have about 8 % more red and 10 % less
blue than Standard. Read the gains in the RAW files (tags 0x24 to 0x26); if they do not differ, compare the grey in the JPEGs, as the tags may be stored before this step. Auto white balance wanders by about 1 % by itself (test 1).
