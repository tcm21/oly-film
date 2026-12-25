# GF1: open gate, 1080p and manual exposure in movies

Dec 25, 2026. Question from the author: can the GF1 record the whole 4:3 sensor (open gate), 1080p, and with manual exposure? Read from the 1.22 firmware, with reports from the web. **Manual exposure works on the camera
(image 0x38, GF1 test 14). Open gate was tried in tests 14 to 17 and is dropped (the author, Dec 25): not worth it, reasons in part 2.** Addresses are run addresses; "file" is the offset in the deframed image, as `gf1fw` takes it.

## Answer

| Wish | Verdict | Size of the change | How sure |
|---|---|---|---|
| **Manual exposure** | Yes. The GH1's movie P, A, S and M are still in the GF1's exposure, dial and screen code. The dial never switches them on | 20 bytes in place | On the camera (GF1 test 14). A hack gave GF1 owners manual movies in 2010; how it did so is not known |
| **Open gate** | **Dropped, not worth it** (part 2). It runs at 960 x 720 and 1216 x 912, with black rows at the bottom | About 50 bytes: numbers and two jumps | On the camera (GF1 tests 14 to 17) |
| **1080p** | A 1920 x 1080 file: probably. 1080p detail: no. The sensor gives movies 1334 x 750, so it is enlarged 1.44 times | About 7 bytes for a trial at 25 fps | The readout: read in the code. The result: not known |

Left to try: 1080p.

## How the sensor is read for movies

`FUN_400b175e` picks a drive from the movie format and quality, `FUN_400c9f8b` sets the frame, and a table at file 0x49F858 holds the window for each drive and aspect ratio (x, y, width, height; 16 bytes each).

| Drive | Stock use | Takes 1 in, across x down | 4:3 | 16:9 | Lines a frame | Frames a second |
|---|---|---|---|---|---|---|
| 0 | Live view | 3 x 5 | 1334 x 600 | 1334 x 450 | 646 | 60 |
| 1 | Motion JPEG VGA and QVGA | 3 x 5 | 1334 x 600 | 1334 x 450 | 1292 | 30 |
| 2 | Motion JPEG HD and WVGA | 3 x 3 | **1334 x 1000** | 1334 x 750 | 1292 | 30 |
| 5 | AVCHD, 30 fps regions (the author's) | 3 x 3 | 1334 x 1000 | 1334 x 750 | 1292 | 30 |
| 6 | AVCHD, 25 fps regions | 3 x 3 | 1334 x 1000 | 1334 x 750 | 1548 | 25 |
| 3, 4 | AVCHD full HD (never reached on a GF1) | 3 x 5 | 1334 x 600 | 1334 x 450 | 646 | The sensor module has no program for it |

- The frame rates are 54 MHz / (1394 clocks x lines): 59.97, 29.98 and 25.02. The 54 MHz is worked out from that fit, not read.
- The sensor module (`FUN_4010a6e7`, `FUN_4010b10a`) gets the drive and the shutter, never the aspect ratio. So it sends all 1000 lines, and the 16:9 band is cut out afterwards. That is why open gate needs no new sensor program.
- **Stock VGA movies already show the whole 4:3 picture,** only from the coarse drive (GF1 test 9, below).
- **Why real 1080p is out of reach:** a line at full resolution takes 2925 clocks (54 µs; magnified live view, 616 lines, 30 fps) or 2960 (stills). 1125 such lines take 61 ms: 16 fps. No drive reads 1 in 2. A faster one would need the maker's
  register list of the sensor.
- **The coarse drive skips lines, the fine one very likely averages three (GF1 test 9).** VGA's false lines have 0.6 of the chart's contrast. In HD and SH they have under 0.1, fade out just where the chart has as many lines as the sensor reads, and come back on both
  sides, as averaging does. The columns are averaged in both. So open gate should have not only more lines than stock VGA, but far less moiré and noise.
- Reading the full height takes about 26 ms from top to bottom.
- **The camera ends a frame at a fixed line, and in the fine drives that is too early for 4:3** (found Dec 25, after GF1 test 15). `FUN_400c9f8b` sets two line numbers (hardware 0x9C001E80 and 82). At the first an interrupt loads the registers for the next frame
  (`FUN_7bca6a4b`; its first step stops the raw frame on its way to memory), at the second they take effect. **They do not end the picture:** moving them changed nothing (GF1 test 16, step 5 below).

  | Drive | Picture ends at, 4:3 / 3:2 / 16:9 | Frame end | Lines a frame |
  |---|---|---|---|
  | Coarse, 60 fps | 613 / 579 / 537 | 633 and 636 | 646 |
  | Coarse, 30 fps | 613 / 579 / 537 | 1279 and 1282 | 1292 |
  | Fine | **1057 / 1001** / 931 | **990 and 1030** | 1292 or 1548 |

  Every stock movie in a fine drive is 16:9, so Panasonic never sees it.
- **The sensor goes on after that.** Its program for the fine drive (number 13, registers 0xF20 to 0xF2F, list at 0x404B1AE4) has a switch from line 40 to 1040, whatever the shape; the coarse one from 8 to 600. Read as "lines are sent", and with the 6 lines from there to the first image line in the coarse
  drive, the last image line is near 1046. That reading fits stock VGA, whose picture ends at 605, but no clip has shown lines after 990 yet.

**Measured in GF1 test 9 (Dec 25, image 0x37, no flash; a chart on a screen, `flashtest/gf1/09-movies/`)**

| Mode | Part of the 4:3 photo | Sensor lines on a 4:3 height | KB a frame |
|---|---|---|---|
| Motion JPEG VGA | 100 % x 99 % | 584 | 42 |
| Motion JPEG WVGA | 100 % x 74 % | 972 | 45 |
| Motion JPEG HD | 100 % x 74 % | 975 | 129 |
| AVCHD SH | 100 % x 74 % | 977 | 62 at 60 frames a second, each picture twice |

- The two counts are 5 : 3, as the drive table says. They are 2.5 % below 600 and 1000, and the columns (990) 1 % below 1000: a picture leaves out some lines and columns at its edges, and is about 1 % taller than true.
- **M is ignored in movies:** f/8 with 1/250 and with 1/30 both gave f/5.6 at 1/100 (the tags, and the clock strip on the chart), and the same brightness.
- **The looks reach movies, warmth included:** Portra 400 in Nature, in Motion JPEG HD, is 2 of 255 from the model on average; Panasonic's own Nature would be 15 off.
- **On Motion Picture P the shutter button starts a movie** instead of taking a photo.

## 1. Manual exposure

**What stock can do:** Motion Picture P (shooting mode 0x47) takes the aperture from the dial. With Flicker Reduction it becomes mode 0x48, with a fixed 1/100 s. Every other mode is automatic once a movie runs (seen in GF1 test 9).

**What is there but unused**

- A flag, here "movie exposure on": 0x74276E8A for the exposure code, 0x7412FA5B in the menu state, byte +0x105 of the saved settings. With it on, the shooting mode decides: A takes the set aperture, S the set shutter, M both
  (`FUN_7bc56c78`, `FUN_7bc5bd97`, `FUN_7bc5b5b9`), and a set ISO is kept. The maker note gives these movies four codes of their own (`FUN_7bc82d50`).
- The rear dial works on aperture and shutter by shooting mode (`FUN_40030e25`). The slowest shutter is 1/30 (`FUN_400190ee`).
- A menu item EXPOSURE MODE (0x2D) stores P, A, S or M at +0x104 (`FUN_4003e8ab`). Whether the GF1 ever shows it was not traced. The plan does not need it.
- **What is missing:** the dial handler `FUN_4002ff0a` passes 0 for every position except C1 and C2, where it takes the flag from the saved custom set. It is 0 there too: checked in the backup of the author's camera, where the set has just this layout.

**Plan: C1 becomes the manual movie position.** Set the camera to M, save it as C1, and C1 is then M for movies; with A or S saved, it is those. Aperture and shutter are not part of a custom set (it holds 0x120 bytes, they are at +0x14A
and +0x14C): the dial sets them. C1 is then a movie position; C2 and Motion Picture P stay as they are.

| File | Stock | New | What |
|---|---|---|---|
| 0x01697B | `fc a9 d9 33 00 74` | `85 01 cb cb cb cb` | The flag of custom set C1 reads as 1 (`FUN_4001694f`) |
| 0x02FF77 | `fc ab d9 1d 00 74` | `cb` x 6 | Keep that answer when the set has just been loaded |
| 0x05A542, 0x05A7CE, 0x091151, 0x091444 | `fa d0 04 01` | `fa d0 02 00` | Aperture and shutter on the screen: go by the real mode, not by the unused +0x104, which would hide them |

**What the camera's own code does with this, in the simulator** (`tests/gf1/test_gf1_movie.py`; operating system, lens and light are made up):

| Saved in C1 | Aperture | Shutter | On the screen | Stock |
|---|---|---|---|---|
| M | As set | As set | Both | Everything follows the light, whatever is saved in C1 |
| A | As set | Follows the light | Aperture | The same |
| S | Follows the light | As set | Shutter | The same |
| P | Follows the light | Follows the light | Neither | The same |

- **The rear dial sets the values as for photos, also while recording:** a turn is a third of a stop, a press goes from shutter to aperture and back. While a movie runs the camera takes the dial only on a movie position (`FUN_40026b10`),
  so stock ignores it on C1. The shutter goes from 1/30 to 1/4000; a slower one, or B, becomes 1/30.
- **ISO:** a set ISO holds, which stock ignores in movies. With AUTO, M leaves the ISO wherever it last was. So set one.
- **C1 counts as a movie position,** by the test that also decides for Motion Picture P (`FUN_40018952`, asked by 35 functions). So the live view takes the shape of the movie, the shutter is never slower than 1/30, and the flash is very
  likely off (0x7412F95C gets the same 4).
- **The other positions leave the camera's memory as stock does:** 28 positions, each before and after C1 (settings, menu, recorder and exposure state; for seven of them all 5 MB of working memory). What is left after C1 is only what the screen last showed: the shape of the live view, as after Motion Picture P, and the shutter speed.
  M and S get their own shutter back, also one slower than 1/30.
- **Nothing found takes the flag away on C1.** None of the 18 button handlers changes the mode or the flag; the one that switches Flicker Reduction in Motion Picture P asks for the flag first and does nothing. Only the scene menu passes 0
  (`FUN_4003f655`, `FUN_40049e4a`).
- Each edit is needed: without the second the flag is lost when the set loads, without one of the last four its number is missing on the screen.
- Another way: the Motion Picture P position itself. It needs new code in `FUN_40016986` and `FUN_4002ff0a` and a way to pick P, A, S or M. Later, if C1 is not good enough.
- **Without a flash (idea, not tried):** the flag of C1 is one byte in the settings, file 0x7F1725 and 0x7F3725, which have no checksum. It would take a write over USB (14-cross-check.md) or a recovery file. The patch is the safer way: the
  update menu has worked every time.
- **A smaller extra, data only:** Flicker Reduction's shutter is the word at file 0x7F8644 (1707, 1/100) or 0x7F864E (1768, 1/120). 1445 is 1/50, 1512 is 1/60. The automatic movie exposure uses the same words.

## 2. Open gate

**Dropped on Dec 25, by the author. Why it is not worth it:**

- **The sensor gives no picture after line 992 in the fine drive,** very likely its own limit. A 4:3 picture of the whole sensor needs lines 58 to 1057. The two camera numbers that could have explained it were moved (images 0x3A, 0x3B): no change to the black rows, and a wrong black level.
- **What fits inside the good lines gains almost nothing over stock HD.** The figures for 1152 x 864 are calculated; it never ran on the camera:

  | | Stock HD, 1280 x 720 | 1152 x 864 |
  |---|---|---|
  | Width x height of the 4:3 photo | 100 % x 74 % | about 86 % x 86 % |
  | Area of the photo | about 74 % | about 74 % |
  | Pixels | 0.92 million | 1.00 million (+8 %) |
  | Sensor readout, so fine detail | every third line | the same |
  | Cropped to 16:9 | 1280 x 720 | 1152 x 648 |
  | Plays in the camera | yes | no |

- **The larger sizes need a crop of every clip:** 0x39 keeps 876 of its 912 rows, about 95 % x 90 % of the photo. That is more than HD, but with that work each time, no playback, and VGA gone.

**It stays as an experimental option, off** (the author, Dec 25): `open_gate` under `[movie]` in `looks/gf1.toml`, or `gf1fw patch --open-gate`. It builds what image 0x39 had, black rows included, without the changes of 0x3A and 0x3B and without 1152 x 864. Since image 0x3C the author's images leave it out.

The rest of this part, and steps 3 to 5 below, are kept as the record.

Motion JPEG VGA is already 4:3 everywhere (window, screen, file), so it is the setting to raise. Its size code is 2, its quality code 7.

| File | Stock | 960 x 720 | 1216 x 912 | 1344 x 1008 | What |
|---|---|---|---|---|---|
| 0x0B1794 | `14` | `17` | `17` | `17` | VGA at 30 fps takes drive 2 (the fine one) instead of 1 |
| 0x55B3D3 | `4b` | `10` | `10` | `10` | The picture window goes by the format, not by the drive (`FUN_7bc4b3a6`). Without it a movie started from a photo mode gets the 16:9 window for the whole clip. Same answer as stock for every stock format |
| 0x49F958, 16 bytes | 0, 0, 1334, 1000 | 36, 26, 1264, 948 | the same | the same | The part of the sensor: left, top, width, height. Since 0x39, against the strip; not the right cure (step 4 below), but it keeps the picture before line 1030 |
| 0x0CA33E, 22 bytes | step 5 below | the same for all sizes | | | The end of the frame follows the picture's height. Since 0x3A |
| 0x151012 | `80 02` | `c0 03` | `c0 04` | `40 05` | Width (`FUN_40150f67`) |
| 0x15101B | `e0 01` | `d0 02` | `90 03` | `f0 03` | Height |
| 0x1523B3 | `80 3a 09 00` | `80 12 13 00` | `80 7a 1d 00` | `80 86 23 00` | Bytes of one picture buffer (`FUN_4015234d`) |
| 0x1523B8 | `20 03` | `60 04` | `60 05` | `e0 05` | Its line length |
| 0x1523C4 | `00 00 04 00` | as stock | `00 00 06 00` | `00 00 06 00` | Room for one finished frame before it is filed: 256 KB, 384 KB |
| 0x4C8AB0, 32 bytes | 48, 40, 36, 32 KB | 96, 82, 75, 69 KB | 154, 132, 120, 111 KB | 188, 162, 147, 135 KB | Largest frame in the four quality steps, with HD's thresholds and tables (133, 146, 150, 155) |

- **Buffer rule:** line length = (floor((width + 128) / 32) + 1) x 32, bytes = line length x (height + 24) x 1.5. It gives all four stock sizes to the byte (640 x 480, 848 x 480, 1280 x 720, and 1920 x 1080 in the AVCHD code).
- **Memory:** the recorder has 54 MB (pool 11) and uses three such buffers. The rest is for the finished frames: 46 MB at 1344 x 1008, 48 MB in stock HD. At the lowest quality step that is 23 seconds of movie at 960 x 720, 14 at 1216 x 912,
  11 at 1344 x 1008 and 17 in stock HD: how long the card may stall. Every half second the camera picks the step by the space left: under 4, 3 and 2 seconds it goes one down. The raw frame needs 1.3 MB of a 2 MB buffer.
- **The tight place is the room for one finished frame:** the encoder may use twice the KB of the first quality step (`FUN_40151062`), and the first try goes to a fixed 256 KB (0x401523C2), exactly stock HD's 2 x 128. So 188 KB needs the edit above;
  96 KB does not. The other steps are never larger than the first.
- **Not 1280 x 960:** three places take a width of 1280 or 848 to mean 16:9 (`FUN_401520af`, `FUN_40152611`, `FUN_40152c7d`). The three sizes are exactly 4:3 and whole 16 x 16 blocks. About 924 lines are in the picture, so 1216 x 912 keeps them all and 1344 x 1008 only enlarges. In `gf1fw` all numbers follow from the size, with stock HD's bytes for a pixel.
- **Card:** 188 KB a frame is 46 Mbit/s (5.8 MB/s; stock HD 31 Mbit/s). A file ends at 2 GB: about 6 minutes, in stock HD 8.5.
- **Playback in the camera:** `FUN_40156370` only accepts the four stock sizes, so these clips play on a computer only. Changing its 640 x 480 (file 0x156399, 0x15639F) would let the new size in and shut old VGA clips out; the playback buffers are not traced.
- VGA itself is gone while this is in the image. QVGA stays: it shares the buffer numbers, and a larger buffer does it no harm.
- H.264 is not planned for 4:3: the AVCHD writer only knows widths of 1920, 1440, 1280 and 720 (0x7BCDDE01).

## 3. 1080p

| Way | Change | For | Against |
|---|---|---|---|
| **A. The unused AVCHD full HD mode** | One byte, and the switch to 25 fps, below | H.264, 16 Mbit/s, buffers already have this size, the GH1's recorder code is there | No report of it running on a GF1. Replaces SH |
| B. Motion JPEG HD at 1920 x 1080 | Size and all buffer numbers as in part 2 | Done on GF1s in 2010 | 50 Mbit/s and more, no playback in the camera, and its best known user gave it up |

Way A: file 0x035EE3 from `0a` to `0b` (`FUN_40035ec8`). SH then asks the recorder for full HD, while the sensor side still sees SH and picks a drive that works.

- **Try it at 25 fps:** there the recorder expects 25 and the sensor gives 25. `FUN_4002a636` answers "25 fps region" with file 0x02A636 from `fc ad ac 1f 00 74` to `80 01 ca 29 cb cb`. All AVCHD is 25 fps while that is in; Motion JPEG stays at 30.
- At 30 fps it takes more: the recorder's full HD expects 23.97 and spreads it over 29.97 by repeating fields (`FUN_7bc3b6d4`, when its rate is 2997), but the sensor gives 29.98. Changing the 23.97 (2397, file 0x15BB3D and 0x15C13B) alone would very likely
  leave the repeats in. Not traced further.

Expect no more detail than 720p, only finer block edges, and enlarging on a computer does the same. So: a trial after the rest, kept only if the chart shows a gain. For real detail, open gate is the better mode: a third more lines than HD.

## Order of work

1. **Clips, no flash: done Dec 25** (GF1 test 9, results above). The chart's lines get finer along a scale, and the false lines open where it has as many as the sensor reads. `read.py` in `flashtest/gf1/09-movies/` takes that number, the part of the scene, the
   colours and the shutter time from a clip. Use the same chart for the images below.
2. **Code, no camera: done Dec 25.** `gf1fw patch --manual-movies --open-gate 960x720` (or 1216x912, 1344x1008), and `manual` and `open_gate` under `[movie]` in `looks/gf1.toml` (both on since image 0x38; with `""` in both, `gf1build` leaves movies as Panasonic has them). Each change is
   taken whole and with its exact bytes, or refused. The tests run whole functions of the camera, with and without the change, with all of the firmware in the simulator's memory (`tests/gf1/fwsim.py`).
3. **First image: on the camera since Dec 25 (0x38, GF1 test 14, `flashtest/gf1/14-movies-0x38/`).** The looks of 0x37, C1 manual, and open gate at 960 x 720, which stays below stock HD's data rate.
   - **Manual exposure passed in full.** C1 with M at f/5.6 and ISO 400 gave 1/30 and 1/125 as set, two stops apart (the tags and the chart's clock strip). The rear dial changed it while recording, three clicks down and back up, a third of a stop each.
     After a hand over the lens for 3 seconds the brightness was the same at once. The shutter button starts a movie on C1 too.
   - **Open gate works, with one fault.** 960 x 720, all of the 4:3 photo (100 % x 99 %), from Motion Picture P, from P and from C1. The false lines went from 584 to 972 to 975 and from 0.6 to 0.05 of the chart's contrast. Up to 300 frames in a clip, none torn, 97 KB each.
   - **The fault, as understood since GF1 test 15:** the picture stops at sensor line 990. From there to 1030 it is black (28 of 720 rows, first taken for the dark desk), after 1030 purple junk (10 rows). Against the photo of the same place: at line 986 the clip has all of the photo's
     detail, at 994 none, at 1035 only noise. So 680 of the 720 rows are good.
4. **Second image: on the camera since Dec 25 (0x39, GF1 test 15, `flashtest/gf1/15-open-gate-0x39/`). The size passed, the strip did not go.**
   - It has a smaller window (1264 x 948, lines 84 to 1031), on the wrong idea that the sensor's image ends at about 1035. That took the purple part away and made the black part larger: 27 to 30 of 912 rows with the 12-32, 35 with a 45 mm lens. The edge is straight with the 45, which has next to no distortion to correct:
     the rows are missing in the raw frame.
   - 1216 x 912 with 925 to 927 sensor lines, 94.7 % x 94.1 % of the photo. HD and C1 as before.
   - **The card and the encoder keep up:** 5 min 17 s of a detailed scene, 9510 frames, none damaged, one repeated (at 234 s), 156 KB each from start to end, so the recorder never went a quality step down. 4.8 MB/s.
5. **Third image, the frame end: built Dec 25 (0x3A). First clips (GF1 test 16, `flashtest/gf1/16-frame-end-0x3A/`): no change at all.** The strip starts at the very rows of 0x39, 877 with the 45 mm and 884 with the 12-32.
   - **The camera runs 0x3A** (it refuses the same file again, Dec 25). So the frame end is not the cause of the black rows. That was a wrong conclusion from matching line numbers.
   - Not memory or scaling either: two windows of different size stop at the same sensor line, about 992, on the same row in every frame.
   - Two borders, from the 0x38 clips: black without any noise from 992 to 1030, then a signal with noise that grows from left to right and goes with the gain.
   - **Suspect 1, the front end's range of valid lines** (0x9C001E9A and 9C, set in `FUN_400c9f8b`). It covers the whole sensor in the other modes: coarse 4 to 622 (first sensor line 4, 3092 / 5 = 618 lines), stills 18 to 3128 (first line 18). In the fine modes the first sensor line is 42, but the range is 0 to 1030, 42 short of 1072.
     It explains the border at 1030 well, the one at 992 only if the range has a second effect about 40 lines earlier.
   - **Suspect 2, the sensor:** its program for this mode may simply send no image after about line 992. What its registers mean is not documented.
   - **GF1 test 17 (Dec 25, 0x3B on the camera): the strip is where it was, row 884, and the colours are wrong.** So the range is not the cause either, and most likely the sensor sends nothing after line 992.
     Against HD of the same scene, shadows of 0x38 and 0x39 are within 4 of 255 and steady. In 0x3A they start 12 too dark, drift for 4 seconds and end up greenish; that was missed in test 16. In 0x3B they do the same, and at the end of the clip red is 85 too low; on C1 the whole clip is near black, with green in the lights.
     So both numbers have a part in the black level. **Take both out (`GATE_END`, `GATE_VALID`).** HD and photos keep stock's numbers and look right.
   - **Next: nothing.** A picture inside the good lines (1152 x 864, lines 126 to 989) was planned as image 0x3C and dropped, see part 2.
   - How 0x3B was made (GF1 test 17, `flashtest/gf1/17-valid-lines-0x3B/`). The range ends at height / 4 + 843: 1030 for 16:9 as in stock, 1080 for open gate, just after the sensor's last row. 19 bytes at file 0x0CA37A, `fca444711474 f8c402 fac04b03 fa709000 cbcb`; the height is
     the one before digital zoom. If the strip moves or goes, it was the range. If not, it is the sensor,
     and the cure is a picture inside the good lines, for example 1152 x 864 (lines 126 to 989, 86 % of the width and height).
   - The idea: the two numbers follow the height of the picture: height + 240 and height + 280. For HD and WVGA that is 990 and 1030, as now; for the window of 0x39 it is 1188 and 1228 of 1292.
   - In place, in the block of this drive only (drive 2: Motion JPEG HD, WVGA and open gate), 22 bytes at file 0x0CA33E: `fca0646b1274 2cde03 fa708000 fca0646b1274 2c0604` becomes `fca0646b1274 fca444711474 fac0f000 fa708000 2828`. The height is the one before digital zoom, at 0x74147144; the zoomed one, at 0x7414D930, would end the frame too early, in HD too.
   - Run in the simulator for all 7 sensor modes, 4 shapes and 4 zoom steps: only these two numbers change, only in this drive, and not for 16:9.
   - The picture then ends at line 1021 with the 12-32 and at about 1028 with the 45, before 1030, where Panasonic's own range of valid lines ends in this drive (0x9C001E9C, left as it is).
   - Not known before it runs: whether the camera has enough time after a later frame end. Very likely, as the coarse drives have it 13 lines before the end of the frame, and here 104 are left.
   - If it is clean, a window of 1296 x 972 (97 %, to line 1043) could follow. The full 1000 lines very likely go past the sensor's last line.
6. **After that, a trial:** 1080p by way A, against 720p on the same chart.

## Risks and the way back

- Each change does something new only in its own place: C1, Motion JPEG VGA, AVCHD SH. So start the camera with the dial on P and another quality chosen. A fault should then show as a hang or a bad clip in that place only; the way back is 0x37 or the
  stock file from the update menu, and [10-recovery.md](10-recovery.md) if the camera does not get that far.
- A picture or a finished frame larger than its buffer would run into the recorder's own index and finished frames, inside its 54 MB (0x74A00000 to 0x77FFFFFF, by the address rule the code itself uses). The settings and adjustment data lie below that (up to 0x7400BCB3), and buffers fill upwards. So the data that the
  camera saves to flash should not be in reach.
- A custom set that is saved while the dial is on C1 keeps the flag (`FUN_4001b8fb` copies the live state). It then gives manual movies in the stock firmware too, without the numbers on the screen, until the set is saved again from P, A, S or M.
  Whether the menu offers saving on C1 was not traced.
- Heat: not known. Stop a long clip if the camera gets hot.

## From other projects

- **PTool threads, 2010 to 2011:** [settings](https://www.dvxuser.com/threads/ptool-settings-sharing-thread.217008/) tested on a GF1, with manual movie modes from July 2010. Their "Q1 to Q4, T1 to T4" are the four quality steps at file 0x4C8B00 (stock 128, 110, 100, 92 KB;
  tables 133, 146, 150, 155). The same user gave up 1080p Motion JPEG, thinking it is scaled through 720p. That fits the 1334 x 750 readout.
- One [set](https://www.dvxuser.com/threads/50mbps-avchd-fast-action-3-frame-gop-patch.224465/) has a 960 x 720 VGA mode. A [later one](https://www.dvxuser.com/threads/reliable-in-camera-playback-patch-v2-update-for-all-gh1-gf1.253719/) calls that GH1 only. A likely reason: on the
  GF1, VGA uses the coarse drive (600 lines), which none of these patches is said to change.
- PTool's author wrote in [Nov 2010](https://www.dvxuser.com/threads/gh1-firmware-research-volunteers-required.208082/page-148) that manual movies needed another way on the G2, as Panasonic seems to have taken out code that the GF1 still had. Very likely that
  is the movie P, A, S and M found here.
- [Open gate on the E-M5 III](https://github.com/nsud-dev/olympus-firmware-notes) (their `docs/features/open-gate.md`): only the method was used, which is to follow readout, window, encoder, playback and memory one by one.
- The public GF1 decompilation (14-cross-check.md) and the GM1/GM5 research have nothing on movies.
- Stock limits (2 GB, aperture only, sensor at 30 fps): [Cameralabs](https://www.cameralabs.com/panasonic_lumix_dmc_gf1/11/), [Imaging Resource](https://old.imaging-resource.com/PRODS/DMCGF1/DMCGF1VIDEO.HTM).

## Not known

- Whether photos can still be taken in C1: very likely not, as the shutter button starts a movie in Motion Picture P and one test decides for both. What the menus change there was not traced.
- Whether the H.264 encoder takes 1920 x 1080 on this body, and whether 24 fps could be had: the sensor has a program of its own for 25, so it may not be one number.
- Whether the looks reach AVCHD movies too (test 9 saw them in Motion JPEG).
- The stock GH1 1.32 image could be compared for its movie dial code. Not needed for this plan, and it would be a download.

Tools and the full decompiled text: `research/gf1/video/` (`fn.py show|grep|who`, `gf1.py refs|dump`, `dis.sh`), not in git.
