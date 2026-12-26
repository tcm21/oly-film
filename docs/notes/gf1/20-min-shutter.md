# GF1: a minimum shutter speed for ISO AUTO

Dec 26, 2026. The author's question: can the GF1 have a minimum shutter speed in auto ISO? Read from the 1.22 firmware and run in the simulator. **Since Dec 26 in `gf1fw` and `looks/gf1.toml`, on, and since image 0x40 on the camera: GF1 test 23 passed ([18-done.md](18-done.md), item 13).** *Read*: in the code. *Simulator*: Panasonic's own metering functions ran. *Seen*: in photos.

## Answer

**Yes.** The camera already has one, fixed at 1/30 s and faster for long lenses. A hook of 6 bytes and about 70 bytes of code make it any faster speed, in P and A with ISO AUTO or INTELLIGENT ISO only. Panasonic's menu row MIN. SHTR SPEED is still in the REC menu, switched off, and can be made to set it: that works in the simulator too.

## What the camera does now

- `FUN_7bc56c78` picks a program by shooting mode, flash and ISO setting: an entry of three words, {shutter, ISO from, ISO to}. P with ISO AUTO is at file 0x61A4DE, A at 0x61A536, INTELLIGENT ISO at 0x61A50E: 0x500 (1/30, in 1/256 stop), ISO 100 to 400. (*read*)
- `FUN_7bc5f553` uses it: if the scene asks for a slower shutter than the entry's, the shutter stays there and the ISO goes up. When the ISO is at its limit, the shutter gets slower after all, so no shot is underexposed for it. (*read, simulator*)
- **ISO LIMIT SET** (0x74276E41; 21 is OFF) replaces the 400. With OFF, ISO AUTO stops at 400 and INTELLIGENT ISO at 800. (*read, simulator*)
- **The 1/30 already follows the focal length:** three shifts are looked at and the largest is added. 0x742839D6 is log2(focal length / 45), from 45 mm up, in 35 mm terms (0x74275FF8); 0x742839D8 is for some scene modes; **0x742839DA is always 0** and only `FUN_7bc5f553` reads it. (*read*)
- So stock's minimum is 1/30 to 45 mm (35 mm terms), 1/64 at 90, 1/142 at 200, 1/284 at 400: slower than one over the focal length. (*simulator*)
- **Photos of the author's camera agree** (*seen*; maker note tag 0x3C, the ISO setting, says AUTO: 65535). 24 mm in 35 mm terms, f/3.5: 1/30 at ISO 320 (P1050154, 155, in P) and 1/30 at ISO 250 (P1050112 to 114, My Color, which has the same entry).
  In less light, in P, ISO 400 and 1/13 (P1050152, 153): the limit reached, then a slower shutter.

## The change

At 0x7BC58ED0 (file 0x568ED0) `movhu d0,(0x742839da)`, 6 bytes, `fc 83 da 39 28 74`, writes that 0. A `calls` of the same length goes to new code, which writes the wanted speed there instead (0x100 for 1/60, 0x200 for 1/125, 0x300 for 1/250) and 0 in every other case.

**When it writes the speed:** shooting mode 0x74276BC8 is 0x0B (P) or 0x10 (A); ISO setting 0x74276C24 is 0 (AUTO) or 1 (INTELLIGENT ISO); 0x74275E88 & 8 is 0 (no flash); 0x74276E8A is 0 and 0x74275AD0 is not 5 (no movie). d0 and d1 are free there.

As the largest shift wins, the result is the faster of the wanted speed and Panasonic's own for the lens. It cannot be slower than 1/30; that would need the entries themselves.

P mode, 24 mm (35 mm terms), f/3.5, ISO LIMIT 1600 (*simulator*; the light falls by a stop a line):

| Stock | Minimum 1/60 | Minimum 1/125 | Minimum 1/250 |
|---|---|---|---|
| 1/113, ISO 100 | 1/113, ISO 100 | 1/128, ISO 113 | 1/256, ISO 226 |
| 1/59, ISO 100 | 1/64, ISO 109 | 1/128, ISO 218 | 1/256, ISO 436 |
| 1/32, ISO 109 | 1/64, ISO 218 | 1/128, ISO 436 | 1/256, ISO 872 |
| 1/32, ISO 218 | 1/64, ISO 436 | 1/128, ISO 872 | 1/233, ISO 1587 |
| 1/32, ISO 436 | 1/64, ISO 872 | 1/116, ISO 1587 | 1/116, ISO 1587 |
| 1/32, ISO 872 | 1/58, ISO 1587 | 1/58, ISO 1587 | 1/58, ISO 1587 |

- The exposure is the same as stock's within 0.01 stop. A is the same with its set aperture. A minimum of 1/30 gives stock exactly.
- **Nothing else changes** (minimum 1/125, limit 1600, light over 11 stops): every other shooting mode number from 0 to 0x48, with ISO AUTO and INTELLIGENT ISO; a set ISO; the flash; movies on C1.
- INTELLIGENT ISO has a rule of its own that goes up to 1/125 when the subject moves. In the simulator, without a picture to see movement in, it always did, so what a minimum adds there was not measured.
- **Not covered by the simulator:** the lens and the light are made up, and only the steps for half press and for the shot ran. The step that may correct the ISO after them (`FUN_7bc5deb2`) was read, not run.

**What to know when using it**

- **With ISO LIMIT SET on OFF it does little** (without the change [below](#iso-limit-set-at-off-up-to-iso-3200)): at ISO 400 the shutter falls below the minimum soon. Set the limit to 800 or 1600.
- **P chooses the aperture first,** and does not know about the minimum. With a slow zoom and 1/250 the ISO goes up while the lens is still a stop or so from wide open (f/5.0 at ISO 113, up to f/3.6 at ISO 226). With 1/125 it starts at f/4.0, with 1/60 only wide open, and a f/1.7 lens is wide open in all three.
  Writing the same shift to 0x742839D4 cures it but opens the aperture in bright light too (1/902 at f/3.6 in place of 1/285 at f/6.3). Better left alone.

## Without new code

- **By focal length: two bytes.** The 45 stands at file 0x568DBE and 0x568DD1. A smaller number makes the minimum faster for all lenses at once (*simulator*, P, f/3.5):

  | 35 mm terms | 45 (stock) | 30 | 20 | 15 |
  |---|---|---|---|---|
  | 28 mm | 1/32 | 1/32 | 1/45 | 1/60 |
  | 40 mm | 1/32 | 1/43 | 1/64 | 1/85 |
  | 90 mm | 1/64 | 1/96 | 1/144 | 1/192 |
  | 200 mm | 1/142 | 1/213 | 1/320 | not reached |

  30 is about one over the focal length, 15 about one over twice that. But the same number also moves P's aperture, with a set ISO too, and it is not limited to P and A (*read*).
- **The entries' 1/30:** one word for each mode, but the shift by focal length comes on top, and P's entry also serves other modes. Not recommended.

## Panasonic's menu row

**MIN. SHTR SPEED is still in the REC menu, switched off, and can be made to work** (*simulator*: the camera's own code draws it, opens it, stores the choice and meters with it).

What stock has left (*read*):

- Text 0x1F6, in all languages, an icon, and item 0x10 in the REC menu's list, between MIRROR UP and COLOR SPACE, with state 1. State 3 is a row in use, 2 is greyed, 1 is not shown.
- Nine values, 1 and 3 to 10 (file 0x4D2CD8), without names: its entry in the item table (file 0x3759FC) points to an empty list.
- No code for it: the functions that open a row, store its choice and show its value send item 0x10 to their "nothing to do" exits. Turning the row on alone gives a row that does nothing.

| File | Stock | New | What |
|---|---|---|---|
| 0x4D26CA | `01` | `03` | The row is shown |
| 0x039463, 0x039479 | `7f` | `10` | `FUN_40039445` greys ISO LIMIT SET outside P, A and S, and then an item 0x7F that this menu does not have: now our row |
| 0x375A00 | 0x7412500C | our list | The names of the values, 16 bytes each: value, text, kind (2 a picture, 4 text), colours |
| 0x368CD4 | 0x4003E1E6 | our code | Jump table of `FUN_4003e042`: the value the list opens at |
| 0x368F08 | 0x4003EEAE | our code | Jump table of `FUN_4003e8ab`: stores the choice |
| 0x3780BC | 0x40085E31 | our code | Jump table of `FUN_40085a03`: the value shown in the row |
| 0x07DB98 | `mov` and more | a jump | `FUN_4007db98`, for the names of the speeds. With the looks in the image too, our code comes first and hands on to theirs |
| 0x568ED0 | `movhu` | `calls` | The metering, as above, with the speed from the choice |

- **The nine values:** OFF, 1/60, 1/80, 1/100, 1/125, 1/160, 1/200, 1/250, 1/500. OFF is stock's rule (1/30, faster for long lenses).
- **In the row the speed is short, "125":** "1/125" runs into the row's name, which is up to 180 pixels wide. The list has it in full. It fits in all 24 languages.
- **Kept** in one byte of the free part of the settings, 0x74003CA8 (the picked looks use the first 44 from 0x74003BA4, [16-card-looks.md](16-card-looks.md#kept-over-power-off)). 0, as it is now, or any other number counts as OFF.
- `FUN_40085a03` ends with `retf`, which returns by a register: code reached from its table must not use `calls`.

Tested in the simulator:

- From COLOR SPACE up to the row, open, down to 1/125, set, open again at 1/125; the end of the list; a spoilt byte opens at OFF. The row also comes up in MY MENU's list of rows used last.
- In use in P, A and S, greyed in M, iA and a scene mode. In S the choice does nothing, as the shutter is set by hand.
- Each speed holds in P with ISO AUTO; OFF meters as image 0x3F does. S, M, iA, a set ISO, the flash, movies, sport and My Color meter as before with 1/125 picked.
- 13 other views of the menu, in English and Japanese, are the same to the pixel.

*Seen* (test 23): the row sets the speed, 1/60, 1/125 and 1/500 tried. The choice is there after switching off and on (the author). *Still open:* everything about real buttons and timing: the steps were called one by one. Whether RESET in the SETUP menu clears the choice was not traced. The page's title came out as SETUP in the simulator, for other rows and image 0x3F too: a part of the state that the test does not set.

## In the code

`min_shutter = true` under `[iso_auto]` in `looks/gf1.toml` puts the menu row and its metering in the next `gf1build`; `gf1fw patch --min-shutter` does it alone. On since image 0x40 (Dec 26, the author said to).

**Image 0x40**, sha256 `b7a70fc5...919a30`, `out/gf1/slots-0x40/`: 0x3F and this change, nothing else but the build number. The camera test, passed: `flashtest/gf1/23-min-shutter-0x40/`.

- `lumixfw/shutter/` (`shutter.S`, `link.ld`): 670 bytes, in nine places of Panasonic's and in blank flash at file 0x50F000, past the looks. Its bytes are in `shutter/code.txt`; `uv run python -m lumixfw.minshutter` makes them again (toolchain), a test compares.
- `lumixfw/minshutter.py`: goes with the looks on the dial, or without. `gf1fw` takes the change whole, with its exact bytes, and the kind for the looks only with them.
- Tests: `tests/gf1/test_gf1_shutter.py`, for the above but MY MENU (seen in the first trials only), on Panasonic's image and on one with looks.
- Not done: a speed fixed in the image without the menu, and the two bytes for the focal length. The menu makes them needless.

The changed code runs whenever the camera meters, live view included, as the exposure shift of [14-cross-check.md](14-cross-check.md).

**Not tried on the camera:** a long lens, S with ISO AUTO, MY MENU, the other speeds, Japanese.

## ISO LIMIT SET at OFF: up to ISO 3200

The author, after test 23: OFF should mean no limit, so the highest ISO the camera has, 3200. Panasonic stops at 400 there (800 with INTELLIGENT ISO). **Since Dec 26 in `gf1fw` (`--iso-max`) and `looks/gf1.toml` (`off_is_max` under `[iso_auto]`), on, and in image 0x41, which is built but not flashed: right in the simulator only.**

- **How:** the limit is an ISO number (kept in 0x74001D0F, metered from 0x74276E41): 8, 11, 14, 17 are 200 to 1600, 21 is OFF, and 20 would be 3200, which the menu leaves out but the metering takes. `FUN_7bc56c78` reads it at 0x7BC58F5D, 0x7BC58F89 and 0x7BC5900F. Each read, 6 bytes, becomes a `calls` to 63 bytes at file 0x50FF00, which give 20 for OFF. The setting itself stays OFF, so the menu is as before.
- **Where:** P, A and S, with ISO AUTO and INTELLIGENT ISO, where the menu offers the limit. Not with the flash, in movies or in any other mode: `0x400185D5` tells iA and others OFF whatever is set (*read*), and they keep Panasonic's 400.
- *Simulator:* OFF meters exactly as a limit of 3200 does, with a minimum shutter speed and without. In less light the ISO goes on to 3200 at the same exposure, and only then does the shutter get slower. Limits of 200 to 1600, a set ISO, the flash, movies and all other modes are the same to the bit.
- **To know:** where OFF gave a slow shutter at ISO 400, it now gives 1/30 and up to ISO 3200. For the old way, on a tripod say, set the limit to 400.
- `lumixfw/isomax.py`, `lumixfw/isomax/` (`isomax.S`, `link.ld`; `uv run python -m lumixfw.isomax` makes `code.txt`); tests in `tests/gf1/test_gf1_shutter.py`.
- **Image 0x41**, sha256 `3e467df8...43e78f`, `out/gf1/slots-0x41/`: 0x40 and this change, nothing else but the build number. Until it has passed, `gf1build --check` says "different from image 0x40"; with `off_is_max = false` it gives 0x40. The camera test: `flashtest/gf1/24-iso-off-3200-0x41/`.
- Not done: "3200" as a further choice in the list. It works in the simulator (`research/gf1/minshutter/run9.py`), but needs a text of ours, and OFF does the same.

## Tools

The first trials, `research/gf1/minshutter/` (not in git): `hook.S`, `probe.py` (the camera's order: meter with `FUN_7bc56c78(4)` and `FUN_7bc5dd13`, then the shot with `FUN_7bc56c78(5)` and `FUN_7bc5d9f8`), `run1.py` to `run3.py`; for the menu `menu.S`, `menutrial.py` (puts it into image 0x3F, in memory only) and `run4.py` to `run7.py`. `sh go.sh run1.py` runs one. `research/gf1/video/menu.py` has the menu's texts.
