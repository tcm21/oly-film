# XZ-1 camera test 10: the camera's own grain in colour photos

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 24, 2026. **Passed the same day: the grain is exactly the one computed, the colours do not move.** Steps: `flashtest/xz1/10-grain/README.txt`. From the card as `FILMDEV.BIN`, nothing is flashed.

| File | sha256 |
|---|---|
| Plugin `xzgrain` as `FILMDEV.BIN` (8,904 bytes) | `9534512e80007b5812a20f626326dc1c6698d939fb25d3a88d5697159f26c53e` |

## What it does

- `plugin/xzgrain/grain.c` (since test 11 `plugin/xzlook/grain.c`) is the E-P2's flashed grain code (`plugin/filmlook/grain.c`) with the XZ-1's sizes and addresses: develop to memory, a strip of Grainy Film's texture from flash, mix,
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

## Result (Dec 24)

**Passed.** `flashtest/xz1/10-grain/result/`: PC240248 to PC240274 and the log; crops side by side in `compare.png` beside it. All 27 JPEGs decode, no failed step, no freeze reported.

Four RAW Data Edits of one RAW (273 off, 274 LOW, 271 STANDARD, 272 HIGH), compared pixel by pixel with the grain worked out from the logged seed (`python tools/xz1/grain_check.py`):

| Strength | Correlation with the computed grain | Strength of it | Fine noise | Colour Cb, Cr | Brightness 30 to 190 | 220 to 239 |
|---|---|---|---|---|---|---|
| off | | | 7.0 | | | |
| LOW | 0.90 | 1.00 | 7.5 | -0.02, -0.01 | -0.4 to -0.2 | +0.7 |
| STANDARD | 0.93 | 1.00 | 8.7 | +0.03, +0.04 | -0.5 to +0.1 | +2.1 |
| HIGH | 0.92 | 0.99 | 12.4 | +0.06, +0.08 | -0.5 to 0 | +5.8 (6.1 computed) |

- **Alike in every 72-row band** (0.89 to 0.93), so no seams from the passes; no added JPEG block edges (0.97 to 0.98 against 1.01 without).
- **The photos agree:** strength 0.99 to 1.00 in JPEG, RAW + JPEG and the sequence (249 to 251, 253 to 255, 261 to 263, 265). Their correlation is lower because hand or light moved between them.
- **RAW Data Edit has room** (2 heap blocks taken) and the one with grain off has the pixels of the camera's JPEG (252).
- **Time:** 0.96 to 1.16 s a photo against 0.31 to 0.33 s: develop 0.15, load 0.01 to 0.04, widen 0.05 to 0.13, mix 0.42 to 0.46, curve 0.08 to 0.10, encode twice.
- **Room:** single JPEG and RAW + JPEG and the JPEG sequence: yes. The RAW + JPEG sequence: the first only, as expected.
- **RAW + JPEG taken as fast as possible (257 to 259, 1.2 to 1.3 s apart): no room.** 6 blocks in a row were free, one too few: the photo before was still being written. In test 9 the three fast ones had room.
  The raw frames were mostly free then, so two of them, borrowed as on the E-P2, should do; not logged here.
- **JPEG size:** the camera compresses the grain more to stay in its budget (4.99 MB): quality number 6 off, 10 LOW, 22 STANDARD, 52 HIGH. At the lower quality of photo 270 (it is still 3648 x 2736, so it got grain)
  LOW keeps only 0.57 of its strength and block edges show (1.20).
- **ISO 1600** (269): the camera's own photo. **Another size was not tried.**
- A photo without grain in a sequence after one with HIGH is small (264, 2.1 MB): the camera takes over the last photo's quality number. Only the turns make this happen.
