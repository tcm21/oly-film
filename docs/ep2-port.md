> **Record**, not kept up to date. The addresses and evidence still hold; paths and commands are of their day.
>
> Moved from the E-P2 project's `fovea sdk/arch/ep2/README.md (branch ep2-port)` on Dec 13, 2026, unchanged then (identifiers since renamed from `fovea_` to `oly_`, card files from `FOVEA.*` to `FILMFX.*` and the printed `[fovea]` to `[olyfw]`, Dec 20). Relative links and script names in it refer to that tree (the menu scripts are now `olyfw/menurow.py` and `olyfw/check.py`).

# E-P2 port (loader done, plugin runtime with the log and cfg libraries)

Target: Olympus PEN E-P2, firmware 1.3 (`OLY_E_070_1302_0000_0000.BIN`, sha256 `c2b0adb1…51df7`).
Main code is MN10300 and runs at 0x6F181420. Phase 0 (feasibility) passed on Dec 12, 2026: the image
unpacks and round-trips byte-identically with `fovea unpack`/`pack`, and the stock image reflashed from
the card (`DCOLYMP/E0709999.BIN`, OK held at power-on).

The E-P2 is a fovea target (`ep2`, Dec 12): `target.toml`, the loader patch `ep2/fovea-loader`
(`fovea patch apply ep2/fovea-loader --output E0709999.BIN` gives the camera-tested image, sha256
`5a372cdd…6beff`), and its tests in `tests/test_fovea_loader.py` (pinned bytes, listing, firmware call
encodings, the image hash, and the simulator in `tests/loader_sim_ep2/`). `fovea plugin build` builds
for it: the plugin runtime and the start, string, slots, log and cfg libraries, see "Plugin runtime"
below. There is no camera feature yet (`capabilities` is empty), and the runtime has not run on the
camera yet. Nothing is copied from `epl3/`: every E-P2 address below comes from the E-P2 firmware.
Unknown addresses stay TODO so that builds fail rather than use a guess.

## Plugin runtime (Dec 12; first camera run Dec 13)

Files in this folder: `firmware.toml` (the plugin firmware API), `crt0.S`, `link.ld` (payload at
0x6F4F001C, below the loader stack at 0x6F52E000), `oly_target.h`, `usb.c`, `file.c`, `hooks.c`. Every
default library builds (start, string, slots, card, log, cfg). There is no heap: the largest `.bss` items are
the file buffer (64 KiB) and the log's ring (12 KiB).
`tests/test_ep2_sim.py` runs them in the GDB simulator against a model of the card. The model checks
every request the way the firmware reads it (`tests/sim/ep2/`). `tests/test_plugin_build.py` links log
and cfg for the E-P2.

| Need | E-PL3 | E-P2 | Evidence (all in `firmware.toml`) |
|---|---|---|---|
| file I/O | file server RPC `rpc_fopen`/`fread`/`fwrite`/`fclose`/`fremove` | **none: `file.c` emulates them** on `fat_load_file` (0x6F1ECD7F, the loader's read), `fat_save_file` (0x6F22C785, the testpayload's write) and `fat_dir_op` op 2 (0x6F22B8A7, delete; the base directory from `fat_drive_info` 0x6F22910F + 0x18, as the write's own delete and the shell's `rm` do) | camera: read and write (Dec 12); delete by itself (Dec 13, `sdk/projects/hello`: `remove 0`, file gone after) |
| heap | `AllocMemory` (`malloc`) | **none usable**: OAM_Malloc is a static allocator, scheap has 0x62 × 0x80 and 0x10 × 0x4000 blocks, the file module allocator is the file module's. Plugins use static memory only | Ghidra (`ghidra/heap_*.txt`) |
| task create | `OlyTaskCreate(name, entry, mode, exinf, prio, size, stack)` | **0x6F19056E, own order**: `oly_task_start` (new in `oly.h`) hides it | the loader starts its task with it (camera); `oly_task_start` started the log's flusher FYKLOG on the camera (Dec 13) |
| `psw_get` / `irq_disable_all` / `irq_mask_restore` | 0x6E623B47 / 0x6E623B17 / 0x6E623B40 | **0x6F1A3D52 / 0x6F190927 / 0x6F190950** | `mov psw,d0; retf` / byte-identical / `mov d0,psw; retf` |
| D-cache flush | `dcache_purge_all_irqsafe` | `irq_mask(1)`, `dcache_purge_all`, `irq_mask_restore` | as the firmware at 0x6F59D099 and the loader |
| `dbg_puts`, `sprintf` | 0x6E606525, 0x6E8F78B5 | **0x6F1BBEFC, 0x6F2B7AB4** | 1520 and 789 CALLs, RETs |
| timer | 0x98900074 | **0x99200050** (`timer_now` 0x6F2B0C23: `0x3FFFFFFF - counter`, the E-PL3 shape) | **1 MHz** by the setup code: 0x6F2B0C3D programs channel 5 with prescaler `clock / 1000000 - 1` (0x99200030) and wrap 0x3FFFFFFF (0x99200034); camera (Dec 13, `sdk/projects/hello`): 1,006,126 counts in 1000 kernel ticks, and 10,058,769 counts per 10 s `OlyTaskSleep` beat. So a kernel tick is 1,006 timer counts (about 1.006 ms at 1 MHz). The absolute rate is still from the setup code; a wall-clock check (240,000 ticks in about 262 s, Dec 12) is rough but agrees |
| power-on factor (USB boot) | 0x60551630 == 0x400 | **0x603E60A4 == 0x400** | key init FUN_6f1c404e maps the wake index (u16 0x6044238A) through the table 0x6F2E94A8 (0x400 = key "UsbC" at index 3). Camera (Dec 13): a power-button boot reads 0x0000000C; a USB-cable boot not measured |
| cable present | `ui_key_get_state(0x400) == 0` | **`key_state(0x2020400) == 0`** (0x6F37B525) | `check_usb_connect` 0x6F3DEA12 prints "USB CONNECT" on 0. Camera (Dec 13): reads 'no cable' with no cable; not tried with one |
| card mounted | u16 0x6059C978 == 1 | **u16 0x60415CF8 == 1** | the loader waits for it (camera) |
| console tee | `uart_putchar`'s capture buffer | **none exists**, so the log has no tee | `putc` (0x6F1908CF) is the only store to the UART data register 0x98E00018 in the image and has no buffer; `dbg_puts` calls it directly |
| task-ID limit | (not needed on the E-PL3) | **runtime value**: the allocator 0x6F1A65FD fails with E_NOID once `used >= max - min` of a range it reads through `kernel_cpu_blocks`; no store sets the range in the image | camera (Dec 13, `sdk/projects/hello`): range 0..150, 106 used at plugin start, 107 after the flusher. So 43 more tasks fit; the SDK's FYKLOG is no problem |
| boot cause | u8 0x6044151A | the power-on factor, as on the E-M10 II | camera (Dec 13): `boot cause 0c` for a power-button boot |
| hooks | `hooks.c` (firmware cache driver calls) | **`hooks.c` after the E-M10 II's**: writes CHCTR 0x8070 directly (ICEN off, wait for !ICBUSY, ICINV, wait, back), bounded waits; the patch through the uncached alias with interrupts masked and `dcache_purge_all` around it | the E-P2's own cache driver 0x6F2A3DDC..0x6F2A3E45 uses the same bits (`data.chctr`). Camera (Dec 13, `sdk/projects/looktest`): both hooks installed (`install 0`), ran in about 6,300 builds over two minutes with no hang, and were in place until power-off |

How `file.c` works (limits are in `oly_target.h`):

- One file is open at a time. It lives in a 64 KiB buffer that is only used through its uncached alias.
  Every firmware call comes after a D-cache purge. `fopen` waits up to 2 s while another task has a file open.
- `"r"` and `"a"` read the whole file. `fwrite` adds to the buffer. `fclose` of `"w"`/`"a"` writes the
  whole buffer back: the firmware deletes the old file first. After a write or read, the buffer still
  holds that file, so the log's next `"a"` reads nothing from the card. `FILMFX.CFG` uses the same buffer,
  so after reading it the next log flush reads `FILMFX.LOG` again.
- Paths are `C:\NAME.EXT` in the card root. `fat_load_file` cannot tell a missing, empty or too large
  file apart (all 0xE0C): `"r"` fails for all three, and `"a"` starts empty. It also never finds a name
  whose characters 5–8 parse as 0 (see the `fat_load_file` row above): `"r"` and `"a"` refuse such
  names. `FILMFX.LOG` and `FILMFX.CFG` are fine.
- An empty `"w"` file is deleted, not written. `fremove` returns 0 for a missing file too.
- Logging rewrites the whole file at every flush, so it is for camera tests only. A full file (64 KiB) is
  started over.
- The FAT calls run in the calling task without a lock, as the firmware's own callers do. `file.c`
  serialises the plugin's tasks, not the camera's.

Camera run (Dec 13): `sdk/projects/hello` (`flashtest/ep2/3-hello`) passed every check. The log library
opened the test payload's old `FILMFX.LOG` (413 bytes), appended its boot banner and lines, and its flusher
task FYKLOG rewrote the whole file after each heartbeat for a minute (6 of 6, then `done`). It also logged
the timer rate, a delete by itself, the task-ID range and the power-on factor (table above).

Camera tests still to do: `key_state` with the cable in, and the power-on factor of a cable-started
boot (if the loader runs then at all). `sdk/projects/looktest` (`flashtest/ep2/4-looktest`) is the first plugin that patches code: it hooks `img_curve_build` and its modes 8/9 twin `img_curve_build89`, swaps the R and B rows of the colour matrix, points the tone curve at a 4-step posterize table and sets the sharpening strength to 0 (Image pipeline, below). `sdk/projects/filmlook` (`flashtest/ep2/7-filmlook`) is the first real look on the same hooks: the colour matrix becomes the look's matrix (`main/main_film_looks.h`, Q12) times the camera's, with the rounding of the firmware's normalizer (rows sum to 0x80, m1 and m7 even). **Camera (Dec 13, Portra 400):** every build composed, the matrix exactly as predicted (138 42 −52 / −5 144 −11 / −32 4 156 from the P/Natural stock), the still's own mode 1 matrix composed too, and the JPEGs show the look against stock shots (greens olive, greys keep their brightness). Since Dec 13 it also applies the look's sharpness, contrast and saturation by writing them into the builder's local block (+0x1D, +0x1E, +0x21) around the stock builder call: `FUN_6f1fd007` fills that block before the builder, `FUN_6f1ffda2` adds +0x1E to the curve index and `FUN_6f1fee1b` compares +0x1D with its cached copy (read in the disassembly). Contrast is read only with ucTcp (+0x2B) 0 and gradation (+0x1F) not ±1; with ucTcp nonzero the selector returns 0x6F308E88 (+0x29 nonzero) or 0x6F308C88. **Camera (Dec 13, test 10):** P/Natural/Gradation Normal has ucTcp 0, +0x29 1, and the look's contrast applies (curve 0x6F30A488 at -1, 0x6F30A888 at +2; the menu contrast no longer changes live view). When base[class] + contrast is 0 (class not 3), the selector does not read the table: it returns 0x6F308E88 (+0x29 nonzero) or 0x6F308C88. So test 5's stock 0x6F308E88 was this contrast-0 case, and a look with contrast 0 gets the stock contrast-0 curve. Where saturation (+0x21) is read and when it is recomputed is not traced. The look is the cfg option `filmlook.look`.

## Image pipeline (Phase 2): first pass (Dec 12), static only

Found through the firmware's own debug strings, as `sdk/docs/imgparam.md` did on the E-PL3. Nothing here
is in `firmware.toml` yet, and nothing has run on the camera. Strings sit at file offset + 0x6F181420 in
main-code-01.

- **`img_exec` is 0x6F1EDDC0** (A0 = the pass control block; `RET [A2,D2],0xc`). It takes a semaphore
  (`FUN_6f190354`, ID u16 at 0x6F1AC6EE), runs the pass (`FUN_6f1ee184`), and releases it (`FUN_6f1903aa`).
  When ctrl+0x34 has 0x2 set it runs `FUN_6f1ee1f4` instead, without the semaphore. It has 66 call sites in the stills, movie and
  live-view modules (0x6F55xxxx–0x6F65xxxx). It sits below 0x6F371000, so it is in RAM from the start of
  boot (see the hook rule under "First camera test"). The movie module's wrapper 0x6F55D0D0 prints
  "MOV img_exec" and the IMG_PARAM dump before calling it.
- **IMG_PARAM layout**, from the dump function 0x6F56115A (its `pImgParam->` strings at 0x6F5CC547..,
  each paired with the load before its `sprintf`). It differs from the E-PL3's: no `pImgLiveGuide` or
  `pSatParam`, so the fields move down.

  | Offset | Field | E-PL3 offset |
  |---|---|---|
  | +0x00 | not in the dump (pExifParam on the E-PL3) | +0x00 |
  | +0x04 | pIImgEmode: +0 rgbgamma (u16 table pointer), +4 cknee_cb_x, +0x1C sp (astArea[], ucSPCMO) | piFinishPrm +0x04 |
  | +0x08, +0x0C | ulAddr, ulFlag | +0x10, +0x14 |
  | +0x10..+0x20 | ashMat[9] (s16) | +0x18 |
  | +0x22..+0x28 | usRgain, usGrgain, usGbgain, usBgain | +0x2A.. |
  | +0x2A..+0x30 | usObr, usObgr, usObgb, usObb | +0x36.. |
  | +0x32, +0x34 | shSv, shSvBase | +0x3E (shSv) |
  | +0x36..+0x42 | ausTcpCmp[7] (u16) | |
  | +0x44..+0x52 | ausTcpCmpSlp[8] (u16) | |
  | +0x58..+0x5D | chSharp, chContrast, chTone, ucExpose, chSaturation, chNf | +0x4C..+0x51 |
  | +0x5E, +0x5F | ucRGB, ucColor (picture mode) | +0x52, +0x53 |
  | +0x60, +0x61 | ucMonoFilter, ucMonoColor | +0x54, +0x55 |
  | +0x63..+0x68 | ucTcp, ucTcpAsym, ucTcpVariance, ucTcpNoise, ucTcpStrength, ucTcpSat | (ucTcp +0x57) |
  | +0x6A, +0x6B | ucModeScan, ucType | |

  The same dump prints the control block: ucFunc +0x99, ucMode +0x9B, chLevel +0x9A, and flags +0x34
  (img_exec tests bit 2).
- **The `ucTcp*` group** (noise, variance, strength) looks like the in-pipeline grain the Grainy Film
  filter uses. If so, grain may not need a hook between raw capture and development. Not checked: who
  writes these fields, and what values the filter uses.
- **Art filter IDs** (the movie art module's name table 0x6F5CBC3E, printed by 0x6F55EFD9): 0 NORMAL,
  1 FANTASIC_FOCUS, 2 POPART, 3 FISHEYE, 4 SENGA, 5 TOY_PHOTO, 6 ROUGH_MONOCHROME, 7 MINIATURE,
  8 CROSS_PROCESS. Pale & Light Color and Light Tone are not in this list, so the stills path names them
  elsewhere. The art module also has its own `MOV_IFINISH` stage (string 0x6F5CB61D, used by 0x6F55C97E).
- **Custom Menu rows found (Dec 13, static)**, with the menu layout from pen-ep-mods' E-P1 study
  (`research_notes/E-P1 focus peaking/menu.md`); this replaces the "row tables not found" notes. The pointers
  to the nine group records A..I are at 0x6F49C4B4 (A = 0x6F49C340: items 36, 258, 259, 119, 269, 55, 419).
  Row counts match the camera (D 12, I 4). Settings 265 and 266 are in no group; 266 is the likely twin of the
  E-P1's dormant 264. Its row display is complete: the item->element table at 0x6F48EE8A maps 266 to element 589 (element table 0x6F487FF0), which binds setting 266 with a blank label (GUI 749), like the E-P1's 587 (MF ASSIST: 419 -> 848). Whether any code reads setting 266 is not checked. The full map of the row's sites is in the old project notes in `docs/notes/ep2/menurow/` (Dec 13).
- **No Eye-Fi menu row.** The menu text block (01.OE-0101, UTF-16, has "SHARPNESS" and "Vivid") and the
  other blocks have no "Eye-Fi" in any spelling or encoding. The settings page needs another entry.

### Second pass (Dec 12): the pass, the tone curves and the RGB curve stage, static only

The E-P2's pass is built differently from the E-PL3's: one pass context at **0x603F5358** (not one per
core and engine), image-processor registers at 0x9B600000, and no 1948-byte block.

- **The pass** (`img_exec` -> `FUN_6f1ee184`):
  - `FUN_6f1f3ef6` saves ctrl, then calls `FUN_6f1fc988` (the context build), then `FUN_6f1ef5b2`
    (unit setups gated by context flags, with a second block at 0x603F5BA4).
  - `FUN_6f1f3f6c` starts the engine under a semaphore (ID at 0x6F1AC6F0). It writes ctx word 0 to
    0x9B600000/08/18/1C, and when ctx bit 0x20 is set it uploads the curves (`FUN_6f1f5b0f`, below).
  - Then it waits for the end event (`FUN_6f1fb33e`, timeout 1000).
- **Per-mode handlers:** `FUN_6f1fc988` calls the handler for ctrl `ucMode` (+0x9B) from table
  0x6F3105B8:
  - 0, 1, 2, 4: `FUN_6f1fca49` (stills, the same mode set as the E-PL3's still handler)
  - 8, 9: `FUN_6f1fcc05`
  - 10–14: `FUN_6f1fcc85`
  - 3: 0x6F1FCAD1; 5: 0x6F1FCB51; 6: 0x6F1FCBA0; 15: 0x6F1FCCF9; 18: 0x6F1FCE0C; 19: 0x6F1FCD92
  - 16 and 21–23: 0x6F1FCE8A
  - 7, 17, 20: nothing

  **Which modes are live view (Dec 13, static):** modes 8 and 9. Live view is the "through image"
  in the firmware's own words (the exposure module's debug help lists `EXP_COM_THROUGH_START`,
  `EXP_MODE_NORMAL_LV`, `EXP_MODE_MOVIE_LV` and so on). The path:
  1. The movie/through module (code around 0x6F55A000–0x6F565000; its strings say `MOV img_exec`,
     `MOV_IFINISH`, `mov debug commands`) has a through-start function at 0x6F55A6xx: it sets a
     320×240 display size (0x140 × 0xF0 at 0x60470A6E/70), logs `through_start movrec_status:`,
     calls the frame function 0x6F55A7BD and stores its address as a callback.
  2. 0x6F55A7BD → `FUN_6f55c2e1` → `FUN_6f55d512` → `FUN_6f55cf76`. The other caller of
     `FUN_6f55d512`, `FUN_6f55c52d`, is called from eight places in 0x6F55A98D–0x6F55ADEF (most
     likely the movie recording frames).
  3. `FUN_6f55cf76` sets ctrl `ucMode` to 9 only when its request flags have bit 0 set and bit 0x20
     clear, else to 8 (0x6F55CF76–0x6F55D058). `FUN_6f55d512` then calls `FUN_6f55d0d0`, which runs
     `img_exec`; that one sets 8 itself when bit 0 is set and the word at 0x6038D778 is not 0
     (0x6F55D14A). (Corrected Dec 22; it fits the camera, where mode 9 never ran.)
  Nothing outside this module stores 8 or 9 to `ucMode` (all 17 byte stores to +0x9B, Ghidra).
  So live view (and movie frames) build their curve block with `img_curve_build89`, not
  `img_curve_build`. What bits 0x20 and 0 mean is not read.

  The other `ucMode` stores, for the record: 1 and 4 from the capture module around
  0x6F59F000–0x6F5A3000 (strings `Prim Test`, `Thum Test`, tasks `prepro`/`image`/`view`: the
  stills pipeline); 30 next to `--takepic--` (0x6F21ECC8); 24 next to `img_dma_exec` (0x6F592CC5);
  15, 17, 21, 23 and 29 from 0x6F580000–0x6F581000; 28 from the movie module (0x6F5645F2); and
  values passed in by the convert functions around 0x6F580891–0x6F580BC5 to `FUN_6f5811e0` (20, 22,
  23: the resize/convert modes), and `FUN_6f1f7a8e` (below).

  **Stills modes (Dec 13, static):**
  - The capture module's shot function `FUN_6f59f846` (it runs `img_exec` itself) first calls
    `FUN_6f59fbc3`, which sets `ucMode` 1 (0x6F59FC5F), then `FUN_6f5a0b0a`, which sets 4 (0x6F5A0D48),
    then `img_exec`. `FUN_6f5a2698` also sets 1. So a still shot runs modes 1 and 4.
  - Mode 0 is the default: `FUN_6f1f7a8e` (ctrl setup; zeroes its mode byte and copies it to +0x9B
    at 0x6F1F9941), called through `FUN_6f1fa662` from the capture module (`FUN_6f5a16e1`) and the
    movie module (`FUN_6f560c80`).
  - Modes 2, 3 and 5: no code that sets them was found (no byte, halfword or word store; a template
    copy is possible). Not traced further.
  - What the modes do differently, from the per-mode tables (`FUN_6f202569`, table 0x6F310DA4, which
    passes a list of unit numbers to `FUN_6f20257b`; what each unit is is not read):
    - 0 and 1: the same entry; the longest unit list (0x60B or 0x6080B, then 0xE, 0xD, 0x10, 0xF).
    - 2: 0x40A (or 0x4070A).
    - 3 and 4 (4 shares 3's body), 8, 9: 0x50A (or 0x5070A). Stills mode 4 takes the same unit
      route as live view.
    - 5: 2, 0x204, 6, 0xA, and a shorter handler (no 0x40 and 0x10000 blocks).
    - Tables 0x6F30384C (u16) and 0x6F303B00 (u8) by mode: 1 for modes 0, 1, 2, 4 and 0, 1 only;
      0x6F304858 (u32 functions): 0x6F1F5E0E for modes 0–4, 0x6F1F5EA6 for 7–9.
  So every still shot goes through `img_curve_build` (modes 1 and 4), and live view through
  `img_curve_build89`: the look test hooks both.
- **The stills handler** (the 8/9 handler is the same with its own builders):
  1. `FUN_6f1fd007` fills a local block from ctrl and IMG_PARAM (below).
  2. `FUN_6f1fd3a7` builds the 260-byte **curve block** at 0x603F6DC8 (modes 8/9: `FUN_6f1fe82f`,
     0x603F6FD0), copied to ctx+0x264.
  3. If ctx bit 0x40: `FUN_6f1fd4c2` builds a 352-byte block at 0x603F70D4 (modes 8/9:
     `FUN_6f1fe945`, 0x603F7394), copied to ctx+0x368. Inside it, `FUN_6f1fffbf` runs 17 unit setups.
  4. If ctx bit 0x10000: `FUN_6f202185` builds the Tcp block at ctx+0x4C8 (below).
- **The pass units (Dec 13, static).** Each mode's flag setter (table 0x6F310DA4) builds a list of
  4-byte records and hands it to `FUN_6f20257b`. A record is a node number in byte 0 and up to three
  source nodes in bytes 1–3 (0x6080B = node 0xB fed by 8 and 6). Nodes 1–9 are stages, 0xA–0x10
  outputs. `FUN_6f20257b` turns each node into pass flag bits (table 0x6F310E20) and the source
  wiring into ctx fields; `FUN_6f1f4aa0` then copies one ctx block per flag bit to its register bank:

  | node | flag bits | bank | what is known |
  |---|---|---|---|
  | 2 | 0x1 | 0x9B600400 (ctx 0x603F542C) | first stage of every route |
  | 3 | 0x10 | 0x9B600100 | between 2 and 4, only with ctrl+0x34 bit 0x100000 |
  | 4 | 0x20 | 0x9B600A00 (ctx+0x264) | **the colour unit**: white balance, the colour matrix, Cb/Cr gains; bit 0x20 also uploads the tone curve to 0x9B610000 |
  | 5 | 0x10000 | 0x9B600E00 (ctx+0x4C8) | the Tcp unit; only with ctrl+0x34 bit 0x200000 |
  | 6 | 0x40 | 0x9B600C00 (ctx+0x368) | always after 4; the 352-byte block of `FUN_6f1fd4c2`: most likely the noise filter (below) |
  | 7 | 0x180 | 0x9B600300 | added when the output area is smaller than the input, or with ctrl bit 0x400000: a downscaler |
  | 8 | 0x600 | 0x9B601000 | added when the output's aspect ratio differs from the input's (sizes x100 compared, `FUN_6f202fa6`), or with ctrl bit 0x800000: crop or a second scaler |
  | 9 | 0xC000 | 0x9B600200 | in no route read |
  | 0xA–0xC | 0x4 | 0x9B600600 | output to memory |
  | 0xD | 0x20000 | 0x9B600080 | output stage |

  The trailing output records add more bits: 0xE adds 0x22000A, 0xD 0x260008, 0x10 0x20008, 0xF 0x8
  (banks 0x9B601880 for 0x2, 0x9B601900 for 0x8, 0x9B6000C0 for 0x200000). A route that starts at
  node 1 sets 0x40000 (0x9B601800), one that starts at 5 sets 0x10004, and a route from 2 sets
  0x80000 (0x9B600800). What those banks do is not read.

  The routes (`FUN_6f202f22` builds the common start: 2, then 4 fed by 2 (or 3 fed by 2, then 4),
  6, then 5 and 7 when needed; `FUN_6f202fa6` adds 8 when needed):
  - modes 0 and 1 (stills): the common start, then output 0xB fed by 6 (and 8), then 0xE, 0xD, 0x10,
    0xF: the longest route, several outputs (most likely the JPEG and its smaller copies; not
    checked).
  - mode 2: the common start, then output 0xA fed by 4 (and 7).
  - modes 3, 4 (stills), 8, 9 (live view): the common start, then output 0xA fed by 5 (and 7).
  - mode 5: fixed 2, 4 fed by 2, 6, output 0xA: no scaler, no Tcp.
  So every mode that builds a curve block runs the colour unit (node 4), and a look set there reaches
  stills and live view alike.
- **Unit 6 (Dec 13, static): most likely the noise filter.** Its block (352 bytes, `FUN_6f1fd4c2`,
  modes 8/9 `FUN_6f1fe945`) goes to 0x9B600C00. What it reads:
  - The ISO band (local+0x1A, 0..7 from shSv) picks the block's level in +0x18 bits 4–7 through
    table 0x6F30E868 (bands 0–2: 1, 3–4: 3, 5–7: 7, and 7 becomes 6 with ctrl+0x34 bit 0x80000000,
    else 3), plus two more nibbles from 0x6F30E870 / 0x6F30E878 (9 and 8 for bands 0–2, 1 above).
  - `FUN_6f1fffbf` then runs 17 setups. Twelve of them interpolate 8-point tables with
    `FUN_6f20154b` (piecewise linear in shSv, the sensitivity). `FUN_6f2006d5` and `FUN_6f20099b`
    take their factors from RAM pointer tables indexed by the **Noise Filter** setting (local+0x23, signed):
    0x6038AFA4 and 0x6038AFC4, or 0x6038AFB4 and 0x6038AFD4 when local+0x33 is set. `FUN_6f201347` and `FUN_6f20142d` take more nibbles by
    ISO band (tables 0x6F30EB7C.., 0x6F30ED2C..).
  - Three more steps (`FUN_6f201647`, `FUN_6f20189d`, `FUN_6f201af3`) copy fields +0xA8..+0x15C
    out; they are skipped when ctrl `ucFunc` is 1 or 2.
  - The whole unit is skipped (block +0x18 low bits 3) when `ucExpose` is 'J' or 'S'.
  - It does not read sharpness (local+0x1D); that is read by the curve block builders
    (`FUN_6f1fee1b`, `FUN_6f1feed5`) and `FUN_6f1ff6c2`: sharpening is in unit 4's block (below).
  ISO-driven strength chosen by the Noise Filter setting is what a noise reduction stage looks like;
  the register meanings are not read. For looks this unit is left alone (a film look adds grain, it
  does not need less noise reduction to start with), but turning Noise Filter off through it is a
  possible later option.
- **Sharpening (Dec 13, static): curve block +0x4C/+0x4E, register 0x9B600A50, in the colour unit.**
  Both builders call `FUN_6f1fee1b`, which (when sensitivity, ucType, sharpness or picture mode
  changed) sets:
  - block +0x4C (u16, low half of 0x9B600A50) = `FUN_6f1ff638`: an 8-point table interpolated by
    shSv (`FUN_6f20154b`), rising with ISO, 7, 7, 8, 9, 11, 14, 18, 18 (0x6F310386; the same for
    every `ucType`). It does not depend on the sharpness setting: most likely the coring threshold
    (how much fine contrast counts as noise and is not sharpened).
  - block +0x4E (u16, high half) = `FUN_6f1ff6c2`, the **sharpening strength**: an 8-point table by
    shSv falling with ISO (37 down to 30, or 30 down to 24 for `ucType` 2, 4, 5; tables
    0x6F31038E/9E/AE/BE/CE), times gain[base + sharpness] / 256 from 0x6F3103EC (64, 96, 128, 160,
    208, 256, 304, 352, 400, 448). base is 0x6F3103E6[picture mode] (6, 5, 4, 4, 6 for local+0x25
    0..4), or 4 when local+0 bit 0x40000 is set; sharpness is the menu value (local+0x1D, signed).
    So Natural at sharpness 0 is gain 256 = 1.0, and each step is about 0.2.
  - For `ucExpose` 'J' and 'S' both tables are all zero: no sharpening (the noise filter is skipped
    for those codes too).
  A look can set its own sharpening in the same hook as the matrix and curve, by writing +0x4E (and
  +0x4C) after the stock build; a softer film look would lower +0x4E. Not tried; the register
  meaning is inferred from the inputs only.
- **Grainy Film (static, Dec 13; corrected Dec 22): it adds a stored grain texture.** Its codes are `ucExpose` 0x4A (stills)
  and 0x53 (movie), as on the E-PL3: the movie module's debug command prints `ROUGH_MONOCHROME` and
  sets property 0xC011 to 0x53 (0x6F55F1BB). All 62 comparisons with 0x4A/0x53 in main-code-01 were
  checked; the image-related ones make this recipe:
  - **Monochrome develop:** the stills setup `FUN_6f59c774` sets ctrl `ucFunc` = 1 (0x6047CC95) for
    the mode 4 pass, and `FUN_6f5a0fec` clears ucMonoFilter/ucMonoColor. ucFunc 1 makes the matrix
    builder combine again (step 2 of `FUN_6f1feff7`) and skips unit 6's copy-out steps.
  - **No noise filter and no sharpening:** unit 6 is skipped and both sharpening tables are zero
    for these codes (above).
  - **A grain texture, mixed in by the hardware** (`FUN_6f59beef` sends these codes to `FUN_6f59d0c5`):
    1. `FUN_6f59d1dd` reads 0x240000 bytes of resource type 10 into 0xA51C6260 and widens them to a grey
       picture (Y = the byte, chroma 0x80) at 0xA4D46260. The bytes are flash 0x41560400, which is block 2 of
       the image (`02.OE-0106`, at 0x3E0): **1536 x 1536 white noise**, values 0–63, mean 25.7, standard
       deviation 19.1, no correlation between neighbours, no seam at the wrap (`tools/grainblock.py`).
    2. `FUN_6f59d240` tiles it across the frame into 0xA3604A60 with three `img_exec` passes (mode 23) and
       copies it down with `FUN_6f5a04d9` (mode 26). Steps 1 and 2 are skipped when the last
       filter was already Grainy Film (0x6047CBF4).
    3. The mode 4 develop writes the 4032x3024 picture to 0xA1E2D260.
    4. `FUN_6f592b9c` (mode 24, a hardware pass) mixes the picture and the texture into a buffer it was
       given, with weights 0x100 and 0x100 (IMG_PARAM +0x54/+0x56). The soft focus filter calls the same pass with
       0x96 and 0x6A, which sum to 0x100. Here it is picture + texture, clipped at 255
       (camera test 80: all 96 luma samples). In memory the tiled texture's chroma read 0, not 0x80, and the mix kept the
       picture's 0x80, so chroma seems to be added as plain bytes too; no coloured picture has been through it.
    5. A second pass (`FUN_6f5a026d`, mode 23) writes the result back to 0xA1E2D260 through a fixed tone curve,
       0x6F30C288: a steep S, black up to input 33 of 255 (which also takes off the texture's mean) and 429 of 1023 at
       input 128. `FUN_6f1fec7f` picks it for art filter passes with ulFlag bit 0x100, which this path asks for
       (bit 0x2 of its request); other mode 23 passes get the straight line at 0x6F310BA2.

    The JPEG is then encoded from 0xA1E2D260 by a mode 21 pass (`FUN_6f59bf4b`), so every art filter shot already takes
    the develop, change, encode route a look with this texture would need. Camera test 80 timed it: develop 0.15 s,
    mix 0.49 s, curve 0.09 s, small copies 0.11 s, encode 0.48 s.

    The old note took step 4 for a copy of the picture and missed steps 1 and 2.
  - **The adaptive curve** belongs to the mode 4 develop (step 3), not to the second pass: mode 23 loads no +0xE4
    curve. `FUN_6f5a0fec` points IMG_PARAM ulAddr (+8) at the image buffer the statistics are read from, for these codes
    (and Cross Process), and `FUN_6f1ffb8f` -> `FUN_6f1eedef` -> `FUN_6f1eec0d` builds the curve (+0xE4, buffer
    0x603F7530, registers 0x9B612800) from a histogram of 16-bit samples there: three levels clamped to
    8–0x114, 0x170–0x270 and 800–0x3F4, joined by straight segments into a 1024-entry table, which the stock
    gamma curve is then put through. A hard, image-adaptive contrast curve.
  - The exposure module only lists 0x4A among the art codes; the other hits are file names ("JPG").
  So its grain is this texture, plus the sensor's own noise left unfiltered and pushed up by the adaptive curve. The
  Tcp unit is not set by any of these branches. Ways to add grain to a look:
  - the camera's own noise with the filter turned down (what `filmlook` does): real grain that grows with ISO.
  - **the camera's texture and mode 24 pass**, which would also give grain at low ISO without a CPU loop over 12 M
    pixels. It needs the two-pass route (develop to memory, mix, encode), next item. Not tried; about 0.5 s a
    shot by the times of camera test 80.
  - a CPU pass over the raw or YCbCr buffer: too slow (test 9, below).
- **A normal colour still by way of memory (Dec 22, static; passed in camera test 81).**
  - **What picks the route:** `FUN_6f59c70c` turns the shot's picture mode (+0x6F00 of the shot state) into a class: 0 normal,
    1 Pop Art and the like, 2 (0x49, 0x52), 3 Soft Focus, Grainy Film and 0x56/0x58. For any class but 0, the task before the JPEG
    (`FUN_6f5a2980` -> `FUN_6f5a2d5e` -> `FUN_6f59beef`) runs the filter's recipe, if it has one. The JPEG function `FUN_6f59f846` then develops
    and encodes in one pass (`FUN_6f59fbc3`) for classes 0 and 1, and encodes from 0xA1E2D260 for 2 and 3.
  - **Colour works in stock:** Soft Focus (0x45, `FUN_6f59ca41`) develops in colour (mode 4, ucFunc 0), blurs a copy and mixes
    it in with mode 24, in place (output = first input), weights 0x96 and 0x6A. With test 80's chroma (0x80 + 0 gave 0x80), a
    texture with chroma 0 should leave the picture's colour as it is.
  - **The filters' buffers are raw buffers.** The pool (`FUN_6f204106`) has 8 raw frames of 0x134B380 bytes from 0xA0AE1EE0 up to the JPEG
    heap. 0xA1E2D260 is the second frame, and the tiled texture and its source cover the third and fourth. A shot in P may
    have the next raws of a burst there, so a look must not use these addresses. How the camera keeps a burst
    off them in ART was not found.
  - **The JPEG heap has room:** `FUN_6f204720` / `FUN_6f204784` (allocate, free; semaphore; an allocation waits until it fits) hand out runs
    of 16 blocks of 0x278C00 bytes from 0xAA53BAE0. A 4032x3024 picture takes 10 blocks and leaves 189 rows of the same width
    for a strip of texture. A JPEG with its preview takes 5 blocks in Super Fine, 3 in Large Fine, 2 in Large Normal (sizes from the
    table at 0x6F2C44C0; which row is which quality is inferred from the sizes).
  - **Never wait for the picture while holding the JPEG buffer.** `FUN_6f59f7b6` allocates the JPEG first. If earlier JPEGs push it to
    the middle (blocks 4 to 9 in Large Fine), 10 blocks in a row never come free and the camera hangs. The other
    order can hang too (picture in the middle, Super Fine). So: take the picture's blocks without waiting, or with a time limit, and
    develop the stock way when there are none. In a burst, some shots would then have no texture.
  - **Hook point:** the `img_exec` hook does it, no new one is needed (`plugin/memshot`, camera test 81, passed): on the stills ctrl
    (0x6047D0B0, modes 0 and 1) it runs a copy of the ctrl in mode 4 to memory, then answers each call of the camera's retry loop
    (`FUN_6f1ede17`) with a mode 21 pass and hands size (+0x2C) and status (+0x44) back.
    The first call of a normal still has +0x8E = 3 and only measures (0x2D70 always comes back), the next ones have 1 and the
    budget in +0x2C; the mode 21 pass must take +0x8E over, or the quality differs from the camera's. The camera's heap search
    (`jpeg_heap_find`) returns 0 when nothing fits and does not wait: run in the simulator for all 65536 states of the 16 blocks.
    Or `FUN_6f59fbc3`, one caller. In its place: allocate; develop with the ctrl that `FUN_6f5a0b0a` makes (the stock
    mode 4 setup for normal shots; it takes input, output and size from its second argument); mix strips of texture in place with
    `FUN_6f592b9c`; encode with mode 21 as `FUN_6f59bf4b` does; free. The second weight is the grain's strength. The texture's mean is
    25.7 at full weight, about 6 at a quarter. The look's curve can take it off the midtones only: it runs in the develop, before the
    mix, so it cannot go below 0 and the deepest blacks still end up lifted. The rest needs a curve after the mix (below).
  - A mode 4 develop at full size gives the same picture as the stock pass (camera test 81).
  - **The strip (`plugin/grainmix`, camera test 82, passed for single shots):** behind the picture (from test 83 on: before it), 160 rows (from test 84 on: 84, with 42 passes of 72) of 4032 pixels made from 241,152 bytes of texture read
    with `flash_read` (`FUN_6f1bf219`: the flash task does it, so any task may ask); each row starts at a random place in them, and
    each of the 21 mix passes (144 rows, in place) at a random place in the strip. In test 82's six photos the largest repeat matches
    5 to 9% of the frame's grain, and no step shows at the pass edges. With mode 24 the hardware gets the picture as 8064 plain bytes a row (`FUN_6f592b9c` with +0x1F = 0), which is
    why colour bytes are simply added and the strip's must be 0. Stack: the stills task (0x3C, `FUN_6f59f074`) has 0x1700 bytes;
    the filter task (0x3E, `FUN_6f5a28df`), which does the same read and mix, has 0x900.
  - **Seen in test 82:** out = min(255, picture + (texture x weight2 >> 8)) with weight1 0x100, byte for byte, so the weights need not
    sum to 0x100. Loading 241,152 bytes takes 12 to 18 ms, widening them by the CPU 0.37 s, 21 mix passes 0.79 s.
  - **A curve after the mix, to take the texture's mean off (Dec 22; `plugin/grainmix`, camera test 83, passed for single shots).** Grainy Film's second pass
    can be used, with a table of our own:
    - Not inside the encode: mode 21's route (`FUN_6f203b51`) has no node 4, so no curve. It takes a mode 23 pass, whose route
      (`FUN_6f203c48`) gets node 4 when ctrl+0x34 has 0x20000000.
    - `FUN_6f1fec7f(block, ctrl)` (one caller, `FUN_6f1fce8a`, the handler of modes 16, 21 to 23 and 28) has only two curves: Grainy Film's
      (black up to 33, too strong) and a straight line. So: hook it, and after it returns put our table at block +0xE0. The ctrl pointer comes
      straight from `img_exec`'s caller, so the hook can compare it with our own ctrl. Never follow +0x3C to tell (test 79).
      Entry bytes `92 f1 d6 fc cc 02 01 01 00`: two register moves and a 6-byte constant load (8 bytes).
    - It does not set the sharpening (+0x4C/+0x4E) or the white balance (+0x24 to +0x34), and nothing clears the block between passes,
      so the develop's values are still there. In test 83 it held 0x001E0007, the develop's. +0x18 = 0x10102 (0x11100 in the develop) may switch both off; Soft Focus runs the
      same pass on colour straight after a develop. Zero +0x4C to be sure.
    - The upload (`FUN_6f1f5b0f`) copies the 256 values only when the pointer changes: a constant table for each strength, never one that is
      rewritten, and not 0x603F7730.
    - Memory: a second picture does not fit. Put the strip and its source at the start of the 10 blocks and the picture at +0x176000
      (its end is the end of the blocks). After the last mix, run the curve in bands from the top, each written 0x176000 lower.
      A band of up to 189 rows never writes over rows still to be read (21 x 144, or 18 x 168). The result starts at the blocks' start.
    - Time: 0.38 to 0.42 s in 21 bands (one full pass in test 80 took 0.097 s).
  - **Short passes cost 15 ms more each than their share of a long one,** in the mix (0.79 s in 21 passes, 0.488 s in one) and the curve alike.
    The hardware itself loses only 1 to 4 ms a pass (test 80's tiling passes). Most likely a live view pass is let in between, for
    `img_exec` takes its semaphore (id at 0x6F1AC6EE) for each pass. Camera test 84 (passed): holding it, 42 mix passes took 0.57 to 0.59 s, about 2 ms a pass more than
    one full pass, and 21 curve passes 0.13 to 0.14 s; each time it was let go, getting it back took 8 to 13 ms. Who holds it then is inferred. `grainmix` holds the semaphore for up to
    0.15 s and runs its passes with `FUN_6f1ee184` (`img_pass`), which is `img_exec` without it.
  - **In `filmlook` (`plugin/filmlook/grain.c`, Dec 22; card tests 85 and 86 passed).** RAW + JPEG in Super Fine leaves no room: 13 of the 16 heap blocks are in use when
    the JPEG is made (9 when the RAW's 3200 x 2400 preview is made, before it), so it gets the noise filter grain. RAW Data Edit uses the same stills ctrl and has room (4 blocks in use): texture.
    **Without heap room it uses raw frames (Dec 22; card test 87 passed: texture for RAW + JPEG, eleven RAWs whole; a sequence starts with all eight frames taken, so its first photos get the noise filter grain).** The pool is class 0 of the camera's buffer classes: ids 1 to 8, a byte each
    at 0x603F7960 (1 = taken) and their count at 0x603F7968 (u8). `FUN_6f20452e(&id, class)` takes one (class 0: `FUN_6f2049a6`, the lowest free) and `FUN_6f20457f(id)`
    gives it back; `FUN_6f2045d1(id)` is its address. The shutter goes through `FUN_6f21bf2c` / `FUN_6f21c004`, under the semaphore at 0x6F1AC704, and with no frame
    left it does not shoot (`FUN_6f408549`, `FUN_6f3f500c`). Classes 4, 8, 0xA and 0xC are other names for the same memory with their own counts (0x603F7A17, 7A35,
    7A65, 7ABC). The plugin marks two free neighbours under that semaphore, only when at most 3 frames are taken, the still's raw is a marked class 0 frame and
    the other counts are 0, and gives them back before the still ends. Grainy Film uses frames 2 to 4 at the same point without marking them.
    The curve eases back to white from 190 up, taking off less than the texture's mean there, so bright areas come out higher: 9 at 0x80 for brightness 220 with a smooth step (test 85),
    about 5 with a cube (test 86). Grain that reaches 255 in the mix is cut off there, whatever the curve.
    What the look's own hooks must know about our passes: the develop is a mode 4 build, as the camera's last pass of each still is, so it must not count as a photo for EXIF; the noise
    filter's hook acts in modes 0 and 1 only, so the two grains never add up; the look's channel tables (toning) are written for the develop,
    not for the mix, curve and encode. The builders get the IMG_CTRL pointer `img_exec` was given (`FUN_6f1fc9ff`: A1 kept in A3 and passed on).
  - **ctrl +0x95 is the bits a sample** (`FUN_6f202800`: 8, 9, 10, 12, 14, else 16). `FUN_6f592b9c` with +0x1F = 1 passes its +0x1E there and keeps
    the width, so 0x10 mixes 4032 words of 16 bits a row, not 8064 bytes: half the samples. **Test 84: not usable as it is.**
    The hardware works in 14 bits: `out = ((in1 >> 2) + (((in2 >> 2) * weight + 0x80) >> 8)) << 2`, colour byte high, brightness low (32 of 32 logged words). So brightness
    keeps 64 levels, and past 255 it wraps to black and adds 1 to the colour byte. Passes 0.36 to 0.37 s instead of 0.57 to 0.59 s.
    - The camera's own route, handler and block code, run in the simulator on the plugin's ctrl: the same units as Grainy Film's and Soft
      Focus's passes, our curve in the block, a unit matrix, and no colour unit in the encode.
    - **Brightness only, colour bytes unchanged** (test 83: all 32 logged colour bytes the same, brightness within 0.5 of our table / 4). The same table is brightness only in a develop
      (`looklab/camera.py`), and Soft Focus sends colour through this pass, but with the straight line.
- **The JPEG encoder and the grain hook point (Dec 13, static).**
  - The JPEG encoder is part of the image pass: registers **0x9A800000**. `FUN_6f1f3830`, called
    from the engine start `FUN_6f1f3f6c`, programs it on passes with flag 0x20000 (output node 0xD); its quantization tables (the
    standard JPEG ones in zigzag order at 0x6F3038E4, pointer table 0x6F303B20) go to 0x9A801C00 /
    0x9A801C80 (`FUN_6f1f39f2`), the Huffman tables from 0x6F303964 (`FUN_6f1f3a56`). It writes
    0x9A800008 = 1 for `ucMode` 0 and 1 (table 0x6F303B00), else 0: in modes 0/1 the encoder takes
    the pipeline's output directly.
  - **The stills JPEG is one pass.** The shot function `FUN_6f59f846` first calls `FUN_6f59fbc3`:
    ctrl+0 = the image buffer (`FUN_6f2045d1`), ctrl+0x1C = the JPEG output (+0x9000 for the
    header), ctrl+0x8C = the quality (property 0xCFA2), `ucMode` 1, then `FUN_6f1ede17`, which runs
    `img_exec` and retries up to 10 times when it returns 0x2D70/0x2D71 (output too big, quality
    adjusted by `FUN_6f1ee24f`). So the raw image is developed and encoded in one hardware pass,
    and **no developed frame sits in memory before the JPEG**. The mode 4 pass that follows makes
    another image (most likely the rec view; not traced).
  - The art filters of classes 2 and 3 are the exception: their path (above) develops to a full-size YCbCr frame in memory
    (mode 4, 0xA1E2D260) and encodes in a second pass.
  - **So the grain hook point is `img_exec` itself** (`firmware.toml` `img_exec`, hook span
    `mov a0,a2; mov (0x34,a2),d0; btst 2,d0`): before calling the original for a stills pass with
    `ucMode` 1, add grain to the raw image at ctrl+0. The colour unit, the curve and the encoder
    then treat it like sensor noise, and the noise filter (unit 6) softens it unless Noise Filter
    is off. Still unknown: the raw buffer's layout (bit depth, packing, size fields) and how long a
    12 M pixel CPU pass takes. A small plugin that saves a crop of ctrl+0 to the card and times a
    pass over it would answer both: `sdk/projects/rawdump` (built, simulator-tested, not yet run on
    the camera) saves the control block, IMG_PARAM and three 16 KiB pieces of ctrl+0 to
    C:\RAWD0001.BIN, times 1 MiB passes over it, and logs every pass of the shot with its time.
    **Camera (Dec 13, test 7, `RAWD0001.BIN`):**
    - **Packing:** 12-bit samples, 10 per 16 bytes. The 15 data bytes are a little-endian 120-bit
      number with sample 0 in its low 12 bits; byte 15 is always 0. Samples two apart in a row
      differ by about 100, neighbours by about 370: a Bayer row.
    - **Rows:** 4,100 samples (410 groups, 6,560 bytes) from one row to the next: rows two apart
      correlate at 0.89–0.92 at exactly 8,200 samples in all three crops. ctrl+0x48 holds u16
      0x0FFC (4,092) and 0x0C0C (3,084), most likely the raw frame's width and height with its
      margins, so 8 samples of each row are padding. ctrl+0x68 is 0x0BD0 × 0x0FC0 (3,024 × 4,032,
      the JPEG). So the buffer is about 3,084 × 6,560 bytes = 19.3 MiB.
    - **Black level:** already subtracted. Dark samples pile up at exactly 0 (0.7 % of a dark
      crop) with a smooth spread above. So black is 0 here, not 256. The white level is not seen
      (the brightest crop sample is 2,586).
    - **Bayer phase:** not known yet. Brightness grain per 2x2 quad does not need it.
    - **Time over the buffer, per MiB** (simple word loops inside the hook): uncached read
      162 ms, cached read 79 ms, uncached read + write 657 ms. Over 19.3 MiB: about 1.5 s just to
      read it cached, about 12.7 s for an uncached read + write. The camera's own mode 1 pass takes
      0.26 s. So a CPU grain pass costs seconds per still: it must run cached (then a D-cache
      write-back), and even then expect about 3 s or more.
    - **The passes of one JPEG still**, in order: mode 5 (raw in, 520 × 394 out, 133 ms), mode 6
      (380 × 512, 5 ms), **mode 1** (raw in, 4,032 × 3,024, status 0x2D70, 263 ms), **mode 0**
      (the same raw in and the same output buffer, status 0, 267 ms), mode 5 again, mode 6 again,
      mode 4 (640 × 480, the review image, 290 ms) and mode 21 (160 × 120, the thumbnail, 25 ms).
      Mode 1 returned 0x2D70 and mode 0 then ran the full size again from the same raw buffer, so
      the JPEG may come from mode 0, not mode 1. Grain added before mode 1 stays in the buffer for
      mode 0, so the plugin still adds it once. Modes 5 and 6 read the raw buffer before mode 1, so
      they see it without grain.
    - Live view: 1,727 `img_exec` calls in the first 30 s (about 58 a second), all modes 8/9.
    - The shot's JPEG (ISO 5000, Large Normal) looks stock, but has no embedded preview image
      (maker note CameraSettings 0x0100–0x0102 all 0) although the mode 4 pass ran. A stock Large
      Normal shot has none either, so the setting leaves it out, not the probe's ~0.9 s. The
      maker note's black level is about 64–68 (ISO-dependent), so the 0 seen in the buffer means
      black is subtracted before development.
    `sdk/projects/grain` is the draft grain plugin on the same hook: one triangular random value
    per 2x2 Bayer quad (grain in brightness, not colour), scaled by the distance from black or
    white, added once per raw buffer (the JPEG size retry runs the mode 1 pass again on the same
    buffer). Since test 7 it works on the packed layout: 16-byte groups of 10 samples, rows of 6,560
    bytes, black 0, the frame size checked at ctrl+0x48. Each pass checks that every group repacks to
    its own bytes. By default it is a dry run (computes the grain, writes the original words back
    through the cache, flushes), to time the real cost per still on the camera (test 9);
    `-DGR_WRITE_GRAIN` writes the grain. Simulator-tested.
    **Camera (Dec 13, test 9):** too slow. A dry-run pass covers about 46 rows a second (5 µs a sample),
    about 67 s for the image, and a RAW+JPEG still runs mode 1 twice.
  - The other way, a post-develop grain, needs the camera's two-pass route (as Grainy Film does):
    hook after the mode 4 develop, change the YCbCr frame, then let it encode. Harder to force.
- **ctrl and the local block:** ctrl+0x3C is the IMG_PARAM pointer, but only in passes whose handler
  reads it. Seven callers of `img_exec` leave their stack's old contents there: `FUN_6f1fb361`, `FUN_6f562be0` (the border fill
  when live view changes frame) and `FUN_6f569a03` (mode 23), `FUN_6f568091` (16), `FUN_6f5a04d9`, `FUN_6f5a0d50` and
  `FUN_6f5a3846` (26). A hook must not follow it there (camera test 79 froze). `FUN_6f1fd007` copies:
  - local+4: &ashMat (IMG_PARAM+0x10); local+0x18: shSv
  - local+0x1D–0x21, +0x23: sharpness, contrast, gradation, `ucExpose`, saturation, noise filter
  - local+0x25: picture mode through the map 0x6F3105B0 (ucColor 0..5 -> 0, 0, 1, 2, 3, 4; 6 and up -> 1)
  - local+0x26: ctrl ucFunc (+0x99); local+0x27: the mono filter; local+0x2B: `ucTcp`
  - local+0x22: `ucType`; local+0x1A: an ISO band 0..7 from shSv
  - local+0x1B: a look class from `ucExpose`, through the table 0x6F310658:

    | `ucExpose` | Class |
    |---|---|
    | 0x15 | 1 |
    | 0x19 | 2 |
    | 0x1D | 3 |
    | 0x20 | 4 |
    | 0x25 | 7 |
    | 0x24, 0x2D, 0x32 | 8 |
    | 0x45, 0x4E | 9 |
    | 0x46, 0x4F | 10 |
    | 0x47, 0x50 | 11 |
    | 0x48, 0x51 | 12 |
    | 0x49, 0x52 | 13 |
    | 0x56, 0x58 | 17 |
    | 0x55, 0x57 | 18 |
    | anything else | 0 |

    The pairs follow the E-PL3's art filter codes (there 0x47/0x50 is Pale & Light Color, 0x48/0x51
    Light Tone, 0x55/0x57 Cross Process). The E-P2's own names for these codes are not confirmed.
- **The tone curve:** the selector `FUN_6f1ffda2` (called by the tone setup `FUN_6f1feed5`) picks a
  10-bit curve. There are 56 curves of 256 u16, 0x200 apart, at 0x6F305888..0x6F30CA88.
  - Art and scene codes pick fixed curves: for example 0x47/0x50 -> 0x6F30BC88, 0x55/0x57 -> 0x6F30C688.
  - With `ucTcp` 0 and gradation 1 or -1: 0x6F30B488 or 0x6F30B688.
  - Otherwise, the curve pointer comes from the RAM table 0x6038AEE0 (0x6038AF0C for picture mode
    class 3), at index (0x6F30E29A[picture mode class] + contrast).
  - **From ISO 6400 up only** (shSv 2816 or more; 256 per stop, ISO 100 = 1280), it composes the curve through a
    second table into the RAM buffer **0x603F7730** and returns that buffer. Below that it returns the ROM curve
    itself. The table goes by shSv (0x6F30CA9A from 2816, D29A from 3072, DA9A from 3328), and all three hold the same
    values: shadows darker (input 128 -> 83 of 1023), within 1 of the input from 208 up. `ucType` only picks which copy of
    the limits is read, and those are equal too. (Corrected Dec 22: the note said the table went by `ucType`
    and was always used.)
  - `FUN_6f1feed5` stores the pointer at curve block +0xE0.
- **The other curve-block pointers:** set by `FUN_6f1fd3a7`.
  - +0xE4 is the gamma curve, set by the three builders unless Cross Process (modes 16 and 21–23 set 0): `FUN_6f1ffb8f` returns a ROM curve picked by
    `ucType`, `ucTcp` and local+0x29. Only for `ucExpose` 0x4A/0x53 is it computed into 0x603F7530
    (`FUN_6f1eedef`). (Corrected Dec 20.)
  - For 0x55/0x57 (Cross Process), `FUN_6f1ffd5e` instead sets **three channel curves** at +0xE8,
    +0xEC and +0xF0: 0x6F307C88 / 7E88 / 8088, or 0x6F308688 / 8888 / 8A88 when ulFlag bit 0 is set.
- **The upload** (`FUN_6f1f5b0f`; the curve block sits at ctx+0x264, so ctx+0x344 is block +0xE0):
  - ctx+0x344 (block +0xE0) goes to **0x9B610000**, 256 u32. It is only reloaded when the pointer
    changes, or always when it is 0x603F7730.
  - ctx+0x348 (block +0xE4) goes to 0x9B612800, on the same rule for 0x603F7530.
  - With ctrl+0x34 bit 0x20000000 and `ucExpose` 0x55/0x57: ctx+0x34C/350/354 go to
    **0x9B610400 / 0800 / 0C00**, per channel, in place of +0xE4. Each path clears the other's cache mark
    (0x6038A174 against 0x6038A178..180), so 0x9B612800 most likely writes all three tables at once, and the
    stage is in use in normal passes too (Dec 20, static; not tried). The flag is the art filter flag
    (`FUN_6f59c70c`); no colour unit register was found that switches the stage on. See the project's
    `docs/notes/ep2/19-toning.md`.
- **Hook points for a film curve:**
  - After `FUN_6f1fd3a7` (stills) or `FUN_6f1fe82f` (modes 8/9) return, set curve block +0xE0 to the
    look's own table.
  - Not by writing the look's curve into 0x603F7730: the camera uses that buffer only from ISO 6400 up (above).
  - Both functions are below 0x6F371000, so they are in RAM from the start of boot.
  - Calls: `FUN_6f1fd3a7` is `CALL [D2,D3,A2,A3],0x1c` (`RET [A3,A2,D3,D2],0x1c`); A0 = curve block,
    A1 = ctrl, D0 = local block. `firmware.toml` has it as `img_curve_build` (hook span `mov a1,(4,sp); mov (0x3c,a1),a2`), and the modes 8/9 builder as `img_curve_build89` (same span); `sdk/projects/looktest` uses it. **Camera (Dec 13):** both hooks run. Live view builds through
  `img_curve_build89` at about 60 builds a second, all mode 8 (mode 9 never ran). Each still
  (RAW+JPEG) added 2 builds to each of modes 0, 1 and 4 through `img_curve_build`, so mode 0 also runs for
  a still, besides the 1 and 4 found statically. The posterize curve shows in live view and in every
  JPEG, including Pop Art, and red looked blue in live view. Stock values seen: matrix rows
  165 −24 −13 / −16 168 −24 / −1 −38 167 (P, Natural, ISO 640), curve 0x6F308E88, sharpening 26–30 with
  coring 7–14. In Pop Art live view the matrix is 179 −36 −15 / −22 176 −26 / −5 −50 183 and the curve
  0x6F30BA88. Against a stock shot of the same pen (`PC134733.JPG`), the JPEGs
  have red and blue swapped: the near clip is blue in the stock shot and red with the plugin, and the far
  clip, the label's box and its logo trade colours the same way. So the matrix and the curve both reach the
  JPEG. Sharpening off cannot be judged from these shots: the posterize hides the edges.
- **The colour matrix** (Dec 12, static only):
  - Path: IMG_PARAM `ashMat` (+0x10, 9 s16) -> the fill step stores its address at local+4 ->
    `FUN_6f1feff7`, the first call of the tone setup `FUN_6f1feed5`, builds the matrix -> curve block
    **+0x38..+0x49** (9 s16, packed into 5 words) -> written to the image processor at
    **0x9B600A3C..0x9B600A4C** by `FUN_6f1f4d97`.
  - `FUN_6f1feff7`:
    1. combines `ashMat` with `FUN_6f1ff366`;
    2. combines again for `ucExpose` 0x46/0x4F (look class 10) or a nonzero ucFunc;
    3. adjusts when local+0x32 / +0x31 are set, reading properties 0xCDAA / 0xCD9A;
    4. normalizes with `FUN_6f1ff5c5`: off-diagonals are kept (m1 and m7 rounded down to even), and
       each diagonal is set to 0x80 minus its row's off-diagonals, so **1.0 = 0x80 and every row
       sums to 1.0** (neutral greys stay neutral).

       In the middle row, m3 and m5 are both rounded down to even if their sum is odd, so m4 is even
       too: all three green-column entries leave the normalizer even.

    `FUN_6f1ff366` is a 3x3 multiply, out = A x B with each sum shifted right by 8 (`>> 8`, no rounding). The old
    Ghidra module showed it as only zeroing its output; read Dec 22 with ghidra-mn103
    (`notes/ep2/01-firmware-and-cpu.md`). In step 1, A is the table entry for the saturation (local+0x21 plus an
    offset by local+0x25) and B is `ashMat`.
  - The curve block reaches the hardware as one bank: `FUN_6f1f4aa0` copies each context block to
    its register bank, and the curve block (ctx+0x264 = 0x603F55BC) goes to **0x9B600A00**. Other
    fields of that bank: block +0x2C/+0x30 (white balance gains from IMG_PARAM +0x22..+0x28, scaled
    by `FUN_6f1fed89`) -> 0x9B600A28/2C. Block +0xA0 (`FUN_6f1ffa4c`/`FUN_6f1ffa85`: saturation
    tables times 0x90/256 and 0xB6/256, the YCbCr factors 0.564 and 0.713, so Cb and Cr gains)
    -> 0x9B600AA8. The tone curve pointer (+0xE0) is uploaded separately (above).
  - `FUN_6f1fd59e` also writes the matrix x2 into the shooting state (+0xE96..+0xEA6), probably for
    the maker note.
  - **Hook points:**
    - Before `img_exec`, replace `ashMat` in IMG_PARAM, as on the E-PL3. The camera still combines
      and normalizes it, so only the off-diagonals count.
    - Or after `FUN_6f1fd3a7` / `FUN_6f1fe82f`, overwrite curve block +0x38..+0x49 directly. This is
      the same hook as the tone curve, so a look can set both in one place.
    - **White balance gains (static trace, Dec 17; `research/ep2/ghidra/out/wb_trace.txt`, `wb_callers.txt`):**
      `FUN_6f1fed89(block, IMG_PARAM)` reads `usRgain` (+0x22), `usGrgain` (+0x24), `usGbgain` (+0x26) and
      `usBgain` (+0x28), takes the largest, picks a shift `s` of 0 to 4 (0 up to 0x3FF, 1 up to 0x7FF, 2 up to
      0xFFF, 3 up to 0x1FFF, else 4), and writes block +0x36 = s, block +0x2C = (Grgain >> s) << 16 | Rgain >> s and
      block +0x30 = (Bgain >> s) << 16 | Gbgain >> s (the colour unit's 0x9B600A2C/30). It is called inside
      `FUN_6f1fd3a7` (6F1FD3E9, stills and mode 0) and `FUN_6f1fe82f` (6F1FE85D, modes 8/9), that is inside the two
      builders `filmlook` already wraps, with IMG_PARAM = `*(ctrl+0x3C)`. Two more call sites are not traced: inside
      `FUN_6f1fea0d` (6F1FEB14, called from 6F1FCCA3) and a function ending 6F1FCF5D.
      **Hook plan (not built):** in `fl_build` and `fl_build89`, before the original, multiply IMG_PARAM +0x22 and
      +0x28 by the look's factor (saved first) and put them back after, so the builders' own shift is chosen from the
      new values and nothing compounds if IMG_PARAM is reused. A menu WB shift is probably the same thing: photos with
      G-M G-2 recorded gains R 424 -> 440 and B 356 -> 370 (x1.0377, x1.0393; Grgain 256 and Gbgain 258 unchanged),
      and A-B +2 recorded R 440, B 340 (x1.0377, x0.955), the maker note's 0x2040 / 0x100 values with 256 = 1.0.
      Unconfirmed: that the maker note's gains are IMG_PARAM's, that these writes reach live view and stills as the
      menu shift does (the pixels moved about twice as much as the gains: 8% against 3.8% in R), and what the two
      other call sites build. The camera test: the same scene with G-M G-2 against the look's factors 1.0377 / 1.0393
      at G-M 0; the JPEGs should match.
- **An override switch in IMG_PARAM:** when ulFlag bit 0x10000 is set (local+0x2A), several builders
  take their tables from `pIImgEmode` (IMG_PARAM+4) instead of the stock RAM tables:
  - the Cb/Cr gains come from +0x20/+0x22;
  - three 17-entry byte tables from +0x4/+0x8/+0xC go into the 352-byte block at +0xDC..+0x11C
    (`FUN_6f20189d`);
  - a u16 table comes from +0x1C (`FUN_6f201c72`, otherwise chosen by `ucExpose`).

  What fills `pIImgEmode` and who sets bit 0x10000 is not read; it may be an existing path for
  custom parameters.
- **The Tcp unit** (ctx bit 0x10000, block ctx+0x4C8):
  - `FUN_6f1fd368` passes &ausTcpCmp and &ausTcpCmpSlp, and Asym, Variance and Noise / 10.
  - `FUN_6f2021c3` loads parameter sets from RAM pointer tables 0x6038B0A4.. (by Asym / 10) and
    0x6038B128.. (by Noise / 10), and writes Strength and Sat as x/100 in 1/64ths.
  - The movie module sets `ucTcp` from camera property 0x9961 (`FUN_6f55b097`), the rest from a table.
  - Whether this is film grain is not settled, but the evidence leans away from grain:
    - For stills, `FUN_6f5a0fec` copies all six values from the shooting state: `ucTcp` from
      state+0x6EFE, Asym +0x1884, Variance +0x18AC, Sat +0x1898, and Noise and Strength from a
      second record (+0x90, +0x91). None of these is chosen by art filter in the code read so far.
    - Property 0x9961 (`ucTcp`) is read at 9 sites and set at none of them (all call the getter
      `FUN_6f1c1124`, not the setter `FUN_6f1c1171`).
    - The firmware's debug command `img prm [rgain] ... [expose] [type] [tcp] [zoom]` (string
      0x6F303E1C, `FUN_6f1f3e7f`) sets `tcp` next to zoom. The movie path builds its record in
      `FUN_6f20abb1`, which reads lens and zoom state. Together with a 7-point curve and slopes,
      this looks more like a lens or tone correction than grain.
    - The unit runs only when ctrl flags bit 0x10000 is set; the mode-0 flag setter `FUN_6f202fdd`
      (table 0x6F310DA4, by `ucMode`) copies that bit into the pass flags.
  - Grainy Film's grain: see "Grainy Film" above (a stored texture mixed in by a hardware pass).
- **Settings to IMG_PARAM:** the movie module reads camera properties through `FUN_6f1c1124(id)`:
  `ucTcp` 0x9961, `ucExpose` 0xC011, `chNf` 0x9719. `FUN_6f1fd007` reads 0x0AA2 and 0x85E1 the same way.

## Loader (Phase 1): what fovea's E-PL3 loader needs, and the E-P2 counterpart

| E-PL3 loader needs | E-PL3 | E-P2 | Evidence |
|---|---|---|---|
| hook: last `call OlyTaskSelfEnd,[],8` of usr1 | 0x6E70A0AB | **0x6F1BB417 in `USTART1`, `call 0x6f55f2f1,[],0`, after the stub's section is copied to RAM** (was 0x6F1BB279 in usr1: no boot on the camera, see "First camera test") | bytes `dd da 3e 3a 00 00 00` (sha256 `119eee89…fa31`), a 7-byte CALL d32 like the E-PL3 site. The target `FUN_6f55f2f1` is `mov 0x38ff,d0; retf`; USTART1 overwrites D0 with the next instruction and reloads A0 before using it, and the following start-task call (`FUN_6f190435`) takes only D0. The site comes after USTART1's two section copies and `call 0x6f533000`. USTART1 (task 90, `FUN_6f1bb2a5`) is started on a normal boot, or by the card updater when it finds no file, never while flash is written. See "Design points" |
| `OlyTaskSleep` | 0x6E6214FC | **0x6F190511** | whole function matches the E-PL3's byte pattern, unique; all 116 CALLs `[d2],8` |
| `OlyTaskSelfEnd` | 0x6E621518 | **0x6F19052D** | Sleep + 0x1C on both; CALLs `[],8` |
| `dbg_puts_hex` | 0x6E70AA34 | **0x6F1BBF74** | all 1,606 CALLs `[d2,a2],0x18` (same as E-PL3); msg in A0, value in D0, e.g. `check_error_status : ` |
| `dcache_purge_all_irqsafe` | 0x6E8ECCE4 | **no wrapper**: call 0x6F19092F, 0x6F2A3E45, 0x6F190950 | mask (= E-PL3 0x6E623B1F), purge (= E-PL3 0x6E634C41), restore: exact byte matches; the E-P2 inlines the sequence (0x6F59D099) |
| `OlyTaskCreate` | 0x6E62158D | **0x6F19056E (no name argument; different argument order)** | An unused Oly wrapper in the same block as `OlyTaskSleep`/`OlyTaskSelfEnd`. It builds a 24-byte packet and calls the kernel's `acre_tsk` at 0x6F1A204E. **Arguments:** D0 = mode (byte; 2 = create and start, like the E-PL3), D1 = exinf, A0 = **entry**, A1 = **stack base** (0 = the kernel allocates from its heap, which can fail with E_NOMEM), caller (4,SP) = priority (u16), caller (8,SP) = stack size. The callee ends `RET [],0x1c`, so call it `CALL 0x6f19056e,[],0x1c`. **Returns** the task ID (> 0) or a negative µITRON error (−11 E_RSATR bad mode, −17 E_PAR priority outside 1..16 or stack < 0x14, −25 E_CTX, −33 E_NOMEM). The kernel checks are read in 0x6F1A204E; the stack path is in 0x6F1A24F2 (base 0 → `FUN_6f1a7c5d` allocates `stksz`). **Packet** (µITRON T_CTSK): +0 mode, +4 exinf, +8 entry, +0xC u16 priority, +0x10 stack size, +0x14 stack base. This is the same layout as the static task table at 0x6F1A8EC8 (105 records of 0x1C bytes = ID + packet; e.g. ID 0x55 `Tsk_USHL`: entry 0x6F1BADE0, priority 11, stack 0x1000, base 0). Priorities used there: 69 tasks at 11, 26 at 4, a few at 1/7–10/12; the maximum is 16 (u16 at 0x6F1ACC84). A second wrapper, 0x6F19058D (`CALL [d2,d3,a2,a3],0x30`), takes a priority relative to the caller's own (via `FUN_6f1a2f8b`, clamped to 1..16) with the stack size at (4,SP). Neither wrapper has a firmware caller. The loader and the SDK's `oly_task_start` use 0x6F19056E on the camera (Dec 12/13); 0x6F19058D is unproven. Task-ID limit (`FUN_6f1a65fd` returns ≤ 0 when no ID is free): range 0..150 on the camera, 107 used with the loader's task and FYKLOG (Dec 13) |
| `rpc_fopen` / `rpc_fread` / `rpc_fclose` | 0x6E7B817D… | **`FUN_6f1ecd7f` (0x6F1ECD7F), one call finds and reads a whole file** | CALL `[d2,a2,a3],0x58`, A0 = request (5 call sites and the RET agree). Request (zero ≥ 0x2C bytes): +0 u16 drive (0 = SD), +4 dir (NULL = card root), +8 11-char 8.3 pattern, +0xC buffer, +0x10 max size, +0x20 out size, +0x24 out start cluster. Returns 0 = loaded, 0xE0C = not found/empty/too big, 0xD0E = card not mounted. Reads whole 512-byte sectors (round the buffer up); stock callers use uncached buffers. **Name check (confirmed Dec 12):** the match callback `FUN_6f1ecded` skips entries whose attribute byte has any of the bits 0x1E set (hidden, system, volume label, directory), so `FILMFX.BIN` must not be hidden. It parses name characters 5–8 with `FUN_6f1ecea3` and keeps the entry only if that value is above the best so far, which `FUN_6f1ecd7f` starts at 0 (req+0x28). The parser stops at the first character outside 0x30–0x66. '0'–'9', 'A'–'F' and 'a'–'f' add their hex value; other characters in that range (e.g. 'G'–'Z', ':') shift the value without adding to it. `FILMFX  BIN` gives 'F' = 0xF, 'X' shifts it to 0xF0, then the space stops the parse: 0xF0 > 0, so it is accepted. A name whose 5th character is a space or below '0' parses as 0 and is never accepted. It runs the FAT search in the caller's task, without a lock found; stock code does the same. Alternative: commands 0x62 (search) + 0x53 (read) to the FILECLBK task via `FUN_6f1bcbce`. Never send 0x61 (mount) in normal mode. Details: `ghidra/agentA_report.md` |
| `fat_mounted` (MOUNTED) | 0x6059C978 | **u16 at 0x60415CF8** (drive 0 = SD; drive 1 at +2) | 5 code references: cleared by FAT init `FUN_6f228f76`, set to 1 by the mount op `FUN_6f22997c` (0x6F229A06), 0 on unmount `FUN_6f229937`; `FUN_6f229018` refuses sector I/O with 0xD0E while it is 0. **Normal-boot mount site: not found (Dec 12).** Every mount reaches `FUN_6f22997c` through `FUN_6f229018` op 0. Routes traced:<br>• FILECLBK command 0x61 → directory op 0: only the card updater (0x6F1ECD74) and drive 1 (`FUN_6f65bc11`) send it.<br>• Command 0x51 → device op 0 (`FUN_6f22fcae`; 0x52–0x56 = ops 2–6): no sender found.<br>• Command 0x31 → media op 0 (`FUN_6f22fe03` → `FUN_6f224b50`; 0x32 unmount, 0x35 format): sent by the audio debug dump (`aud_debug_mount`, drive 0) and by a USB-mode handler (`FUN_6f62e5d9`, drive from `FUN_6f373a3a(0x22)`, likely the remount after USB).<br>• The debug shell's `file mount` (0x6F230078).<br>• Direct callers of the media dispatcher `FUN_6f224b50`. `FUN_6f22207c`, `FUN_6f282bd9` and `FUN_6f59fd65` are not mounts: they pass fixed ops 1 and 2 (corrected Dec 22). Others not read.<br>• 0x01–0x20, the most-used command range, goes through a dispatcher not yet read.<br>The loader doesn't need the site; see "Design points". Check on the camera how long after boot the flag becomes 1 |
| stub area (never-run code, ≥ 340 bytes) | 0x6E7BA37B, `fileiftest_write_rec` | **0x6F542ACE, the `tft` serial-shell command handler, 1,564 bytes (to 0x6F5430EA)** | Same rule as the E-PL3's stub: reached only from the serial debug shell. Chain: the `S_SHELL` console task (0x6F193301, prompt `:-) `) reads characters one at a time from the debug port with echo and backspace (`FUN_6f193279`), and forwards lines to the `Tsk_USHL` user shell (`u_shell`, entry 0x6F1BADE0 in the task table at 0x6F1A9804, prompt `USR> `) through the message buffer whose ID is at 0x6F1AC954. That shell looks the first word up in a 35-entry name/handler table (0x6F2BB5B0, `FUN_6f1bada7`), where `tft` → 0x6F542ACE (prints `[TFT DBG]START`, then subcommands `gets`, `duty`, `i2cr`, `hdmi`…). The only other table copy (0x6F2BB1F4) is read only by `dbgall_usr_do_com` (`FUN_6f1bac0d`), reached only from the `dbgall` command, whose built-in script (0x6F2BB3B4, 12 lines: `app show …`, `take dbginfo`, `exp all`, `mec info`…) never runs `tft`. A raw scan of the whole image for pointers (cached and 0xA… alias) and PC-relative CALL/JMP/CALLS into 0x6F542ACE–0x6F5430EA finds only the two table words. Three apparent d16 JMPs (from 0x6F53E9A5, 0x6F53E9E2, 0x6F53F561) land mid-instruction, so they are byte coincidences. The function starts with `MOVM` (`cf f0`) and ends with `RET` at 0x6F5430E7. sha256 of the 1,564 original bytes: `e32b55fb1398985be882de33a342ac784867cd3a0338e1d62ec09eb12b44721c`. Optional hardening: point both `tft` table words at the `echo` handler (0x6F1BAD01) so that typing `tft` on the debug port can't jump into the stub. Listing: `ghidra/tft1.txt` |
| payload RAM (`load`, `max_size`, stack) | 0x6EA70000, 0x7A000 | **0x6F4F0000, 0x3E000, stack top 0x6F532000 (canary-tested on the camera Dec 12, HDMI not covered; see "Second camera test")** | the gap 0x6F4EF77C–0x6F533000 (0x43884 bytes) between two sections that `FUN_6f1bb2a5` names by their bounds: 0x6F371000–0x6F4EF77C and 0x6F533000–0x6F6043C0. Same kind of gap as fovea uses on the E-M10 II, and the E-PL3's 0x6EA70000 also lies in an FF gap (0x6EA6D29F–0x6EAEEE00). No instruction in the image has an operand in the gap or its 0xA… alias (Ghidra scan, `ghidra/gaprefs.txt`); the 32 aligned words that fall in it are instruction bytes, strings or table bytes, not pointers; the reset code's BSS clears do not touch it. **Loading (Dec 12):** `FUN_6f1bb2a5` loads both sections from flash with `FUN_6f1bf219` (A0 = RAM destination in the uncached alias, 0xAF371000 / 0xAF533000; A1 = flash source, 0x8024FC00 / 0x80411C00; D0 = length; D1 = 0x103), then calls 0x6F533000. Flash and RAM are a linear map (0x8024FC00 − 0x4006EC00 = 0x6F371000 − 0x6F190000), so the gap's flash bytes (all FF in the image) are skipped and never loaded. **Runtime use (Dec 12, static):** Ghidra's saved disassembly is incomplete (it lacks the boot function itself), so the image was also scanned raw. Every 4-byte value at any alignment that falls in the gap (both aliases) gives 104 hits. All are text (`…Pos`, `…Pow`), fill patterns, bytes inside other instructions, or the boot code's own `MOV 0x6f4ef77c,D0` length calculation. The only other `FC`-prefixed immediate (0x6F625AEB) lands mid-instruction. No start/size or start/end pair in the image (aligned start, round size) covers the gap; the hits are u16 pairs and string bytes. Code addresses nothing between 0x6F4EF574 (a loop bound in the first section) and 0x6F53310F. Not covered: addresses computed at run time, and what hardware engines do. **Camera test:** fill the gap with a canary pattern at boot, then check it is still intact after shooting, video, playback, menus and HDMI before using it |

## Loader source (Dec 12): assembled, simulated, and run on the camera

`loader/loader.S` is the E-P2 loader, derived from `epl3/loader/loader.S`, with
`loader/loader.ld` (every symbol it needs is defined).

- **Assembled and linked** with fovea's toolchain (binutils 2.47, `toolchain/build.sh` in WSL
  Ubuntu). The hook is 7 bytes (`dd 55 78 38 00 f0 20` = `call 0x6f542ace,[d2,d3,a2,a3],0x20`); the
  stub is 347 of 1,564 bytes (`oly_task` 0x6F542AF2, `fname` 0x6F542C0E, `msg` 0x6F542C1A). All 10
  firmware CALLs use an encoding the firmware itself uses for that function, or for `OlyTaskCreate`
  its RET. The stock bytes at both sites match the pinned sha256.

- **Pinned bytes:** `loader/patch.toml`, in the format of `epl3/loader/patch.toml`, with
  `loader/loader.lst`. The stub edit covers only its 347 bytes (original sha256 of those bytes in
  the file); the rest of the `tft` handler stays stock.
- **Call encodings:** `tests/test_fovea_loader.py` requires every CALL in the stub to use the
  register list and frame of the firmware's own call sites. `OlyTaskCreate` has none, so the test
  checks that it still has none and that the CALL matches its `ret [],0x1c` at 0x6F19058A.
- **Simulator:** `tests/test_fovea_loader.py` (Linux, fovea's toolchain; it replaced
  `loader/sim/run.py`) re-assembles the source and requires the pinned bytes and the listing, then
  runs 31 scenarios in `mn10300-elf-run` (`test_ep2_loader_in_simulator`). The mocks
  (`tests/loader_sim_ep2/harness.S`) take arguments and
  return as the firmware functions do. `fat_load_file` reads whole 512-byte sectors (tail filled
  with 0xEE) and returns 0xE0C when the card is not mounted, the file is missing or larger than
  the maximum. The card mounts during a chosen OlyTaskSleep. The checks (`sim/check.c`) cover the
  task parameters, the hook keeping D2/D3/A2/A3/SP, D0 = 0 after the hook, the wait (100 × 100
  ticks, then 500), the request fields, the purge done with interrupts masked and restored with the
  PSW irq_mask returned, the status, and the payload's D0/D1/SP (`tests/loader_sim_ep2/check.c`). Scenarios cover: every header
  rejection, empty file, maximum size, one byte over, a size field past the end whose sum matches
  RAM, mount at sleep 5 / 99 (last try) / 100 (too late), no card, no file, read error. All pass
  (Dec 12). Planted bugs (priority 12, 99 tries, sum check or size check skipped) each fail a
  scenario.

Not covered by the simulator: the real kernel, FAT code and timing. Whether 0x6F4F0000–0x6F532000
is really free (canary test), and whether the card mounts within 100 × 100 ticks after USTART1 starts,
need the spare body.

What changed from the E-PL3 loader, and why:

- **Hook at 0x6F1BB417 in USTART1.** It replaces the no-op `call 0x6f55f2f1,[],0` after the section
  copies, and the spawn stub returns instead of calling `OlyTaskSelfEnd`.
- **`OlyTaskCreate` 0x6F19056E.** Entry in A0, stack base in A1, priority (u16) at (4,sp), size at
  (8,sp), `CALL [],0x1c`, no name.
- **Card wait.** The task waits for `fat_mounted[0]` (0x60415CF8), sleeps 500 ticks (SETTLE) so the
  camera's own start-up card access goes first, then calls `fat_load_file` (0x6F1ECD7F) once. That
  function returns 0xE0C both when the file is missing and when the card isn't mounted (the
  directory search fails first), so the flag is checked before the call, not the result after.
- **Cache purge.** The E-P2 has no irq-safe purge, so the task does
  `mov 1,d0; call irq_mask; call dcache_purge_all; mov <psw>,d0; call irq_restore`, as at 0x6F59D099.
- **Header check.** Same FNL2 header; model `E-P2` = words 0x32502D45, 0.
- **`OlyTaskSelfEnd`.** It ends any task except ID 1 through the kernel's exit (0x6F1A2F4E).
  Task 1 lowers its priority and spins. The loader task's ID is above the 105 static ones.
- **Correction:** `FUN_6f1907a9` is not "start by name". It prints an error, labelled with the name
  in A0, when D0 is negative. Tasks are started by ID with `FUN_6f190435`.

## Fn button (filmlook, Dec 13; passed on the camera in test 14)

Key 13 is Fn and its function is setting 71 (key table 0x6F413554); the E-P2's OFF value is 2000, as on the E-P1
(pen-ep-mods, whose E-P1 handlers these match instruction for instruction). The shooting state tables send press
(0x0200000D) to 0x6F3E0B27 and release (0x0201000D) to 0x6F3E0C9A. With OFF both do nothing, so filmlook hooks the
release handler and steps the FILM LOOK setting 266 with camera_info_set (0x6F3BDC1D). No menu data changes. A one-row
menu on the button is not built.

**In menus** (camera, test 20) the release handler runs too, so Fn stepped the look there. The state table is not known to tell
the screens apart (test 21: the press handler got the same entry in all presses, but that any were in a menu is not
confirmed). So filmlook reads the screen: the
display job below says which OSD16 buffer is shown, and Fn leaves the look alone if that buffer is opaque in the middle
of the name's rows and at both edges (`osdtext_menu`). If it cannot be told, Fn steps. The pixel test misses the menu levels above the tabs (test 25), so `fl_menu_up` also counts it as a menu when no curve build ran for 0.7 s: live view builds about 60 times a second and not at all in the menus (the build count stands still through test 23's menu steps). Passed on the camera (tests 27 and 28, Dec 14).

 Passed on the camera (test 23,
Dec 13): no step in the menus or on the super control panel, a step on every press in live view (histogram screen and
Live Control included). In the log every blocked release read opaque 100 with both edges, and no other had edges; the
two UI words read 0 at every release, so they tell nothing here. With `filmlook.log=on` each Fn release logs what was seen, and the UI dispatcher's words
0x60450600 and 0x604505FC.

## Look panel (filmlook, Dec 13; passed on the camera in test 24, from the card)

Buttons do not go through the E-PL3's `appevent_post` (test 21). The key driver posts {u16 flag, u32 event, u32 param}
to a queue of its own (post 0x6F1C2CA7, queue id at 0x603E60F0) through the queue write 0x6F190232, which every task's
messages use: press 0x0200cccc, release 0x0201cccc; OK 4, Up 5, Down 6, Left 7, Right 8, Fn 0xD, INFO 0x83, MENU 0x85,
Play 0x87, half-press 0x100 (test 22; key name table 0x6F369164). A message not passed on is as if never posted, and a
held key sends no repeats. `panel.c` hooks the write, and while the panel is open keeps OK and the arrows, release
included. Fn still arrives through its release handler above, which does not run in playback or on the RAW Data Edit
dialog. The strength lasts until power-off: since test 25 the plugin
only reads the card (a settings save during a photo write likely broke that photo). That image froze the camera; test
28, flashed with no card writes, passed.

## Payload in the firmware image (FLASH loader, Dec 13; booted on the camera in test 13)

`loader.S` assembled with `FLASH=1` (`flash.toml`, `tests/test_ep2_flashboot.py`): the spawn stub copies 0x3E000 bytes to
0x6F4F0000 with `FUN_6f1bf219`, as USTART1's own two calls do (0x6F1BB2BA-0x6F1BB2FA: D0 length, D1 0x103, A0
destination uncached, A1 flash source). The task waits for the card without a limit, loads `C:\FILMDEV.BIN` over the
copy if there is one, and checks the header as before.
- The flash of 0x371000 and of 0x533000 are contiguous (0x8024FC00 + 0x1C2000 = 0x80411C00), and block 0 is 0xFF over
  the gap in stock. So the image holds the payload at block offset 0x36EBE0 and the source is 0x803CEC00 (inferred from
  those two; a wrong source fails the header check and leaves the plugin out).
- The directory search matches all 11 name characters (`?` as a wildcard; 0x6F22CE92-99, compare 0x6F231DB0, static),
  so a `FILMFX.BIN` on the card is not taken for `FILMDEV.BIN`.

## Test payload and file write (Dec 12)

`testpayload/` is the first `FILMFX.BIN`: canary test of the payload RAM gap, plus a report written
to the card. See `testpayload/README.md` for the camera procedure. Built (1,704 bytes) and passes 9
simulator scenarios; not run on a camera.

**Whole-file write: `FUN_6f22c785`**, found through the debug shell's `file memdump NAME ADR LEN`
(handler 0x6F231098, sub-command table of `file` 0x6F230068).

- **Call:** `CALL [],4` (RET at 0x6F22C7A3); A0 = request; D0 = u16 status, 0 = written.
- **Request** (as memdump builds it):
  - +4 u16 operation: 0 = write a whole file (`FUN_6f22c7a6`); 1 goes to `FUN_6f22c96f`.
  - +6 u16 drive: the same drive table as `fat_load_file`, which also goes through
    `FUN_6f22910f`/`FUN_6f22b8a7`.
  - +8 directory: 0xFFFFFFFF means the drive's base directory (drive struct +0x18), which is what
    the shell uses as `/`. The shell keeps its own path string and never changes it.
  - +0xC: path below that directory, or NULL.
  - +0x10: 11-character 8.3 name.
  - +0x14: data buffer, in the uncached alias.
  - +0x18: sector count, 0 = computed from the length.
  - +0x1C: length in bytes.
  - +0x24: timestamp, 0 = filled in.
  - +0x20 and +0x28: written by the callee.
- **Sequence in `FUN_6f22c7a6`:**
  1. Sub-request 2, the same one the shell's `rm` uses: delete the name.
  2. Allocate clusters (`FUN_6f2293ec`).
  3. Write the sectors (`FUN_6f229018`).
  4. Create the directory entry: attribute 0x20, size and cluster (sub-request 4).
  5. On any error, free the clusters (`FUN_6f229549`).
- **Answered on the camera (Dec 12):** step 1 does not fail when the file is missing.
  `FILMFXNW.LOG` (new name) was written with status 0, and so was `FILMFX.LOG` (existing file).

## First camera test (Dec 12): no boot with hook 0x6F1BB279

The loader firmware (hook 0x6F1BB279 in usr1) was flashed from the card and the camera then did not
boot, with no `FILMFX.BIN` on the card. The stock 1.3 recovery image flashed from the card and the
camera boots normally again.

**Cause (static):** the boot copies the main code in stages. Only 0x6F181420–0x6F371000 is in RAM when
usr1 runs. `USTART1` (task 90, entry `FUN_6f1bb2a5`, started by usr1 right after the hook) copies
0x6F371000–0x6F4EF77C and 0x6F533000–0x6F6043C0 from flash with `FUN_6f1bf219`. The stub at 0x6F542ACE
is in the second of those, so the hook called into RAM that did not hold it yet. The simulator could
not catch this: it loads every pinned byte before it starts.

**Fix:** the hook moved to 0x6F1BB417 in `USTART1`, after both copies and after `call 0x6f533000`. The
stub stays where it was. Rule for any later site: hook and stub must both be in RAM when the hook
runs. Code below 0x6F371000 is there from the start; code above it only after USTART1's copies.
Not verified on a camera yet.

## Second camera test (Dec 12): loader and test payload work

Loader image with the hook at 0x6F1BB417 (`flashtest/ep2/`, sha256 `5a372cdd…6beff`), flashed from the card.

- **Without `FILMFX.BIN`:** the camera boots normally.
- **With the test payload:** the loader loaded and ran `FILMFX.BIN` from the card. Both reports were
  written (FAT timestamps from the camera):

| File | Written | Report |
|---|---|---|
| `FILMFXNW.LOG` | 20:22:42, the payload's first write | statuses FFFF (made before its own write), checks 0 |
| `FILMFX.LOG` | 20:24:56, 134 s later | `FILMFXNW.LOG write status 0000, FILMFX.LOG at boot 0000, last 0000`, `writes 00000003 checks 00000078`, `mounted 0001`, `words 0000FBD1`, `changed words 00000000`, `canary intact` |

What this shows:

- **The loader works on the camera.** Hook, `OlyTaskCreate`, the mount wait, `fat_load_file`, the
  header check and the call into the payload all worked. So did the payload's thunks for
  `OlyTaskSleep`, the IRQ mask/restore and `dcache_purge_all`, and the whole-file write.
- **Writing works for both new and existing files** (both statuses 0).
- **Tick length is about 1 ms.** 120 checks of 1000 ticks each, plus the canary scans and three
  writes, took about 134 s (FAT times are accurate to 2 s). So the loader's `TICKS` 100 is about
  0.1 s, `SETTLE` 500 about 0.5 s, and the mount wait at most about 10 s.
- **The canary is intact after 120 checks:** all 0xFBD1 words of the gap outside the payload and the
  loader stack. This is a first data point, not proof. The camera went into sleep after about a
  minute (probably the auto-sleep setting) and was switched on once more, then off. The check-120
  report shows that one boot lasted at least 134 s after the first write, across the sleep or after
  waking. A second boot did not reach its first write (else `FILMFXNW.LOG` would be newer). During the run the camera shot stills, played them back and went through the menus. Movie
  recording and HDMI output were not covered (the firmware has both: `MovieCapture`, `Start_Play_Movie`,
  `HDMI_MAIN`, `HDMI_I2C_R`).
- **Longer run (third camera test, Dec 12), sleep off:** stills, a movie clip, movie and still playback,
  menus. `FILMFXNW.LOG` 20:33:46, `FILMFX.LOG` 20:38:08 (262 s later): statuses 0000, `writes 00000005
  checks 000000F0`, `changed words 00000000`, `canary intact`. A change at any point would have
  triggered an immediate rewrite (the payload writes at once when the count of changed words changes),
  so the gap stayed intact until power-off. 240 checks in about 262 s again gives about 1 ms per tick.
- **Result:** `load` 0x6F4F0000 and `max_size` 0x3E000 are now set in `target.toml`. Not covered:
  HDMI output (no cable), and features the tests may not have exercised (Art Filters, which Phase 2
  depends on, and long movie clips). A payload could stop itself while HDMI is connected until that
  is tested.

## Design points that differ from the E-PL3

- **Card firmware update (decided Dec 12): hook the normal-boot branch only.** At the end of usr1
  (`FUN_6f1bae43`), `FUN_6f1ecc51` (0x6F1BB235) picks the mode. If it returns 1, usr1 prints
  `[usr]firmup` and starts `FIRMUP_CLI`, jumping to 0x6F1BB294. Otherwise it calls `FUN_6f1ecccc`
  (0x6F1BB262) and `FUN_6f1ecd3b` (0x6F1BB279) and starts `USTART1`. Both paths share the start-by-name
  call at 0x6F1BB294 and `call OlyTaskSelfEnd` at 0x6F1BB29B, so the E-PL3's site would start
  FILMFX during a card update. The first E-P2 hook replaced the call at 0x6F1BB279 instead, which the update
  path never runs, but which runs before the stub's section is in RAM (see "First camera test"). The
  hook is now at 0x6F1BB417 inside `USTART1`, which the update path does not start either (the updater
  starts it only when it finds no file). The spawn stub only creates the loader task and returns. fovea's E-PL3 loader has no update check; it relies on the rule that the
  card must not hold both the update file and `FILMFX.BIN`.
  - **How the mode is decided (static):** `FUN_6f1ecc51` returns `FUN_6f1edb87()`. Its other two
    checks are stubs (`FUN_6f1edb27` returns 0, `FUN_6f1edbbd` is `clr d0`). `FUN_6f1edb87` has no side
    effects: it returns 1 (update) when the table entry 0x6F2E94A8[u16 at 0x6044238A] is 0xC,
    0x1000001 or 0x1000002 **and** the byte at 0x603896E4 is 0, otherwise 2. 0x6044238A is the start
    reason. `FUN_6f2a3172` saves it from peripheral register 0x99C00048 and writes the register back; usr1
    calls that once (0x6F1BAEE3), and nothing else writes the variable. The byte 0x603896E4 starts
    from the copied data section; only `FUN_6f1bbad0` clears it, depending on `FUN_6f1c209a(4)`, and usr1
    calls that once (0x6F1BB230). So both values are fixed for the boot, and the loader could call
    `CALL 0x6f1edb87,[],0x4` again as a second check (D0 = 1 means update). The new hook site makes that
    unnecessary; it's an optional extra of about 15 bytes.
  - **Not covered: USB/PC updates.** These run from the normally booted firmware, so the payload may
    already be running. Keep fovea's rule: never run a USB update with `FILMFX.BIN` on the card. The SDK
    already skips `plugin_main` on USB boots unless `run_on_usb` is set.
- **Starting the payload (decided Dec 12): keep the E-PL3 design.** The hook calls a spawn stub that
  creates the loader task with `OlyTaskCreate` 0x6F19056E (mode 2, entry `oly_task`, priority 11, the
  loader's own 16 KiB stack 0x6F52E000–0x6F532000 directly above the payload's `max_size`, so the
  kernel heap is not used), then returns. The replaced call (0x6F1BB417) is a no-op, and USTART1 carries on
  as stock, so unlike the E-PL3 stub it doesn't call `OlyTaskSelfEnd`. Running the payload in
  usr1's context instead was rejected: `plugin_main` is long-running (it sleeps and loops), and
  `lib/log.c` starts its own task (`FYKLOG`), so the E-P2 needs a working
  create call anyway. The stub's argument order differs from the E-PL3's: no name, entry in A0, stack
  base in A1.
  - **SDK impact:** `log.c` and `cfg.c` call `fw_OlyTaskCreate` with the E-PL3 signature (name, entry,
    mode, exinf, priority, size, base). The E-P2 `firmware.toml` entry needs its own argument list, and
    those calls (or `oly_task_create`) need a per-target form.
- **File I/O.** The loader can likely reuse the card updater's FAT load (one call reads a whole file
  into a buffer). The SDK libraries that use `fw_rpc_*` (logging, config) need an E-P2 file layer.
- **Waiting for the card (decided Dec 12): retry like the E-PL3 loader, without knowing who mounts.**
  The loader task loops at most TRIES times:
  1. Read `fat_mounted[0]` (u16 at 0x60415CF8) into D3.
  2. Call `FUN_6f1ecd7f` with the request for `FILMFX  BIN`.
     - 0: loaded; check the header as on the E-PL3.
     - 0xD0E: not mounted yet; `OlyTaskSleep` and retry.
     - 0xE0C with D3 = 1: the card was mounted before the search, so the file is missing, empty or too
       big. Stop with status 1.
     - 0xE0C with D3 = 0: mounted during the call; retry.
  3. When the tries run out, stop with status 1.

  This never sends a mount (0x61/0x51/0x31) itself, so it can't disturb the camera's own mount. The
  flag can only become 1 through the mount op, and `FUN_6f229018` gates sector reads on it, so a 0
  return can't come from an unmounted card.

## Boot memory map (from the reset code at 0x6F181420)

- Clears (zero) 0x60000FE0–0x6006AC30, 0x603916E0–0x60444A44, 0x60450590–0x604586A0, 0x60469D90–0x6047DA58,
  0xA04896E0–0xA048A364, 0xA0494EE0–0xA0497570, 0x6006AC30–0x600EAC30.
- Copies 0x6F18F020–0x6F18FAE4 to 0x60000000 (vectors), sets the stack at 0x47000AFC, jumps to `FUN_6f18153d`.
- `FUN_6f18153d` copies flash 0x4006EC00 → 0x6F190000 (0x1E1000 bytes, so up to 0x6F371000),
  0x40561A00 → 0x6F682E00 (0x5A0), 0x43DA0000 → 0x6FFBA000 (0x20000), then copies the data section
  0x6F369000–0x6F36EED8 to 0x603896E0.
- `FUN_6f1bb2a5` (boot) loads 0x6F371000–0x6F4EF77C and 0x6F533000–0x6F6043C0 from flash 0x8024FC00 / 0x80411C00
  with `FUN_6f1bf219` (mode 0x103; destination in A0, as uncached 0xAF…), then calls 0x6F533000. The gap
  between the two (0x6F4EF77C–0x6F533000) is not loaded. Later, on flags, 0x6F625200–0x6F633434 and 0x6F650E00 (+0x32000).

### Menu text (Dec 12): where a settings entry could go, static only

- The menu text is not in main code but in firmware block 01 (`unpacked/01.OE-0101.bin`), loaded at
  0x40760000. Its header is a table of 36 sections {u32 address, u32 size, 0, 0}. English is section 3
  (0x409FB800, 0x31F8C bytes): the strings start at section +0x2A8F0 as records {u16 length, u16 1,
  UTF-16 text, u16 0}; records with a second word other than 1 are icons.
- Nothing in main code or block 01 points at a string record directly, so the strings are reached
  through an index whose format is not read. The lang IDs, and so the menu row tables in main code,
  are not found yet.
- The rows that exist (from the English strings): there is no Eye-Fi row. Candidates that, like the
  Eye-Fi row on the other targets, are a single row whose stock action can be replaced:
  - LIVE VIEW BOOST, an On/Off row like Eye-Fi;
  - PIXEL MAPPING, a launcher row (OK starts it);
  - TEST PICTURE, or one of the MY MODE rows.

  Which to take needs the row table (to see each row's setting ID and OK handler) and a choice:
  taking over a row hides its stock function for the boot.
- **Second look (Dec 13): the menu text is pictures, not a string table.**
  - Sections 2..35 of block 01 are the language sections. They all begin with the same bytes, and
    most of each section is **pre-rendered text**: per string a short header (for example width 0x0C,
    height 0x17), then 4-bit pixels. The UTF-16 records found at the end of section 3 are a small
    part; some are multi-line (the "CAUTION ERASING ALL" record holds the YES / NO lines), so their
    lengths do not chain. No offset array into them was found (u16 or u32, from the section or the
    record area, scaled 1 or 2).
  - Loading: `FUN_6f29e0db` reads the block header from flash 0x40760000 (handle 0x6044189C, header
    copy +0x20 at 0x604418A4). `FUN_6f29e1ee` is the resource dispatcher (type 0 = a language
    section, 1 = the font section, 2..10 others); type 0 goes to `FUN_6f29e364`, which reads the
    section through `FUN_6f1bf219` into **0x6FE8FE40** (uncached 0xAFE8FE40, at most 0x109DC0 bytes).
    `FUN_6f555c8d` loads all 34 (0x22) at start; `FUN_6f555d5f` sets the current one in
    **0x6038D718**. Its readers (`FUN_6f555dcb` .. `FUN_6f556110`) look up glyphs and images by ID
    ranges (0x59..0x2EC, 0x2ED..0x5C8): the ID-to-picture mapping is in there, not read.
  - So the menu row tables (the rows' string IDs, setting IDs and OK handlers) are still not found. A
    scan of main code for E-M10 II-shaped row records (title kind 4 + a lang ID at a fixed stride)
    found only repeating data. The firmware's named settings dump (`+-[CAM_...]`, 0x6F32F8CB..) lists
    sensor settings, not menu rows.
  - Ways on: read the glyph/image lookup (`FUN_6f555e0f`) to learn the ID ranges, then find the
    menu view code that calls it with a row's ID; or find the menu code from a setting it is known to
    change (for example the property behind LIVE VIEW BOOST, if the shooting code names it).
- **Third look (Dec 13, with screenshots of the user's camera, menus in Japanese).**
  - Custom menu groups: A AF/MF, B Button/Dial, C Release, D Display/Sound/Connection,
    E Exposure/Metering/ISO, F Flash, then G, H and a last utility group.
  - Group D has 12 rows, in this order: HDMI, Video out (NTSC), Beep (OFF), Sleep (3 min), USB mode
    (Auto), LV Boost (OFF/ON), Face detect (ON), INFO settings, Volume (1), Level gauge (ON),
    Movie audio (ON), EVF adjust (greyed out without an EVF). The last group has 4: Pixel mapping
    (one choice, Start), Exposure shift, Battery warning level (+1), Level gauge adjust.
  - Shape scans of main code for those counts, all without a menu row table:
    - runs of 12 and 4 records (stride 8..64) with a pointer in each: 242 pairs, too many;
    - a `{pointer, count}` list at 0x6F4DF53C (counts 6, 12, 4): its 12-record array 0x6F4DF0D0 is
      `{event 0x0200000x/0x0204000x, 1, handler, 0}`, a button-event dispatch table;
    - 12 distinct picture IDs (0x59..0x5C8) at a fixed stride with a pointer in each record: 52
      runs. The best, 0x6F4E9CAC..0x6F4EA2DC (132 records `{ID, list, list}`), points at lists of
      `{u16 state, u16 event}` ending in `ffff0000`: input routing per screen, not rows.
  - The picture lookup `FUN_6f555e0f` is called only inside its own module (`FUN_6f5561c4`,
    `FUN_6f5566e3`, `FUN_6f556ef1`, `FUN_6f55872c`, `FUN_6f558a6c`, each with 1-2 callers), so the
    menu code is several calls above it. Ways on stay as before: follow that chain up to the menu
    view, or start from LV Boost's setting.
- **Fourth look (Dec 13): solved; the two notes above are wrong where they differ.** The menu text is
  UTF-16 per language, with a 16-byte entry per text number (English table at block 1 0x2CAC3C,
  Japanese at 0x299CE4 - 16*277, same numbers; GUI id - 58 = text number, 0x6F555FB3). Records can be
  chained ({length, style, UTF-16}), which is why their lengths did not add up. The Custom Menu rows
  are in the group records above. See the old project notes in `docs/notes/ep2/menurow/`.
- **FILM LOOK row, passed on the camera (Dec 13).** The old project notes' `menurow/build.py` adds
  the row to Custom Menu A (132 states) on setting 266; `sdk/projects/filmlook` reads it with the
  settings get by id `camera_info_get` (0x6F373A3A, `[d2,d3],12`) when the state count at 0x6F4A5FD4 is
  132, and reads nothing on any other firmware. Simulator-tested with a mock getter; on the camera the
  getter returned the row's value from 3 s after the plugin's start, and each change applied. A 14-look,
  three-page version of the row passed on the camera (Dec 13).

## Tools

In the author's project folder (`tools/`, not in this repository): `archcheck.py`, `basefind.py`, `seeds.py`,
`roundtrip.py`, `funcmatch.py` (masked byte-pattern search of E-PL3 functions in the E-P2). Ghidra
project for reading decompiled code: `research/ep2/ghidra-mn103/project/ep2_mn103.gpr` (nsud-dev/ghidra-mn103 module, `tools/ghm.sh`).
The first project, `research/ep2/ghidra/project/ep2_v13.gpr` (txt231 module, `tools/ghl.sh`), is kept for its disassembly and old
dumps; its C is wrong for `exth` and `extb` ([why](notes/ep2/01-firmware-and-cpu.md)).

## On-screen display (Dec 13)

For the look's name on screen. The layer addresses and pixel format are confirmed by dumps from the camera (flash test
17), and a name drawn on them passed on the camera (test 20).

### What the earlier projects did

- fovea, `main` branch: `sdk/lib/hud.c` draws text on OSD layer 1 from a hook on `cw_updateDisplay`, with the camera's
  font (`gpi_get_glyph`), and `projects/main/feat_film.c` shows a look tag and a 2 s message with it. E-PL3 and E-M10 II
  only; none of the firmware pieces it uses are located on the E-P2.
- pen-ep-mods (E-P1, the same generation as the E-P2): no stock pop-up message found
  (`research_notes/E-P1 Fn film looks/README.md`, Q3); names are planned in an own small font on the face-frame plane.
  Its focus peaking draws CPU pixels on that plane over live view, camera-tested on the E-P1 (`bodies/e-p1/NOTES.md`).
  Its film looks in P/A/S/M are named in MENU > Picture Mode (and in 2.3 in Live Control, removed in 2.4). The Super
  Control Panel was never changed, and what it shows for those looks is recorded as unknown.

### The GUI's three layers

The draw routines are the `osddraw` code around 0x6F557C00-0x6F559700 (debug strings `OSDDRAW_INIT ERROR OSD256`,
`osddraw_com_character`). Its start takes buffer ids of groups 0x11, 0x12, 0x13, two each, into queues at 0x604707D8,
0x604707E8, 0x604707F8. The buffer pool's init (before 0x6F20452E) sets their addresses:

| Layer | Bits a pixel | Buffers | Bytes each | Address table |
|---|---|---|---|---|
| OSD8 | 4 (from the size) | 0xAF0B8C00, 0xAF10D200 | 345,600 | 0x603F7AD8 |
| OSD16 | 4 (from the size) | 0xAF010000, 0xAF064600 | 345,600 | 0x603F7AE8 |
| OSD256 | 8 (from the size) | 0xAEEBE800, 0xAEF67400 | 691,200 | 0x603F7AF8 |

The six buffers are contiguous from 0xAEEBE800, which fits the sizes. 960 x 720 are also the bounds the E-P2's draw
routines compare against (0x6F558017-0x6F558052); three times the LCD's 320 x 240. The display controller's registers
are at 0x9BE00000 as on the E-P1.

### How a menu screen is drawn (Dec 29, checked in the simulator)

`tests/ep2_screens.py` draws the menu screens on a computer with this. Custom Menu's first page drawn that way is the one camera test 44 read from the camera, every pixel, the background too.

- **Screens:** `FUN_6f3c6b2b` (app in a0 and a1, screen in d0) draws one: 16 bytes each from the pointer at 0x6F416C6C, with lists of elements. An element (table 0x6F487FF0) is records of 24 bytes, read by
  `FUN_6f3c6eb9`: 3 a picture, 7 a filled box, 8 a call of a drawing function (table at the pointer 0x6F416C7C). Pages: 110 Custom Menu, 111 Vivid, 112 Natural, 114 Muted, 118 Portrait.
- **One routine does all pixels:** `FUN_6f553baf`, request in a0 (0x78 bytes): +0 what (0 fill, 1 picture, 2 copy, 3 palette), +4 target, +0xE and +0x10 x and y, +0x14 picture or colour, +0x22 and +0x24 width and
  height, +0x2C the layer colours of a picture's four (0xFF: clear).
- **Pictures and letters** have 4 colours and are packed: 12 bits height - 1, 12 bits width - 1, a byte 1, then 4 bits for each run of pixels in a row, low half of a byte first: the colour in the upper 2 bits, the length - 1 in
  the lower. A menu's background has a byte 7 there and is plain, a byte a pixel, through the codes at 0x60470220.
- **Colours:** the 16-colour layer's palette at 0x60470368 and the 256-colour one's at 0x604703A8 (R, G, B, opacity). The rows' text colours are at 0x60452E5C, set by `FUN_6f38dfd4` from a record of the menu before.
- **Where the pictures are:** block 1 from 0x7E0 (common, at 0xAFC84B00), 0x29B7E0 (English) or 0x1EDFE0 (Japanese), at 0xAFE8FE40.
- Playback's dialogs, RAW Data Edit's too, are not on this system's stack (camera test 52).

### The face-frame plane

The second route. 320 x 240, 8-bit palette indices, two buffers at 0xAEDF0400 and 0xAEE03000 (address table
0x603F7BD8, group 0x1F). The GUI does not draw on it. pen-ep-mods maps the E-P1's show/hide call 0x6F520F17 to
0x6F54E2EF and its frame draw to 0x6F5594CB on the E-P2 (`research_notes/E-P2 address table`); the call shows the plane
also with face detection off (E-P1, static). Unused by this project so far.

### What the camera showed (test 17)

A probe (`osdprobe.c`, removed since; in the history before the squash, commit `932284e`) dumped the six layer buffers, the face plane and the display
registers twice in P live view.

- The address tables held the addresses above.
- **The screen is the top left 320 x 240 of a layer.** A line is 960 pixels (480 bytes at 4 bpp); everything the GUI had
  drawn lay inside x < 320, y < 240. The probe's colour blocks started at x = 352 and were not seen.
- **4 bpp: the left pixel is the low half of a byte.** 0 is transparent; the information text uses 1 for its edge and 2
  for its body (seen as black and white on the camera's screen; the palette itself is not dumped).
- OSD16 holds the mode, face detect, image quality and shot count; OSD8 the shutter speed and aperture. Each layer's two
  buffers were equal.
- OSD256 held 0xFF outside the screen and unrelated pixels inside; the face plane was empty.
- Display registers 0x34, 0x38, 0x3C held OSD8, OSD16 and OSD256 buffer addresses (less 0x80000000), 0x30 the face
  plane's, 0x28 a live view image buffer.

So the name goes on OSD16 (`plugin/filmlook/osdname.c`, text in `osdtext.c` with an own 5 x 7 font), painted into both
buffers from the plugin's own task every 20 ms for 1.5 s, then its pixels cleared. No new hook. Not known: whether the
layer shows on the picture-only screen, and on the EVF.

### What the camera showed (test 18)

- A name painted into both OSD16 buffers every 20 ms shows, but flickers: the camera redraws the layer while live view
  runs, and the name is missing until the next paint.
- The menu is drawn on OSD16 too. Painting over it and then clearing the name's pixels left black letters until the menu
  redrew.

So the name is now repainted as soon as a sample of its pixels changes, saves what it covers and puts that back, and
goes at once when the new content under it is opaque. Test 19 has not run.

0x6F557E56 and 0x6F557E78 only take a buffer from and return it to the layer's free queue.

### Test 19 and the display job

- With repainting on a change, the flicker is less, not gone, and the menu stays clean.
- `oly_task_sleep(1)` in a loop takes several ms a turn (1,500 turns took 5 to 15 s), so the name's time is now taken
  from the 1 MHz timer.

The controller's layer addresses are written by display jobs reached through a table at 0x6038BBBC (run by list at
0x6F543907 and its neighbours). Slot 8, at 0x6038BBDC, is 0x6F5454D3: A0 points to a parameter block whose words at
+104, +108 and +112 point to the new OSD8, OSD16 and OSD256 addresses (or are null), and it writes them to
0x9BE00034/38/3C through the pointers at 0x6038BC68/6C/70. It is entered with `calls` and returns with `retf`.
`osdname.c` swaps that table word for a wrapper that paints the name into the OSD16 buffer about to be shown, then calls
the stock job.

Test 20 passed with it: flips were counted for nearly every name, so the live view uses this job, and the flicker is
practically gone.

## Preview on RAW Data Edit (Dec 23, static only)

What `plugin/filmlook/preview.c` rests on. Block 0 (run base 0x6F181420), read in `research/ep2/ghidra-mn103`; the functions are in
`cameras/ep2/arch/firmware.toml` (`raw_load` and its neighbours).

- **The photo on screen:** register 0x9BE00028 holds the picture frame shown, less 0x80000000. There are four: 0xADE1E400 and on, 0x3F4800 apart,
  1920 x 1080 at 2 bytes a pixel. The text layers are apart from it (0x9BE00038). In test 44's dumps the OK menu and the RAW dialog show the
  same frame, 0x2E607400, so MENU probably does not draw the photo again.
- **Execute:** GUI 0x6F3F8414 takes setting 34 (the list) and the picture number (0x6F3DB8DB), `FUN_6f375594` sends command 0x82 with the file object,
  the worker `FUN_6f57e598` loads the ORF and develops (request 0x1003). Its `FUN_6f37712a` registers the new file: a preview must never call it.
- **The Image Overlay preview** (`FUN_6f5827ee`) develops to memory and saves nothing: a raw frame (`raw_frame_take`, kind 5), the ORF into it
  (`raw_load`, kind 6), an address under an id (`image_buffer_add`), request 0x1007 (`raw_develop`, ucMode 4, so through `img_curve_build`), then
  `image_convert` (ucMode 0x16) into the display frame.
- `raw_load` takes 1 and then 8 of the JPEG heap's 16 blocks, and waits for them for ever. So the plugin looks for room first.
- It fills the develop's record from the camera's settings now, as Execute does, but turns art filters off and maps picture mode 0x43 to 9.
- **Where the photo is in the frame:** IMG_CTRL of the last pass whose output (+0x10) is the frame: +0x70/+0x72 place, +0x74/+0x76 size,
  +0x48/+0x4A the source buffer's row length and rows (not the photo's size), +0x4E/+0x50 the part used, +0x34 flags (0x10000 and 0x40000
  rotate for the display). Playback draws the photo with `image_convert` too (its 12 callers, `FUN_6f57a9d0` for one).

- **Turned photos:** playback scales the photo for the screen, turns it in memory with `FUN_6f580bef` (`image_turn`: ucMode 0x1D, flags 0x100 for EXIF
  orientation 6 and 0x200 for 8; 0x17 with 0x400 for 3), then `image_convert` takes the result to the frame. So the pass before with the same output
  address says which way. On the screen an upright photo is 540 x 240 at 210 0, a landscape one 960 x 240 (pixels of 1:3).
- **The stop flag** (u32 at 0x60472FC8; the playback worker has its own at 0x60472FC4): the GUI sets both when the photo changes (`FUN_6f578f5e`), the loads
  look at it between their steps, and the loader task clears it before each load (`FUN_6f5815a4`), so it can stay set while nothing loads.
- **Two at once:** a request (`FUN_6f1bcbce`) gets its answer in a reply queue of its own, one of 8; develops share one queue (id at 0x6F1AC8D8)
  and the ORF is read through `FUN_6f58026c`'s requests. Nothing shared was found between Execute and an overlay preview, but the
  camera never runs both, so the plugin does not either.
- Property 0x9451, which turns `image_convert`'s picture, looks like the display's, not the photo's: movie play and the GUI's frame setup read it too. What sets it was not traced.

## Drawing with interrupts off (Dec 20)

Do not draw with interrupts off. The look panel did (each line swapped under `oly_irq_save`, about 3,000 pixel writes,
time never measured) and the camera froze after look changes (test 67). That the masking was the cause is inferred, not
proven: it was the one new primitive in that build.
