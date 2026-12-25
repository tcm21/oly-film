# GF1 next steps (handoff)

Status and the full first look: [README.md](README.md). This file is the handoff — open work plus the
addresses, tools and verified facts a fresh session needs to resume without re-deriving them.

**Scope and limits.** The author has a GF1 (Dec 23), backed up over USB; its own unchanged backup (recovery test) and one patched image (test 1) have been flashed.
The author asked for the image patcher on Dec 19; it exists and is tested in software. Building an image meant for a
camera, and flashing, still wait for the author's explicit go-ahead.
Never commit the Olympus/Panasonic images or any built `.BIN`.

## What is settled (do not redo)

- **Container.** 34-byte frames: 32 data bytes + a big-endian u16 = `(-sum of the 16 BE data words) & 0xFFFF`.
  `tools/gf1/gf1_deframe.py` strips the raw file to `research/gf1/unpacked/gf1.bin` (8 MB body + a 32-byte trailer).
  Always deframe before analysis; the raw file looks corrupt.
- **Updater checksums.** Card image read/verified by `FUN_400c8583`
  (via `FUN_400bbcac` → `FUN_400bbe4a`). Two plain checksums, no crypto:
  - per-frame `(-BE-word-sum)` (the framing itself), checked by `FUN_400c82c8`;
  - a global big-endian column sum over every payload (8 columns; the file and `gf1fw` keep 16 at zero), forced to zero by the last 32 bytes,
    accumulated by `FUN_400c8695` and required zero by `FUN_400c86be`.
  Accepted payload is copied to the flash windows `0xB4A00000` / `0xB51Fxxxx` and written by NOR unlock
  sequences (`FUN_400c7e80`, `AA`/`55` to `0x...AAA`/`0x...554`). MD5 (`FUN_40003504`) only checks the
  face recognition data at 0x760000, off the card path.
- **Header check (corrected Dec 19: it does apply to the framed image).** `FUN_400bbd2b` → `FUN_400c834c` →
  `FUN_400c8411` / `FUN_400c8402`, on image offset 0x6A0. The screen accepts 0x31 and 0x33 (test at
  0x4004AA92). A 1.22 camera refuses a file whose build word (0x6A2) is
  still 0x30. A patched image needs build > 0x30 and its own floor (0x6B2) < 0x30, or the stock file could not go back on.
  Table and codes: README, updater section.
- **Menu to flash: traced (Dec 19).** `GF1__122.bin` is type 0x20000, the screen offers only mode 0 or cancel, and mode 0
  writes 0 to 0x7FC000. Film table edits reach the flash and are loaded at boot. Steps: README, "From the menu to the flash".
- **Recovery: traced (Dec 19).** DISPLAY + AF/AE LOCK at power-on, with the drive lever on
  SELF-TIMER, makes the stock firmware program `A:\GF1.AHX` (`FUN_40001af7` →
  `FUN_400c89f0`). Covers a bad film table, not a cut-off flash or damaged startup code. Details: [10-recovery.md](10-recovery.md).
- **Backup over USB: traced (Dec 19).** In service mode the camera is 04DA:2370 and command 0x5C reads any address, 1 KB at a time, so the
  whole flash. Protocol and cautions: [10-recovery.md](10-recovery.md), "Backup over USB".
  Reader: `uv run --group usb gf1usb info|read|compare` in `` (`lumixfw/usbread.py`, `tests/gf1/test_gf1usb.py`).
- **Image patcher: done.** `uv run gf1fw patch|check|deframe` in `` (`lumixfw/patch.py`, `tests/gf1/test_gf1.py`). Sets
  the header, frame checks and trailer. Usage: README, Patcher section.
- **Film mode → tables.** `FUN_7bc86360` reads mode (settings +0x1E, 0..8) and a level (0..4, contrast -2..+2)
  and stores table pointers in a settings block: +0x08 tone curve (70 bytes, 28 segments of 4-bit shift +
  16-bit slope) → `FUN_7bc98a46` → `FUN_7bcbaac2` → registers `0x9C002C10` (live view) / `0x9C002D10` (stills);
  +0x14/+0x18 four cross terms + four gains, +0x24/+0x28 12+12 signed bytes, each as a tungsten/daylight pair;
  +0x34 saturation setting; +0x07 fixed colour for black and white. Registers and meaning: README, "What the
  colour tables do". One curve per mode, not per channel; no 3×3 matrix for a film mode. Curves for modes 0..5
  in `0x7F9C00`–`0x7FA9E9`, mode 1 at `0x4A3640`. Colour tables fill the rest, up to `0x7FABF7` and `0x4A3C4D`. `python tools/gf1/gf1_film.py` prints the curves and colour
  tables. File↔RAM for the curve area: `file = RAM - 0x74009CB4 + 0x7FA000`, the boot copy in `FUN_400c6f5c`
  (confirmed Dec 19). Initialised data: file `0x4D1D90..0x4DE014` to RAM `0x741210F0` (`FUN_40001000`).
- **Memory map.** File `0..0x510000` runs at `0x40000000`. File `0x510000..0x6AB900` copied to `0x7BC00000`
  by `FUN_400010e4`. CPU MN10300.

## Tools

- First Ghidra project `gf1_v122` (old txt231 module; for disassembly, not for its C), imported at `0x40000000` with a RAM overlay. Run a script:
  `sh tools/gf1/gf1_ghidra.sh run <Script>.java '<WIN-OUTFILE>' <args...>` (scripts: Decomp, DumpRange `<lo> <hi> <out>`,
  GrepInsns, ListInsns, CallSites, Callers `<out> <depth> <addr...>`, Stats, DumpFuncs, AddRam, SeedFunctions,
  NoReturnOff). Output paths must be Windows form, e.g. `'<project>\research\gf1\ghidra\out\x.txt'`.
  A regex with `|` must be passed as `"@<WIN-PATH>"` with the regex written to that file first (cmd.exe eats a bare `|`).
- **For reading decompiled code, use the second project** `gf1_mn103` (Dec 22): `sh tools/gf1/ghm.sh run <Script>.java ...` or `gui`, the
  nsud-dev/ghidra-mn103 module as on the E-P2 ([why](../ep2/01-firmware-and-cpu.md)). Import takes about 10 minutes, a run seconds. Of 644 sampled functions, 630
  decompile with nothing unexplained, against 326 in `gf1_v122`; of 71 the notes cite, 69 against 29.
- Rechecked Dec 22: the ten cited functions that use `extb` or `exth`, which the old module's C gets wrong, against the new C. The updater, header check, USB and
  recovery claims hold. The colour path had gaps: Intelligent exposure, Adobe RGB, live view gains, and +0x2C/+0x30, which are the camera's own data and not
  known to be zero. See README, "What else changes the colour of a shot". The other cited functions were read the same day (not places the notes give only as an address, such as 0x4004A9B0). Wrong or missing: the MD5 and 0x760000 claims, and
  **Standard's second set of colour tables in P, A, S and M** (README). `gf1fw` covers that set too (0x7F72E0 to 0x7F72FF).
- C of the functions dumped on Dec 22 (all cited ones and their helpers): `python research/gf1/ghidra-mn103/show.py <address> ...`.
- Compact view of a dump: `python research/gf1/ghidra/show.py <FILE> [maxchars] [func-substr ...]`.
- Raw little-endian pointer search: `python tools/gf1/gf1_xref.py LO_HEX [HI_HEX]`.
- `tools/` scripts stay out of git (they live outside the repos).

## Where it stands (handoff, Dec 22, 2026)

- Done: container and checksums, header check, menu to flash, table loading at boot, image patcher, recovery trace,
  USB backup trace, USB reader, recovery file writer.
- Dec 22: every function the notes cite was reread with the new Ghidra module and the notes corrected. `gf1fw` gained Standard's second colour set and its
  notes about edits that P, A, S and M may not show; `gf1ahx` names everything Panasonic's file replaces.
- Code: `oly-film` at `e087d56` (`lumixfw/patch.py`, `usbread.py`, `ahx.py`, `looklab/gf1.py` and `tests/gf1/`). Full suite in WSL: 628 passed, none skipped.
- Not reread: places the notes give only as an address, such as the update screen's handler 0x4004A9B0.
- **Task 5 done (Dec 23): the author's GF1 is backed up over USB**, two passes, 0 retries, 3 min 18 s. Firmware 1.22, build 0x30 (the camera shows "1.2").
  Copies: `oly-film/out/gf1/flash.bin` and `firmware/gf1-1.22/backup/` (never commit: serial number and adjustment data). Outside the camera's own data it equals
  Panasonic's file. Results: README, "What the author's camera holds".
- **Recovery keys tried (Dec 23): the lamps blinked** on the author's GF1, DISPLAY + AF/AE LOCK with the lever on SELF-TIMER and no `.AHX` on the card. That proves the
  two buttons, not the lever (AUTO BRACKET blinks the same way) and not the writer.
- **The recovery path was reread (Dec 23) and holds** (10-recovery, "What it writes"). It is a second reading by the same kind of reader, not an outside review.
- **Recovery file built (Dec 23, the author said to):** `out/gf1/GF1.AHX` (not in git) from the unchanged backup, 25,165,840 bytes, sha256 `bcc5f519...4a7cb2`; `gf1ahx check` passes.
- **Recovery works on the camera (Dec 23):** the author flashed that file with the recovery keys. It took about 5 minutes and the camera started normally afterwards. The beep setting, changed
  just before as a marker, was back at its backed-up value, so the settings came from the file.
- **Read back after the recovery (Dec 23, `out/gf1/flash-after-recovery.bin`): clean.** Firmware, film tables, adjustment data (0x7F4000 to 0x7F6DFF) and 0x760000 to 0x7DFFFF equal the backup. 2,991 bytes
  differ, all in 0x7E0000 to 0x7EFFFF and the settings (0x7F0000 to 0x7F3FFF), which the camera writes in use.
- **First patched image built (Dec 23, the author said to):** Portra 400's tone in Dynamic, `out/gf1/portra400-dynamic/GF1__122.bin` (not in git), sha256 `1077142b...2f2edd`, build 0x31,
  floor 0x2F. 123 bytes differ from Panasonic's file: the header and Dynamic's five curves (280 bytes edited). Frame and column sums checked a second way. A camera with it takes the stock file back.
- **GF1 test 1 passed (Dec 23): that image was installed from the update menu, and the camera restarted by itself.** Dynamic now has the look's tone: against a Standard shot of the same minute
  the measured tone is within 1.5 of 255 of the written curve everywhere (mean 0.7). Details: README, "GF1 test 1". Photos: `flashtest/gf1/01-portra400-dynamic/`.
- **Read back after test 1 (Dec 23, `out/gf1/flash-test1.bin`): clean.** It equals the patched image everywhere outside the camera's own data; the adjustment data, 0x760000 to 0x7DFFFF and 0x7FC000 and up
  are as before the update. The camera erased the font block (0x740000) again, as the code says.
- **GF1 test 2 done (Dec 23): the colour tables are decoded** (README, "Measured on the camera"): what every gain, cross term and hue number does, with units. The author has no colour chart; a chart on the
  monitor was used (`flashtest/gf1/02-colour/`). No flash was needed.
- **A look's colour: done in `looklab gf1`** (Dec 23, README "A look's colour"). Portra 400 for Dynamic is in `out/gf1/portra400-colour-dynamic/edits.txt` (not in git), not built into an image.
- **GF1 test 3 passed (Dec 24): Portra 400's tone and colour in Nostalgic**, `out/gf1/portra400-nostalgic/GF1__122.bin`, sha256 `d7c58501...df88cb6`, build 0x32, from the update menu. Colour 2.6 of 255 from the look on average
  over the scene, as the model said (README, "A look's colour"). Dynamic is stock again. Photos: `flashtest/gf1/03-portra400-nostalgic/`.
- Reds going orange: the author keeps it for now (Dec 24).
- **GF1 test 4 passed (Dec 24, no flash): the look holds on every hue in daylight and warm light, and the tungsten tables are decoded** (README). 
- **Looks in slots: done (Dec 24).** `looks/gf1.toml`, `looklab gf1pick` and `looklab gf1build` (README, "Looks in slots"). No image with several looks has been on the camera.
- **GF1 test 5 (Dec 24): image 0x33 with six looks runs** (the author's slots: Dynamic Teal Orange, Nature Portra 400, Nostalgic Bleach Bypass, Vibrant Velvia 50, Dynamic B&W Tri-X 400, Smooth B&W HP5 Plus; Standard and Smooth
  original; sha256 `33962ddf...3306d2`, kept in `out/gf1/slots-0x33/`). Portra, Velvia and the black and white looks are right; **Teal Orange and Bleach Bypass are off**, very likely from table values Panasonic never uses at those
  positions (README, "GF1 test 5").
- **GF1 test 6 (Dec 24, no flash): the colour model corrected** (README): a hue turn is added to the plain colour. The converter also stays inside values seen to work, place by place. Image 0x33 on the camera is from before this.
- Image 0x34 (the same slots with the corrected model) was never flashed; 0x35 took its place.
- **Warmth (Dec 24): works on the camera for every colour film mode** (task 7), by a change of code. Images up to 0x34 warm any look in Nostalgic with auto white balance.
- **Toning (Dec 24):** as gains, on the camera (Velvia in Vibrant); the black and white tint is built, not tried (task 8).
- **GF1 test 7 passed (Dec 24): image 0x35**, sha256 `f3561f37...cf16f5`, kept in `out/gf1/slots-0x35/`. The first changed code on it. Portra 400 in Nature and Velvia in Vibrant have their gains, Nostalgic (Bleach
  Bypass) is neutral, and **Teal Orange and Bleach Bypass now match their looks** (12-warmth.md, README "GF1 test 7"). Photos and scripts: `flashtest/gf1/07-warmth/`.
- **Read back after test 7 (Dec 24, `out/gf1/flash-test7.bin`): clean.** Firmware with the new code and the film tables equal image 0x35; the adjustment data, 0x760000 to 0x7DFFFF and 0x7FC000 and up equal the first backup. Only the settings
  and the log differ from it (27,643 bytes), and the font block is empty, as before. Script: `flashtest/gf1/07-warmth/readback.py`.
- **GF1 test 8 passed (Dec 25): image 0x36 is on the camera**, sha256 `465ea22a...68e628`, `out/gf1/levels-0x36/`. A black level per channel tints the shadows apart from the highlights, as the model says (13-toning.md). It carries test
  levels: Nature shadows green-blue, Smooth red, Dynamic yellow. **Flash a normal image over it for real use.**
- **Next:** an image without the test levels, with `shadows = true` if the author wants Velvia's shadow tint (task 8). Without a flash: the stock movie clips (task 10, GF1 test 9), the My Color Monochrome shot for the black and white tint (task 8), live view and movies, the nine grain shots ([11-grain.md](11-grain.md)).
- **Grain (Dec 24, read only):** [11-grain.md](11-grain.md). No grain effect in the firmware; NOISE REDUCTION -2 is half strength and could be made none with two bytes. Nine shots, no flash, come first.
- **Exposure by film mode (read Dec 24; GF1 test 10, Dec 25, no flash: all nine film modes as the code says):** [14-cross-check.md](14-cross-check.md). Auto exposure aims 1/3 stop higher in Vibrant, 2/3 higher in Smooth B&W and 1/3 lower in Smooth, so Velvia
  and HP5 come out too bright in P, A and S. Corrected in the builder on Dec 25, not on the camera yet (task 9). A public decompilation was compared: no new function starts; 117 longer bodies not looked into.
- Not started: task 6 below.
- **Image 0x37 is built (Dec 25, the author said to), not flashed:** sha256 `51842a89...fb69e95`, `out/gf1/slots-0x37/`. The six looks with Velvia's shadow tint (`shadows = true`), without test 8's levels, and without the exposure shift in Vibrant and
  Smooth B&W. GF1 test 11, steps in `flashtest/gf1/11-shadow-tint-exposure/`.
- The camera now runs image 0x36. The next image needs another build word (`gf1build` counts by itself). Nothing pushed.

## Open work (most useful first)

Task 6 needs a camera.

1. **Recovery file writer: done** (`gf1ahx make|check`; [10-recovery.md](10-recovery.md)).
2. **Tighten the patcher: done.** `gf1fw patch` edits only the 162 film mode tables, the black and white tint, Nostalgic's two white balance bytes (`gf1fw tables` lists them) and, with their exact bytes only, the code for the gains (task 7) and the black levels (task 8).
3. **Colour tables to registers: done.** Traced to the registers (README). Still open: which pair or sector is which colour, and the
   units. That needs test shots from a camera.
   Black and white tint (file 0x7F94AC), also done: `gf1fw patch --bw-tint sepia|monochrome|RED,BLUE`.
4. **Mode numbers to names: done** (README, "Which number is which film mode"). 0 Standard, 1 Dynamic, 2 Nature, 3 Smooth, 4 Nostalgic,
   5 Vibrant, 6 Standard B&W (same tables as 0), 7 Dynamic B&W, 8 Smooth B&W. Open: where My Film 1 and 2 (9, 10) become a real mode.
   Then, also done: `looklab gf1` turns a look's tone into a film mode's curves (README, "A look's tone as a curve"). Colour: done on Dec 23. Nothing needed for a first camera test is left to do without a camera. Test colours with Dynamic or Nature: they have no second set. Open but not needed: how My Film 1 and 2 pick a mode.
5. **Try the USB reader on a real GF1: done** (Dec 23; [10-recovery.md](10-recovery.md), "Backup over USB").
6. **Camera, last.** Only with the author's explicit go-ahead to build and flash (and against the licence note above), on a
   spare body, full battery. Order: the recovery keys with a card that
   has no `.AHX` (DISPLAY + AF/AE LOCK, lever on SELF-TIMER; done, they blink), a backup over USB (done), then a `GF1.AHX` of that unchanged backup, then a
   patched image.

7. **A look's warmth: done (Dec 24, GF1 test 7)** ([12-warmth.md](12-warmth.md)). A change of code, 200 bytes in place (`lumixfw/gains.S`): a red and a blue gain for each film mode, right on the camera with the daylight preset and with auto
   white balance. Not measured: live view, movies, My Film, flash photos.

8. **A look's toning: gains on the camera (Dec 24), black and white tint not tried** ([13-toning.md](13-toning.md)). Colour looks: a red and a blue gain that comes near it, added to the warmth (task 7). Black and white: one tint for all three
   modes, `bw` in `looks/gf1.toml`. Shadows apart from highlights: a black level per channel, right on the
   camera (GF1 test 8). `shadows = true` in `looks/gf1.toml` puts it in looks; it changes the RAW files too, so it is off.
   - First, no flash: a My Color Monochrome shot of a wall or grey scale, for the size of a tint step.
   - In `looks/gf1.toml` only Velvia has toning; it is in Vibrant and has it since image 0x35.

9. **Exposure of looks in Vibrant, Smooth and Smooth B&W: corrected in `gf1build` and `looklab gf1` (Dec 25), not on a camera** ([14-cross-check.md](14-cross-check.md)). Two bytes for each mode that holds a look. It is in image 0x37. Next: flash it, with the
   author's go-ahead, then the nine shots of GF1 test 10 again: Vibrant and Smooth B&W should get Standard's shutter speed, Smooth (original) stay 1/3 stop darker.

10. **Movies: manual exposure, open gate, 1080p** (planned Dec 25, [15-video.md](15-video.md)). First, no flash: the clips of GF1 test 9 (`flashtest/gf1/09-movies/`). Then edits in `gf1fw` with tests, and on the author's go-ahead an image with C1 as a manual
   movie position and Motion JPEG VGA raised to 960 x 720 from the fine readout. Then 1344 x 1008. 1080p last, as a trial: the sensor gives movies only 1334 x 750.

## Not done / unknowns

- Colour: both sets of tables are decoded (tests 2 and 4); the blend between them is not measured.
- Build word 0x31 (0x6A2) is on the camera since Dec 23 with nothing odd seen; five other functions copy it.
- 0x760000 to 0x7DFFFF is very likely the face recognition data (traced Dec 22, 10-recovery). 0x7E0000 to 0x7EFFFF looks like a log of events (16-byte entries with a rising counter, all new after a few starts, Dec 23); Panasonic's file zeroes it, and `gf1ahx` says so.
- The recovery keys blink the lamps on the camera (Dec 23), and a file of the unchanged backup was programmed with them. Whether the chip has its own boot ROM is unknown.
- `FUN_4002fe47` is assumed to be the battery check. The flash type byte 0x7414CED5 the writer needs to be 2 is always 2 (`FUN_400c6f45`, its only writer).
- The recovery trace was reread on Dec 23 and the USB trace worked on the camera. Not independently reviewed: the install/table trace, the recovery trace and the USB trace (the reviewer tool was not available or not
  used). Re-read the key claims in the disassembly before anything is flashed.
- On hardware service mode, the USB backup and a recovery with the unchanged backup were tried, and one patched image (Dec 23).
- Raw dumps: `research/gf1/ghidra/out/` (updater: `tbl`, `ih`, `ui3`, `ty2`, `cp`, `mn`, `di`; recovery: `ahxd`, `ahxk`,
  `keys2`, `rec`; USB: `usb1` to `usb15`).
