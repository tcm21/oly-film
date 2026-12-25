# XZ-1 camera test 13: the menu's choices are kept over power-off

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 24, 2026. **Both parts passed the same day; the image is on the camera.** Steps: `flashtest/xz1/13-kept-choices/README.txt`. Part A runs the plugin from the card, part B flashes it (done with the author's go-ahead after A).

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (19,796 bytes) | `ef44f96a41c0a4873b90c1107b5d5db3323b707eb96c8106977fbd4d031b0dd7` |
| New image `DCOLYMP/E0719999.BIN` | `10bb6a6aa26a69a2e96349f542cfd20a5a62094b9ade95319dfd1eebbc64fb9e` |
| Fallback (on the camera before, test 11) | `4c70304848606da11de426b1c08b9f693cf565783d19af0a57a1ca81d7b00f45` |

## What is new (`plugin/xzlook/saved.c`)

- **Look and grain of each mode are kept at power-off**, in 16 bytes in the unused tail of the block in which the camera keeps its own settings ([11-menu-map.md](11-menu-map.md), "Where the choice is kept"). The camera writes them to flash
  with its own settings; the plugin writes no flash. No camera setting is used for it.
- **`FILMFX.CFG` wins when it changes:** the record holds the looks and grain the file gave when the choice was made. With another file it does not count, until the next choice in the menu, which then replaces it. Without a file the defaults
  count as the file; they are the same as the usual one.
- A look the menu no longer offers (`xzlook.menu1` to `menu11` changed) falls back to the file's.
- "Kodachrome 64" is "Kodachrome" in the menu.

## Checked on the PC

- **With the camera's own code that starts, saves and loads the settings** (`tests/test_xzsaved.py`, simulator): from an empty flash, a choice alone makes the camera write that block once and whole; after losing the RAM it is there again,
  with the camera's Picture Mode; no change, no write; a damaged record or block gives the file's looks; a block that is not as expected is left alone. Only the flash task, the interrupt switch and debug text are stand-ins.
- In the stock image: the camera's values end at +0xCA82 of 0x10000, and no address behind them is anywhere in the main code.
- Faults put in on purpose: 8 of 10 found; the other two change nothing that can be seen (another free place in the tail; a look that is the file's anyway).
- **Not covered on the PC (part A did):** that the camera has loaded its settings when the plugin starts (the log says so: "choices kept", 3 = no place), and that a normal power-off saves this block even when none of the camera's own settings changed (step 6 of part A). If step 6 fails and step 4 passes, the place is right and only
  the trigger is missing: look for a "settings changed" mark near the callers of `FUN_6edde8e1`.
- In the log, "choices kept" should be 0 at the first start, 1 in steps 4 to 6 and 8, 2 in step 7.

## Result of part A (Dec 24)

**Passed.** `flashtest/xz1/13-kept-choices/result/a/`: PC240321 to PC240323 with their RAWs, and the log of six starts. The author: nothing unusual.

| Start | "Choices kept" | Looks (Vivid, Natural, Flat, Portrait) | Grain |
|---|---|---|---|
| first | 0 none | Teal Orange, Off, Portra 400, Reggie Portra | 3 3 3 3 |
| step 4 | 1 found | Velvia, Tri-X, Portra 400, Reggie Portra | 1 3 3 0 |
| step 5, battery out | 1 | the same | the same |
| step 6, only Vivid's grain changed | 1 | the same | **2** 3 3 0 |
| step 7, the other file | 2 | Teal Orange, Off, Gold 200, Reggie Portra | 3 3 3 3 |
| step 8, the first file again | 1 | Velvia, Tri-X, Portra 400, Reggie Portra | 2 3 3 0 |

- **A change of ours alone is saved at a normal power-off** (step 6), and the camera has its settings when the plugin starts (never 3).
- The photos have the look and the grain of their page (Velvia with Low, Tri-X with High, Velvia with Standard). No step, hook or table failed.

## Result of part B (Dec 24)

**Passed.** Flashed by the author. `flashtest/xz1/13-kept-choices/result/b/`: PC240324 to PC240327 with their RAWs, ISO 200, and the movie PC240328. No log.

| Photo | Page, as the author set it | Look by the model (Oklab error x 100; next best) | Grain on the bare wall (slope on the texture) |
|---|---|---|---|
| 324 | Velvia, Standard | Velvia 0.47 (1.47) | 0.25 |
| 325 | Kodachrome, Low | Kodachrome 0.53 (1.01) | 0.09 |
| 326 | Portra 400, High | Portra 400 0.48 (0.97) | 0.49 |
| 327 | Reggie Portra, Standard | Reggie Portra 0.41 (0.65) | 0.19 |

- Part A's photos on the same scale, whose levels the log gives: Low 0.10, High 0.50, Standard 0.24. So each photo has its own page's look and grain.
- The movie: 100 frames, all decode, no jump in brightness or colour.
- The author: the choices were still there after switching off and on with the flashed image, and the camera seems to start as fast as before (not timed).
