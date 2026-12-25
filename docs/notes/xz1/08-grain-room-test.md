# XZ-1 camera test 9: is there room for the grain?

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 24, 2026. **Passed the same day: the JPEG heap has room in every photo but a RAW + JPEG sequence.** Steps: `flashtest/xz1/9-poolprobe/README.txt`. From the card as `FILMDEV.BIN`, nothing is flashed.

| File | sha256 |
|---|---|
| Plugin `poolprobe` as `FILMDEV.BIN` (5,156 bytes) | `0b9dbf862e9971e17d02988fd6f375be31680eac26f2083bbbc9860705b05b6a` |

## What it answers

Mixing the camera's grain texture into a colour photo needs room for a full picture and a strip of texture while the JPEG is made ([README](README.md), "Grain").
On the E-P2, RAW + JPEG left no room in the JPEG heap, and that decided how its grain works. So first, for JPEG, RAW + JPEG and sequences:

- Is one of the three places free: 7 blocks in a row in the JPEG heap, a run of 82 blocks in the filters' pool, or two raw frames side by side?
- How long do the passes of a Grainy Film shot take (the E-P2: 1.3 s in all, the mix 0.49 s), and where are its buffers?
- Is the still's IMG_CTRL always on the stack, and which passes does a photo have at ISO 800 and 1600?

## How it works

- `plugin/poolprobe` hooks `img_exec` only. Just before each pass of a still it reads the camera's marks: heap blocks, raw frames, pool blocks, and the free counts of
  seven other buffer classes that lie in the raw frames' memory. It writes nothing but its own memory and the log, and takes none of the camera's semaphores.
- Live view and movie passes (modes 8 and 9) are only counted. IMG_PARAM is read only in the modes whose handler reads it (the freeze of the E-P2's test 79).
- The log is written after 30 s without a photo (a sequence of 5 RAW + JPEG is about 85 MB, some 20 s on a slow card), and holds 240 passes, about 30 photos.
- `python plugin/poolprobe/decode.py FILMFX.LOG` prints a line for each pass, and for those that make a JPEG where there was room.

## Checked on the PC

- In the simulator, at the XZ-1's addresses: the marks are those from before the pass, the stock pass runs once with the same registers, rubbish pointers are not followed,
  a full list still lets passes through, and the log waits. All four test parts pass (695 tests).
- Not covered: the addresses of the marks come from the decompiled code only. If they are right, the log's `idle` line has 8 frames and 256 pool blocks free.

## Result (Dec 24)

**Passed.** `flashtest/xz1/9-poolprobe/result/`: PC240225 to PC240247 and the log. No freeze reported, all 23 JPEGs decode, and the RAW Data Edit (247) has the same pixels as
the camera's JPEG (227). The marks are the right ones: they follow the photos, and at rest all 8 frames and 256 pool blocks are free.

The memory just before the pass that makes the full-size JPEG:

| Photos | JPEG heap, of 16 blocks | Raw frames taken | Room |
|---|---|---|---|
| JPEG, single | 2 taken | 1 | heap, pool, two frames |
| JPEG, sequence of 5 | 2 to 4 taken | 8, seven for the last | **heap** |
| RAW + JPEG, single, ISO 200 to 1600 | 8 taken, 8 free in a row | 1 | **heap**, pool, two frames |
| RAW + JPEG, 3 taken fast | 8 taken, 8 free in a row | 1 or 2 | **heap**, pool, two frames |
| RAW + JPEG, sequence of 6: the first | 8 taken, 8 free in a row | 8 | heap |
| the second | all taken | 8 | **none** |
| the third to sixth | all taken | 4, then fewer | two frames |

- **7 blocks of the JPEG heap are enough** for all but the RAW + JPEG sequence. The E-P2's borrowed raw frames and the filters' pool are not needed for the rest.
  A JPEG takes 2 blocks here, a RAW's 3200 x 2400 preview is made first and its 6 stay taken. RAW + JPEG leaves one block to spare.
- **RAW + JPEG sequence:** the third to sixth found frames free because the shooting was over by then. In a longer one, fewer would.
- **Not seen: RAW Data Edit.** The list was full at 240 passes before it, and 29 were dropped. At rest just after, the heap was empty.
- **The passes of a photo:** 1 (measures, 0x2D70), then 0; 4 for the smaller picture. RAW + JPEG does the same for the preview first, **also in modes 1 and 0**, so the size has to
  tell them apart: 3648 x 2736 is the JPEG, 3200 x 2400 the preview. From the second photo of a sequence on there is mode 0 only. At ISO 1600 a mode 5 pass comes before each.
- **The stills IMG_CTRL is on the stack,** at 0x6076FA58 for the JPEG and 0x6076FA18 for the preview, in every photo.
- **Grainy Film** (243, 244): tiling 0.09 s and a copy 0.05 s for the first only, develop 0.14 to 0.15, **mix 0.37**, curve 0.09 to 0.10, encode 0.30 in two calls. Weights 0x100 and 0x100, the
  picture in the filters' pool, the mix in 6 heap blocks, as read in the code. The pool stays taken after it.
- **Time for a look with grain:** the camera's own two calls take 0.31 to 0.34 s. Develop, mix, curve and encode take about 0.9 s, so 0.6 s more, plus loading and widening
  the texture (not measured; the whole detour is 1.2 s on the E-P2).
