# XZ-1 camera test 10: the camera's own grain in colour photos

Prepared Dec 24, 2026. **Not run yet.** Steps: `flashtest/xz1/10-grain/README.txt`. From the card as `FILMDEV.BIN`, nothing is flashed.

| File | sha256 |
|---|---|
| Plugin `xzgrain` as `FILMDEV.BIN` (8,904 bytes) | `9534512e80007b5812a20f626326dc1c6698d939fb25d3a88d5697159f26c53e` |

## What it does

- `plugin/xzgrain/grain.c` is the E-P2's flashed grain code (`plugin/filmlook/grain.c`) with the XZ-1's sizes and addresses: develop to memory, a strip of Grainy Film's texture from flash, mix,
  a curve that takes the texture's mean brightness off, encode. The weights (0x20, 0x40, 0x80) and curves are the same file, `plugin/filmlook/grain_curves.h`; the E-P2's plugin still builds
  byte for byte as flashed.
- The camera's own colours, no looks: so the photos without grain are the reference, and only one thing is new.
- **Strength by turns**, off first, for full-size stills up to ISO 800. `xzgrain.level = off / low / standard / high / cycle` in `FILMFX.CFG` fixes it.
- **Everything else is the camera's own photo:** no 7 heap blocks free in a row (a RAW + JPEG sequence, [08](08-grain-room-test.md)), another size, ISO above 800, or a step that fails. The raw is never touched.

## Not as on the E-P2

- The stills IMG_CTRL is on the task's stack, so a still is known by mode 0 or 1 and 3648 x 2736. The RAW's preview has the same modes and 3200 x 2400: it gets no grain.
- 7 heap blocks, no raw frames borrowed. The larger room allows 6 curve passes of 456 rows, not 21 of 144. 38 mix passes of 72 rows.
- The mix request has a flags word (+0x10), so all after it is 4 bytes further on.
- **One more semaphore:** the XZ-1's stills code holds one (id at 0x6ECF7ACC) around the JPEG passes and nearly every other stills pass; the E-P2 has none there. Our steps run inside it, so it is held for
  about a second, not 0.3 s. Read in the code, that cannot hang: it is taken before our heap blocks and given back after them, so nobody who holds it can be waiting for them, and those who hold the heap's or
  the image's semaphore do not take it. The task at 0x6F08EBFA (priority 4, makes smaller pictures) waits longer. If the camera freezes in a sequence, look here first.
- Stack: the stills task has 0x1700 bytes and is about 0x400 deep at `img_exec` (its top, 0x6076FE1C, from test 9's IMG_CTRL address and the frames of the six functions above it), so some 4.8 KB are left. On
  the E-P2 the same code runs in a task with the same 0x1700 bytes.

## Checked on the PC

- In the simulator, at the XZ-1's addresses, with the E-P2's checks: every byte the sampled rows should have, each step failing, no room, cancel, ten encodes, a sequence, another size, ISO above 800,
  RAW + JPEG's preview, nothing written past the 7 blocks. Seven faults put in on purpose were all found. All four test parts pass (701 tests).
- Not covered: the hardware. The texture's flash address is the firmware's own (block header), and a wrong one gives a photo without grain ("step 3 failed").

## To look at in the result

- Grain by strength, against the texture worked out from the logged seed; mean colour and brightness against the photo without; JPEG block edges.
- The times: about 0.9 s of passes and the texture's loading, against 0.33 s without.
- RAW Data Edit: is there room (not seen in test 9)?
