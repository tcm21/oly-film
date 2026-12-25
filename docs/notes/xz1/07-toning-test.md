# XZ-1 camera test 8: toning

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 23, 2026. **Both parts passed (Dec 24): it is flashed.** Steps: `flashtest/xz1/8-toning/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (10,168 bytes) | `52777caaaad69f180fa73c0918cad5fa70e2489aa31a61bafe9913f7127a157b` |
| New image `DCOLYMP/E0719999.BIN` | `36565fb8254c51893dea40a8bcd0eb98235400376f4a6031d63cfbbcb34fef71` |
| Fallback (on the camera before, test 7) | `c7a447072e5a30ec41fbd6af1c992c30c5d4ef79b1f719a5856ddcccbc3583e2` |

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

## Result of part A, steps 1 to 6 (Dec 23)

**Good.** Steps 7 and 8 are below. `flashtest/xz1/8-toning/result/a/`: PC230201 to PC230214 and the log.

- **Log:** hooks 0/0/0, five settings lines read, nothing refused. Velvia, Ektachrome and Kodachrome were toned in every build with the look, stills and live view (at ISO 200 and 1600);
  Natural never. The values read back from the tables are the tinted ones (Velvia 356 -> 371 345 371), so **the channel tables are at 0x9B610400 on the XZ-1 too**, and can be read.
- **RAW Data Edits of photo 201** (`python ../tools/xz1/toning_check.py 201 202 203 204 205 206 207`), mean difference to the model in Oklab x 100:

  | Copy | Look | Model with toning | Without |
  |---|---|---|---|
  | 205 | Velvia | 0.33 | 0.84 |
  | 206 | Ektachrome | 0.26 | 0.38 |
  | 207 | Kodachrome | 0.34 | 0.49 |

  With toning the difference is as small as for looks without any (copies 202 to 204: 0.24 to 0.36). The colour part of the toning fits the model's at 0.8 to 0.9 of its size; the
  model's own error is of the same order as the rest.
- **No before and after pair:** copies 202 to 204 are Teal Orange, Portra 400 and Reggie Portra, the default looks, so `looks/FILMFX.CFG` was not in use for step 2. The script's
  "photos" lines for this set therefore compare different looks and mean nothing. The comparison with the model above does not need them.
- **Art filter** (213, Grainy Film): black and white as it should be, no tint. The Natural photo after it (214) has no toned build in the log.
- **Slowest toning 53 ms**, once or more, between the first report and the last photo; before that at most 2.3 ms, as on the E-P2. It is wall time, so another task most likely broke in while photos
  were taken; not shown. If it happened in a movie it could cost a frame: the movie of step 8 is the check.
- **The camera went to sleep** during step 4 (the author's report). The log has one start and goes on after it, with toned live view and photos, so the plugin was still working. The camera's own
  sleep setting is the likely reason; the log does not show sleep.

## Result of part A, steps 7 and 8 (Dec 24): part A passed

`result/a/`: movie PC240215.AVI, burst PC240216 to PC240218.

- **Movie** (`tools/xz1/movie_check.py`): 618 frames at 30 a second, all there and decode, none repeated; sound and picture are both 20.60 s long. So the toning costs no frame here.
  The largest step in brightness is 9.9 of 255 (test 7: 0.75), at frame 76: the camera was swung from a dark monitor to a white keyboard, and the frames around it show just that. No frame differs from
  both its neighbours in colour by more than 1.2.
- **Burst:** three photos in one to two seconds, all saved.
- **The burst is Velvia, not the default Teal Orange** (`tools/xz1/raw_look.py`, from the RAW files): difference to the model 0.76 to 0.80 for Velvia, 1.53 for Teal Orange. The same
  check names the right look for the six photos of step 5 with a known one. The movie, a minute earlier, has no RAW, so its look is taken to be the same.
- The 53 ms of step 5 was not seen again, but without the log it would show only as a lost frame.

## Result of part B (Dec 24)

**Flashed, passed** (the author's report and the photos). `result/b/`: PC240219 to PC240224, no log. Differences to the model from the RAW files (`tools/xz1/raw_look.py 219 220 221 222 223 224`):

| Photo | Settings | Look it should have | Difference | Without its toning |
|---|---|---|---|---|
| 219 | no file on the card, Vivid | Teal Orange | 0.80 (the closest look) | |
| 220 | Natural | the camera's own | 0.47 (the closest) | |
| 221 | Flat | Portra 400 | 0.57 (Reggie Portra 0.56) | |
| 222 | Portrait | Reggie Portra | 0.53 (Reggie Superia 0.51, Portra 400 0.64) | |
| 223 | `looks/FILMFX.CFG`, Vivid | Velvia | 0.48 (the closest) | 0.89 |
| 224 | Portrait | Kodachrome | 0.49 (the closest) | 0.69 |

- **The toning is in the flashed plugin:** 223 and 224 are as close to the model as photos 208 and 211 of part A (0.50 and 0.52).
- For 221 and 222 the check only narrows it to the soft negative looks: they are too alike here (exposure is left free) to tell apart.

The image on the camera is now `36565fb8...`: use it as the fallback of the next flash (`flashtest/xz1/8-toning/DCOLYMP/E0719999.BIN`).
