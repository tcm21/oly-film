# XZ-1 camera tests 3 and 4: the plugin's memory, and the camera's own colour

Written Dec 23, 2026. **Part A (test 3) passed on the camera the same day; part B (test 4) not run.** Two plugins run from the card as `FILMDEV.BIN`, one after the other in one session. Nothing is flashed and
no picture changes. The steps for the camera are in `flashtest/xz1/4-memory-and-colour/README.txt`.

| Part | Plugin | sha256 | Size |
|---|---|---|---|
| A, test 3 | `plugin/memcheck` | `b781e76c3a9381983e66a7f2c9c72bad5b657e024e351e47ad1005a5c2030919` | 2,472 B |
| B, test 4 | `plugin/colourprobe` | `517cd7b2a47c8d9cbbb18afb40f15aef24aa6f8563897b2791cdcfc227472929` | 6,332 B |

## A: is the memory free?

- **What it does:** fills 0x6F4C0F40 to 0x6F500000 with a pattern made from each address and reads it back about once a second, through the
  uncached alias. That is all of the plugin area but the first 3.9 KB, where memcheck itself sits (its code is summed at each check; its own
  variables, 1.3 KB, are not checked), and the lower half of the loader task's stack. For the upper half it reports how deep the stack was used.
- **No hooks**, so a failure cannot come from the untried hook code. The price: it does not see when the camera writes the card. It writes by the
  clock: `MEMSTART.LOG` 5 s after the start (tried until 15 s), `MEMCHECK.LOG` after 5 1/2 minutes and then every minute. A changed word is
  written at once, one try.
- **Passed:** the first line says `memcheck: PASSED` (240 checks or more, no word and no code changed).
- **Changed:** the report has the first check that saw it, the range, and the first eight addresses with what they held. The blank run
  goes on to 0x6F663000, so the plugin can move. Do not run B.
- It also shows that the loader takes `FILMDEV.BIN`, not tried on the XZ-1 before.

**Result (Dec 23, 2026): passed.** Logs in `flashtest/xz1/4-memory-and-colour/result/a/`.

- 369 checks in 390 s (240 needed): no word changed from 0x6F4C0F40 to 0x6F500000, and the plugin's code never changed.
- Stack: at most 1,344 of 16,384 bytes. That includes a 1 KB margin the plugin leaves unwatched, so it is an upper limit, for this plugin.
- The last log counts two card writes before it, the last with status 0, and `MEMSTART.LOG` is on the card: the loader ran `FILMDEV.BIN`, and the card writes work.
- The logs do not show what was done with the camera meanwhile, so they do not say which functions (movie, burst, HDMI) this covers.
- **Not covered: RAW Data Edit.** OK in playback does nothing on the XZ-1. It is under MENU, Playback Menu, Edit, Sel. Image, a RAW photo, OK
  (seen on the camera by the author, Dec 23). Part B makes one.

## B: which matrix, curves and sharpening does the camera use?

- **What it does:** hooks `img_curve_build` and `img_curve_build89`, lets the camera's builder run, then only reads the curve block, the work block and
  IMG_PARAM. Stills are recorded when they differ from the last pass of the same mode, live view once per set of settings.
- **First use of hooks on the XZ-1** (`cameras/xz1/arch/hooks.c`, the E-P2's code).
- **Log:** `FILMFX.LOG`, written after 60 s without a still pass. Tables from it: `python plugin/colourprobe/decode.py FILMFX.LOG`.
- **Passed:** both hooks report 0, the photos look as usual, and the passes of the 15 photos are in the log.
- **Picture modes on the XZ-1** (seen on the camera, Dec 23): Vivid, Natural, Flat, Portrait, Monotone. No i-Enhance, so the photo list starts at 2.
- **What it answers:** the stock matrix for each picture mode, whether it follows ISO or white balance, the modes of a still, of an Art Filter and of
  RAW Data Edit, and when the extra tone curve step runs (shot flag 0x2).
- **Not covered:** movies. Their frames look like live view to the plugin, so it could write the card while the camera records.

## Checked on the PC

In the simulator with the XZ-1's addresses, register lists and frames (`tests/test_memcheck.py`, `tests/test_colourprobe.py`): a clean run; a changed
word at both ends and in the middle; changed code; no card; a failed write; both hooks with the registers kept; busy live view that does not use up the
room for stills; every line of a full log read back by `decode.py`. Both builds pass the instruction, alignment and interrupt checks.
The simulator has no caches and no other tasks, so the patching itself is first tried on the camera.
