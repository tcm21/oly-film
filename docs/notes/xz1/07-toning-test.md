# XZ-1 camera test 8: toning

Prepared Dec 23, 2026. **Not run.** Steps: `flashtest/xz1/8-toning/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (10,168 bytes) | `52777caaaad69f180fa73c0918cad5fa70e2489aa31a61bafe9913f7127a157b` |
| New image `DCOLYMP/E0719999.BIN` | `36565fb8254c51893dea40a8bcd0eb98235400376f4a6031d63cfbbcb34fef71` |
| Fallback (on the camera now, test 7) | `c7a447072e5a30ec41fbd6af1c992c30c5d4ef79b1f719a5856ddcccbc3583e2` |

## What is new in `plugin/xzlook`

- **Toning** of the three looks that have it: Velvia (dark tones towards magenta), Ektachrome (dark tones towards blue), Kodachrome (light tones towards yellow).
  With it every look has all the parts it has on the E-P2 but grain. Per channel and level: [ep2/19-toning.md](../ep2/19-toning.md).
- The four default looks have no toning, so nothing changes without a `FILMFX.CFG`.
- **The log** also has the hook on the upload, the number of toned passes, the slowest toning, and two values of each table read back.

## How it works

- The formula is `filmlook`'s (`plugin/filmlook/toning.c`, unchanged). After the camera's curve upload (0x6ED38E70, new hook `img_curve_upload`) the three channel tables at 0x9B610400
  are written with the gamma curve (+0xE4) plus the look's tint, and the camera's mark at 0x60621DA8 is cleared, so the next pass loads the stock curve again.
- **Which look a pass has:** the E-P2's plugin has one look for everything; here the picture mode picks it and only the build knows. So each build notes its control block, mode
  and look, and the upload takes the note, once. This is safe because build (`FUN_6ed37257`) and upload (`FUN_6ed372cd`) are steps of one pass, with the same control block,
  and `img_exec` holds one semaphore around all of it (read in the C). A pass from another builder (modes 10 to 14, 16, 21 to 23, 28) finds no note, or one of another mode or control block, and stays stock.
- **The upload is the E-P2's** (read in the C): it sends +0xE4 only when it differs from the mark, Cross Process's three curves clear the mark, and the other way round. New on the
  XZ-1: a gamma curve made in RAM (0x60873DD0, Grainy Film) is always sent.

## Checked on the PC

- Simulator (`tests/test_xzlook.py`), stills and live view, with a stand-in that uploads as the C says: the three looks' tables are the gamma curve with their tint, once, also
  from one toned look to the next and at another gamma curve; Natural, Monotone and Portra 400 get the camera's own back; passes of other builders, of another mode or control block, and
  after a build without an upload are left alone; without a gamma curve the tables stay; Cross Process loads its own after a toned pass.
- Four broken versions (no control block check, no mode check, mark not cleared, note not taken) each fail that test.
- All four test parts pass. `olyfw --camera xz1 check`: the two loader edits and the plugin are in the image, everything else is stock.
- **Not shown on the PC:** that the tables are at 0x9B610400 on this camera (its own Cross Process code writes there, the address is the E-P2's), and the time it takes in live view and movies (the
  E-P2's hook took at most 2.3 ms).

## What to expect

Model, on photo 171 of test 7 (`python ../tools/xz1/toning_check.py`): the change by the toning in JPEG levels of 255, R G B, per fifth of the brightness range.

| Look | Darkest | 2 | 3 | 4 | Brightest |
|---|---|---|---|---|---|
| Velvia | 2.4 -1.5 2.1 | 4.1 -3.0 3.7 | 3.3 -2.8 3.7 | 2.0 -1.7 2.0 | 1.2 -1.0 1.2 |
| Ektachrome | -1.2 0.3 1.6 | -2.2 0.6 3.0 | -1.9 0.6 3.0 | -1.0 0.3 1.5 | -0.6 0.2 0.9 |
| Kodachrome | 0.2 0.0 -0.2 | 1.4 -0.1 -1.3 | 2.0 -0.2 -2.4 | 2.2 -0.3 -3.9 | 2.0 -0.3 -3.7 |

This is small, so it is measured, not judged by eye: one photo, developed on the camera by the flashed plugin and by the new one. The script takes the seven photo numbers and says how much of the
model's toning is in the photos (1: all).
