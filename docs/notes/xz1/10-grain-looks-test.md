# XZ-1 camera test 11: the looks with grain

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 24, 2026. **Both parts passed the same day: it is flashed.** Steps: `flashtest/xz1/11-grain-looks/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (15,536 bytes) | `316b38e81f31a18a37578a028f6890fa9d3eeab65adeb460be5d9dc18edbdbcb` |
| New image `DCOLYMP/E0719999.BIN` | `4c70304848606da11de426b1c08b9f693cf565783d19af0a57a1ca81d7b00f45` |
| Fallback (test 8, on the camera before) | `36565fb8254c51893dea40a8bcd0eb98235400376f4a6031d63cfbbcb34fef71` |

## What is new in `plugin/xzlook`

- **Grain** (`grain.c`, the code of test 10, moved here from `plugin/xzgrain`, which now includes it): full-size photos with a look, up to ISO 800, also RAW Data Edit.
  `xzlook.grain = off / low / standard / high` in `FILMFX.CFG`; **high is the default** (the author, Dec 24).
- **No look, no grain**, as on the E-P2: Natural (unless a look is set for it), Monotone, art filters and scene modes stay the camera's own. The picture mode is read from IMG_PARAM +0x67 before
  the photo is developed; the camera turns it into the work block's number with the table at 0x6EE62764.
- **Two borrowed raw frames when the JPEG heap has no room** (RAW + JPEG taken fast, test 10: one block short). The E-P2's way with three differences:
  - the camera counts the free frames, so our two are taken off that count;
  - only frames 1 to 4: 5 to 8 are also the art filters' pool, whose allocator marks them itself under another semaphore and reports an error when one is taken;
  - seven other buffer classes in the same memory have to be at rest, not four.
  At least 5 of the 8 have to be free, so the shutter keeps 3. They are marked under the semaphore the shutter's calls hold (id at 0x6ECF7AD2: `FUN_6ed64939` takes frames, `FUN_6ed64a74` gives them back)
  and given back before the photo ends, whatever happens.

## Checked on the PC

- In the simulator: test 10's checks; eleven arrangements of taken frames, each other class in use, each step failing with frames held, a frame the shutter takes meanwhile; the grain by picture mode.
  Seven faults put in on purpose were all found. All four test parts pass (701 tests). `olyfw check`: the two loader edits and the plugin are in the image, all else is stock.
- Not covered: whether frames are free when it matters. A photo that finds none is the look without grain.

## To look at in the result

- Step 3: the log's "frames" lines, the grain of each photo, and every RAW whole.
- Steps 7 and 10: the same RAW with and without grain, by `tools/xz1/grain_check.py`; Velvia also shows whether the toning and the grain get on.
- The whole plugin is now 15.5 KB. The movie: no frame lost.

## Result of part A (Dec 24)

**Passed.** `flashtest/xz1/11-grain-looks/result/a/`: PC240275 to PC240308 and the log; crops in `compare.png` beside it. No step failed, no freeze reported, all files are there.

- **Looks and grain get on.** The same RAW developed with and without grain (`tools/xz1/grain_check.py`): strength 0.98 to 0.99 of the computed grain, correlation 0.91 to 0.92, the same in every 72-row band, colour
  within 0.1, brightness 15 to 190 within 0.5, for Velvia (with toning), Portra 400 and Reggie Portra (with its Highlight). Natural has none.
- **The borrowed raw frames work:** six photos (282, 283, 284, 291, 292, 296) got their grain in them, at the same strength, and the frames were given back each time. All 18 RAWs decode and show the same scene (64-pixel block
  means, median difference 0.003 at most, no row off by more than 1.5%).
- **Movie** (307): 754 frames at 30 a second, all decode, none repeated. The largest step in brightness is a hand coming off the lens.
- ISO 1600 (298) and 1280 x 960 (299): no grain, as meant. RAW Data Edit has it.
- **A sequence:** the photos after the first come with one encode (0.85 to 0.98 s each).

**Two gaps:**

1. **Four photos found no room though 5 or 6 raw frames were free** (280, 281, 290, 295): the second, sometimes the third, of RAW + JPEG taken fast. Of the first four frames two were taken, and the two free ones
   were not side by side (marks 06, 05, 0E). Frames 5 to 8 were free each time, or 4 and 5: allowing them would have given room to all four.
   A photo already holds a frame of its own among these 8, and a sequence takes all 8, so the camera has to cope with that when it goes to an art filter or a movie; ours are held only while the photo holds its own.
2. **A photo without grain in a sequence after one with it is compressed too hard** (290: 1.7 MB, quality number 51 taken over from the photo before). Fix: for such a photo, ask the camera's loop for a measuring pass
   first (mode 1, +0x8E = 3, as for the first photo).

## Result of part B, the flash (Dec 24)

**Passed.** `flashtest/xz1/11-grain-looks/result/b/`: PC240309 to PC240316, all ISO 200, no `FILMFX.CFG` on the card.

- Vivid (309), Flat (311, 313 to 316) and Portrait (312) have the grain; Natural (310) has none. So the flashed plugin runs, with HIGH as its default.
- There is no log and so no seed. `tools/xz1/grain_find.py` finds the texture without one: a grain row is one run of 3648 texture bytes. In the seven photos all 20 rows tried match (peak 23 or more standard
  deviations), in Natural none does (5). The strength is that of test 10's HIGH photos (gain 0.29 to 0.35; HIGH there 0.30 to 0.36, STANDARD 0.14 to 0.16).
- All four fast photos (313 to 316, over about 4 seconds) have grain, and none is over-compressed (4.2 MB each). Only the JPEGs were copied, so whether these were RAW + JPEG is not known; the two gaps above stay open.
- Not reported either way: how fast the camera starts.
