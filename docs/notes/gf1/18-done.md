# GF1: done work and reference

Finished items, moved out of [05-next-steps.md](05-next-steps.md), which holds only open work. The facts and tools a fresh session
needs are here too. Item and task numbers are those of the old single list.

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
  Reader: `uv run --group usb gf1usb info|read|compare` (`lumixfw/usbread.py`, `tests/gf1/test_gf1usb.py`).
- **Image patcher: done.** `uv run gf1fw patch|check|deframe` (`lumixfw/patch.py`, `tests/gf1/test_gf1.py`). Sets
  the header, frame checks and trailer. Usage: [19-how-to.md](19-how-to.md#patch-the-update-file).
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
- **Run the camera's own functions** (Dec 25): `tests/gf1/fwsim.py` puts the whole firmware in the simulator's memory, stock or patched, calls functions in it and reads the memory afterwards; the operating system is stubbed. Even the complete dial handler runs, in
  a quarter of a second. Examples: `tests/gf1/test_gf1_movie.py`. In WSL only.
- Compact view of a dump: `python research/gf1/ghidra/show.py <FILE> [maxchars] [func-substr ...]`.
- Raw little-endian pointer search: `python tools/gf1/gf1_xref.py LO_HEX [HI_HEX]`.
- `tools/` scripts stay out of git (they live outside the repos).
- Raw dumps: `research/gf1/ghidra/out/` (updater: `tbl`, `ih`, `ui3`, `ty2`, `cp`, `mn`, `di`; recovery: `ahxd`, `ahxk`,
  `keys2`, `rec`; USB: `usb1` to `usb15`).

## History (Dec 22 to 25, 2026)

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
  over the scene, as the model said ([19-how-to.md](19-how-to.md#colour)). Dynamic is stock again. Photos: `flashtest/gf1/03-portra400-nostalgic/`.
- Reds going orange: the author keeps it for now (Dec 24).
- **GF1 test 4 passed (Dec 24, no flash): the look holds on every hue in daylight and warm light, and the tungsten tables are decoded** (README). 
- **Looks in slots: done (Dec 24).** `looks/gf1.toml`, `looklab gf1pick` and `looklab gf1build` ([19-how-to.md](19-how-to.md#looks-in-slots)). No image with several looks has been on the camera.
- **GF1 test 5 (Dec 24): image 0x33 with six looks runs** (the author's slots: Dynamic Teal Orange, Nature Portra 400, Nostalgic Bleach Bypass, Vibrant Velvia 50, Dynamic B&W Tri-X 400, Smooth B&W HP5 Plus; Standard and Smooth
  original; sha256 `33962ddf...3306d2`, kept in `out/gf1/slots-0x33/`). Portra, Velvia and the black and white looks are right; **Teal Orange and Bleach Bypass are off**, very likely from table values Panasonic never uses at those
  positions (README, "GF1 test 5").
- **GF1 test 6 (Dec 24, no flash): the colour model corrected** (README): a hue turn is added to the plain colour. The converter also stays inside values seen to work, place by place. Image 0x33 on the camera is from before this.
- Image 0x34 (the same slots with the corrected model) was never flashed; 0x35 took its place.
- **Warmth (Dec 24): works on the camera for every colour film mode** (task 7), by a change of code. Images up to 0x34 warm any look in Nostalgic with auto white balance.
- **Toning (Dec 24):** as gains, on the camera (Velvia in Vibrant); the black and white tint is measured, and stays off (task 8).
- **GF1 test 7 passed (Dec 24): image 0x35**, sha256 `f3561f37...cf16f5`, kept in `out/gf1/slots-0x35/`. The first changed code on it. Portra 400 in Nature and Velvia in Vibrant have their gains, Nostalgic (Bleach
  Bypass) is neutral, and **Teal Orange and Bleach Bypass now match their looks** (12-warmth.md, README "GF1 test 7"). Photos and scripts: `flashtest/gf1/07-warmth/`.
- **Read back after test 7 (Dec 24, `out/gf1/flash-test7.bin`): clean.** Firmware with the new code and the film tables equal image 0x35; the adjustment data, 0x760000 to 0x7DFFFF and 0x7FC000 and up equal the first backup. Only the settings
  and the log differ from it (27,643 bytes), and the font block is empty, as before. Script: `flashtest/gf1/07-warmth/readback.py`.
- **GF1 test 8 passed (Dec 25): image 0x36**, sha256 `465ea22a...68e628`, `out/gf1/levels-0x36/`. A black level per channel tints the shadows apart from the highlights, as the model says (13-toning.md).
- **GF1 test 11 passed (Dec 25): image 0x37 is on the camera**, sha256 `51842a89...fb69e95`, `out/gf1/slots-0x37/`. The six looks, Velvia with its shadow tint (13-toning.md), Vibrant and Smooth B&W exposed like Standard (14-cross-check.md), no
  test levels. Photos and script: `flashtest/gf1/11-shadow-tint-exposure/`.
- **GF1 test 9 passed (Dec 25, no flash, image 0x37):** VGA movies show the whole 4:3 picture from every fifth line, the others use every third, M is ignored, and the looks reach movies ([15-video.md](15-video.md)).
- **GF1 test 14 passed with one fault (Dec 25): image 0x38**, sha256 `640dc9ee...d5d7e`, `out/gf1/slots-0x38/`. As 0x37, with manual exposure in movies on C1 (right in every point) and Motion JPEG VGA as open gate at 960 x 720. The fault: the last 38 of 720 rows are not image.
  Clips and scripts: `flashtest/gf1/14-movies-0x38/`.
- **GF1 test 15, half passed (Dec 25): image 0x39 is on the camera**, sha256 `92168d6b...ddf3ad`, `out/gf1/slots-0x39/`. Open gate at 1216 x 912 is right, and the card keeps up for more than 5 minutes. The strip is still there, now black, 27 to 35 of 912 rows. **Cause found:** the camera ends the frame at line 990, made for 16:9
  ([15-video.md](15-video.md), step 5). Clips and scripts: `flashtest/gf1/15-open-gate-0x39/`.
- **GF1 tests 16 and 17 failed (Dec 25): image 0x3B**, sha256 `19a25708...60babfc`, `out/gf1/slots-0x3B/` (0x3A: `50b2ab0c...e6c7c4`). Neither a later frame end (0x3A) nor a longer range of valid lines (0x3B) moves the black rows of open gate, and both spoil its black level: dark, drifting, greenish, on C1 near black.
  HD and photos are right. **Do not use Motion JPEG VGA with these two; 0x39 is the last good one.** **Open gate is dropped (the author, Dec 25): not worth it**, reasons in [15-video.md](15-video.md), part 2. Its code stays as an experimental option, off (`open_gate` in `looks/gf1.toml`), without the two changes.
  `flashtest/gf1/16-frame-end-0x3A/`, `17-valid-lines-0x3B/`.
- **GF1 test 18 passed (Dec 25): image 0x3C is on the camera**, sha256 `33626a34...1c3b8f`, `out/gf1/slots-0x3C/`. As 0x37 with manual exposure on C1, and Panasonic's own Motion JPEG VGA again: byte for byte nothing else. VGA is 640 x 480 with steady colours down to the last row, HD and photos are right, also on C1. `flashtest/gf1/18-no-open-gate-0x3C/`.
- **The looks in live view: checked in the code (Dec 25), right.** Same curve and colour tables as a photo, 2 to 4 % less saturation as in Panasonic's firmware, no shadow tint for Velvia (README, "The looks in live view"). **GF1 test 19 passed (Dec 25, no flash):** a photo and a
  clip in each film mode agree within 1 to 3 of 255, the looks as closely as Panasonic's modes; the photo is slightly yellower in all of them (`flashtest/gf1/19-live-view/`).
- **Grain (Dec 24, read only):** [11-grain.md](11-grain.md). No grain effect in the firmware; NOISE REDUCTION -2 is half strength and could be made none with two bytes. **Measured (Dec 25, GF1 test 13): -2 at ISO 1600 to 3200 already gives fine grain in brightness; the edit would add little and is not planned.**
- **Exposure by film mode (read Dec 24; GF1 test 10, Dec 25, no flash: all nine film modes as the code says):** [14-cross-check.md](14-cross-check.md). Auto exposure aims 1/3 stop higher in Vibrant, 2/3 higher in Smooth B&W and 1/3 lower in Smooth, so Velvia
  and HP5 come out too bright in P, A and S. Corrected since image 0x37 (task 9). A public decompilation was compared: no new function starts; 117 longer bodies not looked into.
- **GF1 test 20 (Dec 25): image 0x3D is on the camera**, sha256 `021156d8...157ee7`, `out/gf1/slots-0x3D/`. The rear dial picks looks on the FILM MODE screen, and the pictures are right (task 11). `flashtest/gf1/20-dial-picker-0x3D/`.

## Finished items

Of items 10 to 12 this is the done part; what is left of them is in [05-next-steps.md](05-next-steps.md).

1. **Recovery file writer: done** (`gf1ahx make|check`; [10-recovery.md](10-recovery.md)).
2. **Tighten the patcher: done.** `gf1fw patch` edits only the 162 film mode tables, the black and white tint, Nostalgic's two white balance bytes (`gf1fw tables` lists them) and, with their exact bytes only, the code for the gains (task 7) and the black levels (task 8).
3. **Colour tables to registers: done.** Traced to the registers (README). Which pair or sector is which colour, and the units: GF1 test 2.
   Black and white tint (file 0x7F94AC), also done: `gf1fw patch --bw-tint sepia|monochrome|RED,BLUE`.
4. **Mode numbers to names: done** (README, "Which number is which film mode"). 0 Standard, 1 Dynamic, 2 Nature, 3 Smooth, 4 Nostalgic,
   5 Vibrant, 6 Standard B&W (same tables as 0), 7 Dynamic B&W, 8 Smooth B&W.
   Then, also done: `looklab gf1` turns a look's tone into a film mode's curves ([19-how-to.md](19-how-to.md#tone)). Colour: done on Dec 23.
5. **Try the USB reader on a real GF1: done** (Dec 23; [10-recovery.md](10-recovery.md), "Backup over USB").
6. **Camera, last: done (Dec 23).** The rule was: only with the author's explicit go-ahead to build and flash, on a
   spare body, full battery. Order: the recovery keys with a card that
   has no `.AHX` (DISPLAY + AF/AE LOCK, lever on SELF-TIMER; done, they blink), a backup over USB (done), then a `GF1.AHX` of that unchanged backup, then a
   patched image.

7. **A look's warmth: done (Dec 24, GF1 test 7)** ([12-warmth.md](12-warmth.md)). A change of code, 200 bytes in place (`lumixfw/gains.S`): a red and a blue gain for each film mode, right on the camera with the daylight preset and with auto
   white balance. Right in movies too (GF1 test 9), and in live view by the code and clips (test 19).

8. **A look's toning: gains on the camera (Dec 24), black and white tint measured, not wanted** ([13-toning.md](13-toning.md)). Colour looks: a red and a blue gain that comes near it, added to the warmth (task 7). Black and white: one tint for all three
   modes, `bw` in `looks/gf1.toml`. Shadows apart from highlights: a black level per channel, right on the
   camera (GF1 test 8). `shadows = true` in `looks/gf1.toml` puts it in looks (on since image 0x37, the author's choice); it changes the RAW files too.
   - The size of a tint step: done (GF1 test 12, Dec 25): 1 of 255, the same at every brightness. The author wants no tint (Dec 25), as the black and white looks have none on the E-P2 either. Nothing left to do here.
   - In `looks/gf1.toml` only Velvia has toning; it is in Vibrant, as gains since image 0x35 and with its shadow tint since 0x37 (GF1 test 11).

9. **Exposure of looks in Vibrant, Smooth and Smooth B&W: done (Dec 25, GF1 test 11)** ([14-cross-check.md](14-cross-check.md)). Two bytes for each mode that holds a look. Vibrant and Smooth B&W get Standard's shutter speed, Smooth (original) stays 1/3 stop darker.

10. **Movies: manual exposure, open gate, 1080p** ([15-video.md](15-video.md)). Manual movies on C1 and open gate from Motion JPEG VGA are in `gf1fw` and in `looks/gf1.toml` (`[movie]`, on since image 0x38, so every `gf1build` has them until one is set to `""`), and the camera's own code does what is wanted
   in the simulator (Dec 25). The stock clips are as the firmware says (GF1 test 9), and both changes work on the camera (GF1 tests 14 and 15), but open gate is dropped, as it gains too little over HD (15-video.md, part 2).

11. **Looks picked in the camera, with their names on the screen: on the camera (Dec 25, GF1 test 20, image 0x3D); reading the card only in the simulator** ([16-card-looks.md](16-card-looks.md)). All 25 looks are in the image. On the FILM MODE button's screen the rear dial picks the look of the film mode, over live view; the camera keeps
   it in its settings. `FILMFX.CFG` on the card only says which looks the dial offers; without it all of them. On in `looks/gf1.toml` since image 0x3D (`[card] looks = "trial"`); `""` makes images as before.
   - The picks are kept over power-off (test 20). The icons are pictures and stay Panasonic's.
   - **A clearer FILM MODE screen: done** (the author, after test 20): the film mode's name in the box, the look beside it with the sign of the dial. **GF1 test 21 (Dec 25): image 0x3E is on the camera**, `out/gf1/slots-0x3E/`, sha256 `5f466c92...3b9b34`: the box is right and the picks outlived the update, but the look beside it does not show. Fixed (a wrong address), tests corrected. **GF1 test 22 passed (Dec 25): image 0x3F is on the camera**, `out/gf1/slots-0x3F/`, sha256 `55195fe3...2e75e7`, `flashtest/gf1/22-look-panel-0x3F/`: the look and the dial's sign show. Each image needs the author's go-ahead to build and flash.

12. **Menu languages on a Japanese camera: read, not built (Dec 25)** ([17-language.md](17-language.md)). Three checks hold region 0x100 to Japanese; five bytes open the 15 languages of region 0x102, right in the simulator.

13. **Minimum shutter speed for ISO AUTO: on the camera** ([20-min-shutter.md](20-min-shutter.md)). **GF1 test 23 passed (Dec 26): image 0x40 is on the camera**, `out/gf1/slots-0x40/`, sha256 `b7a70fc5...919a30`, `flashtest/gf1/23-min-shutter-0x40/`. The shots, one dim room at f/3.5, ISO LIMIT 1600, equally bright (mean 106 to 109 of 255):

    | Mode | MIN. SHTR SPEED | Shot |
    |---|---|---|
    | P | OFF | 1/30, ISO 320 |
    | P | 1/60 | 1/60, ISO 640 |
    | P | 1/125 | 1/125, ISO 1250 |
    | A | 1/125 | 1/125, ISO 1250 |
    | P | 1/500 | 1/160, ISO 1600: the limit, then a slower shutter |

    P at a set ISO 400, S and M (both at ISO 400), P with flash and iA keep their own speeds, and a movie from iA records. The speed at half press looked like the file's (the author). The choice is kept after switching off and on (the author). Not told or not tried: live view, S with ISO AUTO, RESET, the menu in Japanese.

14. **ISO LIMIT SET at OFF up to ISO 3200: on the camera** ([20-min-shutter.md](20-min-shutter.md#iso-limit-set-at-off-up-to-iso-3200)). **GF1 test 24 passed (Dec 26): image 0x41 is on the camera**, `out/gf1/slots-0x41/`, sha256 `3e467df8...43e78f`, `flashtest/gf1/24-iso-off-3200-0x41/`. One dim room, f/3.5, ISO AUTO, mean 103 to 114 of 255:

    | Mode | ISO LIMIT SET | MIN. SHTR SPEED | Shot |
    |---|---|---|---|
    | P, A | OFF | 1/250 | 1/250, ISO 2500 |
    | P | OFF | 1/500 | 1/320, ISO 3200: the end |
    | P | 1600 | 1/500 | 1/160, ISO 1600 |
    | P | 400 | 1/500 | 1/40, ISO 400 |
    | S at 1/125 and 1/250 | OFF | any | ISO 1250 and 2500 |
    | iA | OFF | any | 1/30, ISO 320 |
    | P, flash | OFF | any | 1/30, ISO 100 |

    The limits and speeds in the table are the ones the test asked for; the file names only the result. ISO LIMIT SET still says OFF after switching off and on (the author). Not tried: INTELLIGENT ISO, a movie, iA in less light.

15. **Reading an RW2 back: read, nothing built (Dec 27)** ([21-raw-read-back.md](21-raw-read-back.md)). The firmware reads whole RW2 files only for USB; playback reads the JPEG inside, and no code that develops a file was found.

16. **The flash's power by hand: on the camera** ([22-flash-power.md](22-flash-power.md)). **GF1 test 25 passed (Dec 31): image 0x42 is on the camera**, `out/gf1/slots-0x42/`, sha256 `15258cf3...77b2c7`, `flashtest/gf1/25-flash-power-0x42/`. M, 1/125, f/4, ISO 100, from the RAW files (`measure.py`):

    | Power | Against full | Step |
    |---|---|---|
    | 1/2 | -0.85 EV | -0.85 |
    | 1/4 | -1.86 EV | -1.01 |
    | 1/8 | -2.93 EV | -1.07 |
    | 1/16 | -3.76 EV | -0.83 |
    | 1/32 | -4.36 EV | -0.60: 0.4 EV too bright |

    Metered: 0.93 EV below full. 1/8 with FLASH ADJUST at -2: as 1/8 (+0.09 EV), so FLASH ADJUST does not change a set power. The choice is kept after switching off and on (the author). Not told: live view, the other flash settings.

17. **The flash's power, second round: on the camera** ([22-flash-power.md](22-flash-power.md#the-second-round)). **GF1 test 26 passed (Dec 31): image 0x43 is on the camera**, `out/gf1/slots-0x43/`, sha256 `43886e30...34c88c`, `flashtest/gf1/26-flash-power-0x43/`. The powers, from the RAW files, M, 1/125, f/4, ISO 100:

    | From | To | Step | In 0x42 |
    |---|---|---|---|
    | 1/8 | 1/16 | -1.08 EV | -0.83 |
    | 1/16 | 1/32 | -0.84 EV | -0.60 |
    | 1/8 | 1/32 | -1.94 EV | -1.43 |

    The power of 1/8 and 1/16 is the same in both images, so the first row also shows how much two shots differ: 0.25 EV. The dial wraps at both ends and its yellow sign is there (the author).

## Checked facts about the camera

- Colour: both sets of tables are decoded (tests 2 and 4).
- Build word 0x31 (0x6A2) is on the camera since Dec 23 with nothing odd seen; five other functions copy it.
- 0x760000 to 0x7DFFFF is very likely the face recognition data (traced Dec 22, 10-recovery). 0x7E0000 to 0x7EFFFF looks like a log of events (16-byte entries with a rising counter, all new after a few starts, Dec 23); Panasonic's file zeroes it, and `gf1ahx` says so.
- The recovery keys blink the lamps on the camera (Dec 23), and a file of the unchanged backup was programmed with them.
- The flash type byte 0x7414CED5 the writer needs to be 2 is always 2 (`FUN_400c6f45`, its only writer).
- On hardware, service mode, the USB backup and a recovery with the unchanged backup were tried, and one patched image (Dec 23).
