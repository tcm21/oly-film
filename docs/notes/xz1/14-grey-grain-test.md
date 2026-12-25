# XZ-1 camera test 14: Grain is grey while Film Look is Off

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 24, 2026, **both parts passed the same day; the image is on the camera**. Steps: `flashtest/xz1/14-grey-grain/README.txt`. Part A runs the plugin from the card, part B flashes it (done with the author's go-ahead after A).

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (19,876 bytes) | `70fb165822422ad769893ac6d1b29702b688eb00084babc834bc7567da7680a0` |
| New image `DCOLYMP/E0719999.BIN` | `18b8fcdccda0aa9063c872acb6e8c36cbc35f4be76db19ee7f51d93a41cddd48` |
| Fallback (on the camera before, test 13) | `10bb6a6aa26a69a2e96349f542cfd20a5a62094b9ade95319dfd1eebbc64fb9e` |

## What is new (`plugin/xzlook/menu.c`)

- Grain never did anything without a look; now the menu says so (the author, Dec 24). On a page with Film Look Off the Grain row is grey and the cursor passes over it. **The level is kept** and shown in grey; it counts again with the next look.
- How the camera greys a row: [11-menu-map.md](11-menu-map.md), "Grey rows".

## Checked on the PC

- With the camera's own menu code (`tests/test_xzmenu.py`, simulator): grey on the pages without a look only, back with a look, the level unchanged, the cursor passes over it both ways, the camera's own rows as before. 7 of 7 faults put in on purpose were found.
- **Not covered:** the grey colour on the screen, that the page is filled again after the list of looks closes (read in the code: `FUN_6f13058b` is what puts new values into the page; the other writer on that way, 0x6F113869, changes a redraw mark only), and where the cursor stands when a page is opened (step 7):
  the OK key does not look at the grey mark, so on a grey Grain it would open the list. That would do no harm.

## Result of part A (Dec 24)

**Passed.** The author: everything went as expected. `flashtest/xz1/14-grey-grain/result/a/`: PC240333 and PC240334 with their RAWs, a phone photo of the screen, the log of two starts.

- On the screen (page of Natural, Film Look Off): Grain and its level, Low, are grey, the other rows white. The arrow at the end of the row stays white.
- Log: the rows and hooks in place, choices found at both starts. After 15 steps in the menu: Teal Orange with Standard, Off with High, Portra 400 with High, Reggie Portra with Standard; the same after switching off and on, so the level under Off is kept.
- Photos: PC240333 (Off) has no grain and the camera's own matrix, PC240334 (Teal Orange, Standard) has grain in all 20 rows measured.

## Result of part B (Dec 24)

**Passed.** Flashed by the author. `flashtest/xz1/14-grey-grain/result/b/`: PC240335 and PC240336 with their RAWs, ISO 200, two movies. No log.

- PC240335 is Teal Orange by the model (Oklab error x 100: 0.72, next best Ultramax 0.86) with grain in all 20 rows measured; PC240336 is stock (0.61, next best 0.83) without grain. These are part A's choices for Vivid and Natural.
- The movies: 121 and 56 frames, all decode. One brightness step of 5.5 levels in the first is the camera being moved.
- Not said by the author: whether the Grain row is grey with the flashed image too (part A showed it for the same plugin from the card).
