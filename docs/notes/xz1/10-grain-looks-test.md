# XZ-1 camera test 11: the looks with grain

Prepared Dec 24, 2026. **Not run yet.** Steps: `flashtest/xz1/11-grain-looks/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (15,536 bytes) | `316b38e81f31a18a37578a028f6890fa9d3eeab65adeb460be5d9dc18edbdbcb` |
| New image `DCOLYMP/E0719999.BIN` | `4c70304848606da11de426b1c08b9f693cf565783d19af0a57a1ca81d7b00f45` |
| Fallback (on the camera now, test 8) | `36565fb8254c51893dea40a8bcd0eb98235400376f4a6031d63cfbbcb34fef71` |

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
