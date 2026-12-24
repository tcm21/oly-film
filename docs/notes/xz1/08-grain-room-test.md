# XZ-1 camera test 9: is there room for the grain?

Prepared Dec 24, 2026. **Not run yet.** Steps: `flashtest/xz1/9-poolprobe/README.txt`. From the card as `FILMDEV.BIN`, nothing is flashed.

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
