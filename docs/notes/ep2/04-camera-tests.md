# Camera tests (Dec 12)

> **Record.** New results are added; old ones stay as written on their day. Now: [the status table](../README.md#status).

All on the one E-P2 body, flashed from the card with the [card flash procedure](../common/03-card-flash-procedure.md). Card files are built by `tools/build_flashtest.py` into `flashtest/ep2/` (see `flashtest/ep2/README.md`); the logs are in `flashtest/ep2/test-result/`.

| # | Image | Result |
|---|---|---|
| 0 | stock 1.3 | flashed from the card; body reports 1.3 |
| 1 | loader, hook 0x6F1BB279 in usr1 | **did not boot**, even without `FOVEA.BIN`. Stock 1.3 restored from the recovery card |
| 2 | loader, hook 0x6F1BB417 in `USTART1` (sha256 `5a372cdd…6beff`) | boots normally without `FOVEA.BIN`. With the test payload: both log files written, canary intact for 120 checks (stills, playback, menus) |
| 3 | same | sleep off; stills, a movie clip, playback, menus: canary intact for 240 checks (about 4.5 min) |
| 4 | same, `FOVEA.BIN` = `sdk/projects/hello` (sha256 `40ed029c…dc9e125`) | **passed** (Dec 13): the SDK runtime and log library work on the camera. Log appended to the old `FOVEA.LOG`, 6 of 6 heartbeats flushed by FYKLOG, delete works, timer 1,006 counts per tick, task IDs 0..150 with 107 used. Without `FOVEA.BIN` the camera is stock again |
| 5 | same, `FOVEA.BIN` = `sdk/projects/looktest` (sha256 `fba8f951…c6872e95`) | **passed** (Dec 13): both hooks installed and ran about 6,300 builds in 2 min, with no hang. Posterize is visible in live view and in all 3 JPEGs (2 P/Natural, 1 Pop Art, all RAW+JPEG). Red looked blue in live view, and the JPEGs have red and blue swapped against a stock shot (`PC134733.JPG`). Sharpening off cannot be judged under the posterize. Without `FOVEA.BIN`, colours are stock. Built as: first code hooks (img_curve_build, img_curve_build89), R/B row swap of the colour matrix, a 4-step posterize tone curve and sharpening off; see `flashtest/ep2/README.md` |
| 6 | loader + Art Filter film looks (sha256 `30355aec…677b1e590`, `docs/notes/ep2/artlooks/`) | **passed** (Dec 13): boots and shoots normally in P; all six ART slots give their new look; the loader still runs `FOVEA.BIN` (hello wrote its log). Menu names are unchanged with the Japanese menu language (only English labels are patched). Built as: data-only looks in the six ART slots, on top of the tested loader; see `flashtest/ep2/README.md` (test 6) |
| 7 | same as 4, `FOVEA.BIN` = `sdk/projects/rawdump` (sha256 `a470fdb9…4c58ea0b`) | **passed** (Dec 13): the hook installed, captured one still and came out again; `RAWD0001.BIN` complete (mask 17). Raw: 12-bit packed, 10 samples per 16 bytes, rows of 4,100 samples (6,560 bytes), black already subtracted (0). A CPU pass costs seconds: 79 ms per MiB just to read it cached, about 19 MiB per still. Built as: hooks `img_exec`; one JPEG still saves the control block, IMG_PARAM and three raw pieces to `RAWD0001.BIN` and logs CPU timings over the raw buffer and every pass of the shot. Learns the raw layout and the cost of a grain pass; see `flashtest/ep2/README.md` (test 7) |
| 8 | same as 4, `FOVEA.BIN` = `sdk/projects/filmlook` (sha256 `51025279…09d16d6c`) | **passed** (Dec 13): every build got the look (4,782 in 2 min, none skipped or out of range), and the composed matrix was exactly the predicted 138 42 −52 / −5 144 −11 / −32 4 156. In the JPEGs against stock: greens olive and muted, greys keep their brightness, skin a little warmer; tone and sharpness unchanged. Built as: the first real look, Portra 400, on the same two hooks as test 5: the look's matrix times the camera's, tone curve and sharpening stock. Compare 2 stills with the same 2 taken stock; see `flashtest/ep2/README.md` (test 8) |
| 9 | same as 4, `FOVEA.BIN` = `sdk/projects/grain`, dry run (sha256 `16492097…4f5a3e4c`) | **measured, grain too slow** (Dec 13, second run): every grain pass stopped at its 10 s limit with about 15 % of the image done, so a whole image would take about 67 s. No hang, pack check 0. Built as: before each still's mode 1 pass, the full grain pass over the packed raw (unpack, grain, repack check), writing the original words back. Measures the delay real grain would add per still; the picture does not change. See `flashtest/ep2/README.md` (test 9) |
| 10 | same as 4, `FOVEA.BIN` = `sdk/projects/filmlook` with tone and look choice (sha256 `fff70067…f2bed43f`, `flashtest/ep2/9-filmlook`) | **passed** (Dec 13): the look's contrast and sharpness apply, and the look comes from `FOVEA.CFG` and persists in `FOVEA.CF0` |
| 11 | the test 6 image plus a FILM LOOK row (`f45e92b7…272cee72`), `FOVEA.BIN` = filmlook (`04439537…8d44722b08`), `flashtest/ep2/10-menurow` | **passed** (Dec 13): the FILM LOOK row works, its value survives power-off, and filmlook follows it: stills with OFF, PORTRA, VELVIA and TRI-X differ as expected (`flashtest/ep2/test-result/10-menurow`). Built as: Custom Menu A row OFF / PORTRA / VELVIA / TRI-X (`plan/menurow/`); filmlook follows it |
| 12 | the test 6 image plus the FILM LOOK row with 14 looks (`48d4c493…cd1c4e3c`), `FOVEA.BIN` = filmlook (`b33ed66c…e591b868`), `flashtest/ep2/11-menurow` | **passed** (Dec 13): 15 entries, five a page, wraps from ACROS R to OFF, other menus and rows fine, the choice survives power-off; stills differ per look (`flashtest/ep2/test-result/11-menurow`) | Built as: three pop-up pages in the layout of the stock AF AREA list (`plan/menurow/`) |
| 17 | test 16 plus the OSD probe (`bb9ec178…7004f14d`), `flashtest/ep2/17-osdprobe` | **ran** (Dec 13): the dumps located the screen text on OSD16/OSD8 and gave the pixel format. The colour blocks were drawn off screen and not seen |
| 18 | the look name on screen (`c2ee6dfe…`), `flashtest/ep2/18-lookname` | **ran** (Dec 13): the name shows and is not in photos; it flickers, and MENU while it shows leaves black letters. Not passed |
| 19 | the look name, repainted when drawn over (`02b426a1…`), `flashtest/ep2/19-lookname2` | **ran** (Dec 13): less flicker, not gone; MENU is clean; the name stayed 5 to 15 s and over playback. Not passed |
| 20 | the look name, timed by the clock and painted at the buffer flip (`9f49b594…533082c0`), `flashtest/ep2/20-lookname3` | **passed** (Dec 13): flicker very rare, gone after 1.5 s; Fn also steps the look inside menus |
| 21 | key probe on the card, nothing flashed, `flashtest/ep2/21-keyprobe` | **ran** (Dec 13): the card plugin loads; no button event goes through `appevent_post`, so nothing was claimed |
| 22 | key probe on the queue write, nothing flashed, `flashtest/ep2/22-keyprobe2` | **passed** (Dec 13): button events read on queue 6; claimed arrows and OK did nothing on the camera, held RIGHT too |
| 23 | test 20 plus no Fn stepping in menus (`e56e7e8a…`), `flashtest/ep2/23-fnmenu` | **passed** (Dec 13): Fn steps in live view, histogram screen and Live Control; not in the menus, on the super control panel or from playback |
| 24 | the look panel on the card, nothing flashed, `flashtest/ep2/24-panel` | **passed** (Dec 13): all steps as described (the author); the log holds only the last start |
| 25 | the test 23 image plus the look panel (`28236713…`), `flashtest/ep2/25-panelflash` | **failed** (Dec 13): froze at a half-press after a strength change, then would not write to the card; cause not known. With a new card: no freeze, but live view slow after shooting, and the panel opens in the upper menu levels |
| 26 | a plugin that never writes to the card, nothing flashed, `flashtest/ep2/26-nowrite` | **passed** (Dec 13, another card): no issues; `chkdsk` clean, 9 new JPEGs decode, no plugin files written |
| 27 | the menu test from live view builds, nothing flashed, `flashtest/ep2/27-menu` | **passed** (Dec 14): all steps as expected; Fn straight after MENU showed nothing |
| 28 | the same plugin flashed (`a24dd463…`), `flashtest/ep2/28-panelflash2` | **passed** (Dec 14): all fine, `chkdsk` clean (the author) |
| 29 | the image with the unused library code cut (`6373561a…`, `ep2-film` `85bcefc`), flashed | **passed** (Dec 14): slots, strengths, panel and name on screen work; debug log clean; read-only `chkdsk` found no problems, though the card's dirty flag was set (cause unknown) |
| 30 | a much simpler logger (`722e0dd5…`, `ep2-film` `4dec85c`), flashed | **failed** (Dec 14): FILM LOOK row shows, no look applies, Fn does nothing; cause: a leftover `if (fl_logging)` (worked with the debug log on); fixed in `da91935` |
| 31 | test 30's image with that condition removed (`bbd13e56…`, `ep2-film` `da91935`), flashed | **passed** (Dec 14): camera operation fine (the author); debug boot's log has `done:`, no `[dropped`, panel and Fn work |
| 32 | grain with a much faster loop, on the card, nothing flashed (`ep2-film` `plugin/grain/`), `flashtest/ep2/32-grain` | **grain works, still slow** (Dec 14): whole image in 5.8 s and 9.7 s (same work); visible in the JPEGs, not in the ORF; no hang |
| 33 | stills developed without the noise filter stage, on the card, nothing flashed (`ep2-film` `plugin/nrskip/`), `flashtest/ep2/33-nrskip` | **passed** (Dec 14): no hang, clearly grainier than Noise Filter Off at ISO 1600 and 3200; colour JPEGs compressed much harder and blocky, black-and-white clean |
| 34 | colour grain: the noise filter's layers weakened one set at a time, a variant per shot, on the card, nothing flashed (`ep2-film` `plugin/nrskip/`), `flashtest/ep2/34-nrcycle` | **passed** (Dec 14): colour grain without colour noise, see below |
| 35 | filmlook with the grain setting in thirds (panel line, `filmlook.grain1..8`), loaded from the card, nothing flashed, `flashtest/ep2/35-grainsetting` | **passed** (Dec 14): pictures and panel, see below |
| 36 | the grain setting flashed (`ac3b8421…`), `flashtest/ep2/36-grainflash` | **passed** (Dec 14), see below |
| 37 | FILM LOOK, STRENGTH and GRAIN rows in Shooting Menu 1 (`999b0ff2…`), `flashtest/ep2/37-menurows` | **passed** (Dec 14): rows at the bottom of the tab, scroll and wrap, names fit, pop-ups keep values, other rows fine, the look works, values survive power-off. RESET: OFF, 100%, grain LOW (弱), so setting 89's default is value 1. **All three greyed in ART and SCN** (`result/IMG_6130`-`6132`): stock lock rules of settings 266, 281 and 89. Battery pull not checked |
| 38 | FILM STRENGTH and FILM GRAIN connected, grain default OFF, nothing in ART and SCN (`250f9f2c…`), `flashtest/ep2/38-connect` | **passed** (Dec 15): grain OFF to HIGH and strength 100/50/OFF show in the pictures, no grain with the look OFF, the panel and the rows agree, no lag, all kept over power-off and a battery pull, RESET: OFF, 100%, grain OFF. ART and SCN: Fn does not open the panel, and an open panel closes about 1 s after the dial is turned to ART |

- **Test 11 (menu row) details** (`flashtest/ep2/test-result/10-menurow/`; `PC134766`-`69` = OFF, PORTRA, VELVIA, TRI-X,
  same scene, 1/6 s, f/4, ISO 200):
  - The row read TRI-X 3.3 s after power-on (chosen before that boot); each later change logged (`menu value N`) and
    applied: 4,266 live-view builds, 4 stills per stills mode, none skipped or out of range.
  - TRI-X is fully grey (mean R = G = B). VELVIA is the most saturated; the wall, already slightly green with OFF, gets
    greener. PORTRA is the least saturated of the three colour frames.
  - `FOVEA.CF0` / `CF1` were absent: the row alone chose the looks.
  - Not reported: which page the row is on, the check of the other menu rows and groups, and how fast live view
    followed.
- **Test 12 (14 looks) details** (`flashtest/ep2/test-result/11-menurow/`; `PC134770`-`75` = OFF, GOLD, K64, EKTAR, CINE800,
  ACROS R, same scene, 1/60 s, f/5.6, ISO 5000):
  - Seen by the user: all 15 entries, five a page, wrapping from ACROS R to OFF; the other menus and rows work.
  - The row read value 14 (ACROS R) 3 s after power-on, chosen before that boot.
  - Six stills, one per look chosen; no build skipped or out of range. GOLD turns the wooden rod strongly yellow,
    CINE800 is cool, ACROS R is fully grey (mean R = G = B).
  - Not reported: whether 7-character names are cut off in the menu row, and stepping upwards through the pages.
- **Test 13 (passed, Dec 13):** everything in the firmware, eight slots chosen by `FOVEA.CFG` (`flashtest/ep2/12-flashonly`,
  steps in `flashtest/ep2/README.md`; results in `flashtest/ep2/test-result/12-flashonly/`).
  - Two boots, plugin at 0x6F4F0000, hooks installed. First boot: `FOVEA.CFG` imported (9 options applied, only the
    comment line dropped), saved to `FOVEA.CF0`, then deleted. Second boot: loaded from `CF0`, row still on ORTHO.
  - Seen by the user (Japanese menus): OFF, PORTRA, ULTRAMAX, TRI-X, GOLD / K64, CL.NEG, CINE800, ORTHO, so the
    runtime name rewrite reaches the menu (the log counts one table of the two). ULTRAMAX is cut off in the row, not in
    the list; fovea now keeps menu names to 7 characters (ULTRA, R.PORT, TEAL, 90S), not yet on the camera.
  - Four stills (`PC134784`-`87` = OFF, ULTRAMAX, CINE800, ORTHO, 1/60 s, f/5.0, ISO 640), matching the log's still
    counts. ORTHO is black and white with the red stripe near black. No TRI-X frame, none after the power cycle.
  - No `FOVEADEV.BIN` on the card: the plugin started from the firmware image alone.
  - Not done: step 7 (the default eight).
- **Test 14 (passed, Dec 13):** Fn with Fn FUNCTION = OFF steps through the FILM LOOK row (`flashtest/ep2/13-fnstep`, steps in
  `flashtest/ep2/README.md`). The first piece of the Fn menu: it proves key 13, setting 71 and the hook on the E-P2.
  - Seen by the user: ULTRA second in the row; Fn steps the looks in P, A and M and not in playback; the FILM LOOK row
    follows; photo and power cycle as expected; with a stock Fn FUNCTION the button works as before.
  - Log (`flashtest/ep2/test-result/13-fnstep/`): hook installed both boots; every step read back the value it set; the look
    survived the power cycle; after Fn FUNCTION was set to 163 releases were counted and the row did not move. The one
    JPEG is black and white.
- **Test 16 (passed, Dec 13):** ep2-film's image without the Art Filter looks (`855bad90…69f3e58c`, commit `f546061`,
  card folder `ep2-film/out/card/`). Reported by the user: boots and takes a normal shot in P; the FILM LOOK row and Fn
  change the look; all six ART positions show the stock filters. No log or photos collected. (Test 15, the card in
  `flashtest/ep2/15-newrepo`, was built but not flashed.)
- **Why test 1 failed:** the boot copies the main code to RAM in stages. Only 0x6F181420–0x6F371000 is in RAM when usr1 runs. `USTART1` (task 90, `FUN_6f1bb2a5`) copies 0x6F371000–0x6F4EF77C and 0x6F533000–0x6F6043C0 from flash afterwards. The loader stub at 0x6F542ACE is in the second range, so the usr1 hook jumped into RAM that didn't hold it yet. The simulator couldn't see this, because it loads every byte before it starts. **Rule: a hook and everything it calls must be in RAM when the hook runs.** Code below 0x6F371000 is there from the start; code above it only after USTART1's copies.
- **The fix:** the hook replaces `call 0x6f55f2f1,[],0` at 0x6F1BB417, inside USTART1 after both copies. The target is `mov 0x38ff,d0; retf`, and USTART1 overwrites D0 at once. USTART1 is started on a normal boot, or by the card updater when it finds no file; never while flash is written.
- **Recovery worked:** the card updater runs in usr1, before any hook, so a patched image that hangs later in boot can still be replaced from the recovery card. That would not hold for a patch that breaks code running before the update check.
- **Proven on the camera:**
  - the hook, `OlyTaskCreate` (0x6F19056E, a task at priority 11 on the loader's own stack), the mount wait on 0x60415CF8, `fat_load_file` (0x6F1ECD7F) with `FOVEA   BIN`, and the FNL2 header check
  - calls from C into the firmware: `OlyTaskSleep`, the IRQ mask/restore, `dcache_purge_all`
  - the whole-file write `FUN_6f22c785` (from the debug shell's `file memdump`), for both new and existing files. It writes a whole file at once; there is no append
  - a timer tick is about 1 ms (240 checks of 1000 ticks in about 262 s)
  - the card was mounted within the loader's wait of about 10 s
- **Test 4 (hello) details** (`flashtest/ep2/test-result/3-hello/FOVEA.LOG`):
  - the log library read the test payload's old 413-byte report and appended its `=====` banner: whole-file read, append and rewrite of an existing file work. `log init 0`
  - power-button boot: power-on factor and boot cause `0x0C`; USB cable 0 (none plugged in); card gate 1
  - timer: 1,006,126 counts in 1000 kernel ticks; each 10 s `OlyTaskSleep` beat is 10,058,769 counts. At the 1 MHz the setup code sets up, a tick is about 1.006 ms
  - `fat_dir_op` delete called on its own: wrote 24 bytes, read back, removed (`remove 0`), gone afterwards
  - kernel task IDs: range 0..150, 106 used at plugin start, 107 after the flusher. 43 more fit, so the task-ID limit is not a concern
  - `fovea_task_start` (0x6F19056E, E-P2 argument order, stack from the SDK heap) started FYKLOG; it flushed beats 1–6 at 10 s steps and `done` at 61.4 s
  - no tee line, as expected
- **Test 5 (looktest) details** (`flashtest/ep2/test-result/4-looktest/`):
  - `hook img_curve_build install 0, img_curve_build89 install 0`: the E-P2 `hooks.c` (direct CHCTR I-cache invalidate) works on the camera. `skipped 0` all through
  - live view runs only mode 8 through `img_curve_build89`, at about 60 builds a second (620 in the first 10 s). Mode 9 never ran
  - each still (RAW+JPEG) added 2 builds to each of modes 0, 1 and 4. The static reading had only modes 1 and 4; mode 0 is new (maybe the RAW+JPEG pair or the review image)
  - stock values (P, Natural, ISO 640): matrix 165 −24 −13 / −16 168 −24 / −1 −38 167, tone curve 0x6F308E88, sharpening 26–30, coring 7–14 (lower than the 30–37 expected for low ISO; ISO here was 640)
  - Pop Art live view: matrix 179 −36 −15 / −22 176 −26 / −5 −50 183, tone curve 0x6F30BA88. So Art Filters go through the same builder, and the hook ran in Art mode with no crash (partly the Art Filter canary from plan step 5). The Pop Art JPEG is posterized too
  - JPEGs: 4 flat tone bands clearly. Colours, against the stock shot `PC134733.JPG` (P, Natural, ISO 800, FOVEA.BIN removed): the near clip is blue in stock and red with the plugin, the far clip red in stock and blue with it. The label's box (blue → red) and logo (magenta → blue) swap the same way. So the R/B row swap reaches the JPEG, in P and in Pop Art
  - sharpening off: not judged. The posterize hides the edges; a look without posterize will show it
- **Test 6 (Art Filter looks) details** (`flashtest/ep2/test-result/5-loader-artlooks/`; `PC134744`-`49` are ART1-ART6, `PC134750` P / Natural, same scene, ISO 5000-6400, f/5.6):
  - ART1 (LEICA M) and ART5 (TRI-X 400) are black and white (R = G = B); TRI-X is brighter, harder and grainy
  - ART2 (PRO-MIST), ART3 (ORANGE & TEAL) and ART4 (EVERYTHING) are warm colour looks. PRO-MIST's glow cannot be judged from this scene without a stock Soft Focus shot
  - ART6 (CINE 800) is cool with a strong vignette
  - `FOVEA.LOG` with `3-hello`: a new file, `log init 0`, flusher start 0. It ends at 1.2 s with no heartbeat (the first is due at 11 s), so the camera was probably off before then
  - live view matches the saved JPEGs (reported by eye). Some slots lag in live view and some save slowly; which ones was not noted. Probably the stock filters' own cost, since only tables changed, but not compared with stock. Not run: looktest in the ART slots
- **Test 9, first run** (`flashtest/ep2/test-result/8-graindry/old/`, loader-only firmware, build `c7d0399e`, sha256 `df6dc8fd…b4662231`):
  - `hook img_exec install 0`, no hang, 8,689 passes in 156 s, but `shots 0` and `skipped 5 (frame 10040000 …)`: no grain pass ran, so there is no timing
  - cause: the plugin read the frame size at ctrl+0x44. It is at ctrl+0x48; `RAWD0001.BIN` (test 7) shows `10040000` at +0x44 and `0c0c0ffc` at +0x48. The notes had the wrong offset and the simulator test copied it
  - by feel (not timed): nothing unusual, but shooting without `FOVEA.BIN` felt a little faster. Not the grain pass, which never ran; compare again on the next run
- **Test 9, second run** (`flashtest/ep2/test-result/8-graindry/`, build `cbd0399e`, sha256 `16492097…5a3e4c`):
  - 3 stills (JPEG, then two RAW+JPEG), 5 grain passes: the frame matched (`0c0c0ffc`), each pass was cut at 10.0 s after 428 to 496 of 3,084 rows, `pack check 0`, D-cache flush under 0.3 ms
  - rate: about 22 ms a row, 5 µs a sample, so **62 to 72 s for a whole image**. Test 7 read the buffer cached in about 1.5 s, so the time goes into the loop: `-Os` code that keeps both unpacked groups on the stack (inferred from the disassembly; not profiled)
  - a RAW+JPEG still ran the mode 1 pass twice and `retries` stayed 0, so the delay doubles (about 20 s with the limit), and a writing build might add grain twice. Which buffer the second pass used is not logged
  - `change -40 to 39` at most: small because the scene was dim (ISO 200, 1/30, f/3.5) and grain fades toward black
- **Test 32 (grain, faster loop) details** (`flashtest/ep2/32-grain/result/`; `ep2-film` `bae89f8`, build `4f5e6d7b…`; P, ISO 200;
  `PC144834` dry JPEG, `35` dry RAW+JPEG, `36` grain RAW+JPEG, `37` grain JPEG, strength 24):
  - no hang; shots took 10 to 15 s to save (the author). Both runs: 2 shots, 1 retry skipped by the checksum, none cut
  - whole pass (1,542 row pairs): 5.79 s and 9.73 s for the same work, each the second shot of its run. The slower one
    (dry run order: JPEG, RAW+JPEG; written run: RAW+JPEG, JPEG) came 23 s after a RAW+JPEG; D-cache flush under 0.3 ms.
    Reading and writing every word of the raw with no work: 2.53 s
  - JPEG noise in flat mid-tone 16 x 16 blocks (10th percentile, luma levels): 1.8 to 2.2 dry, 3.4 to 3.8 with grain;
    grain shows on asphalt at 100 %, alike in both grain shots, over the whole frame
  - the ORF has none: noise by brightness in `36` matches `35`, within and between 2x2 quads. So the ORF is not written
    from the grained buffer (when it is written is not traced)
  - 2,000,000 instructions (`add`, `bne`) took 184 and 145 ms: 72 to 92 ns each at boot, with taken branches and boot
    load, so not the rate of straight-line code. Cache control 0x000f. The reads over 1 to 64 KB took 45 to 122 ms with
    no trend with size (too noisy at boot to give the cache size)
  - a RAW+JPEG runs mode 1 twice on one buffer (as in test 9); playback runs modes 17, 22 and 23
- **Test 7 (rawdump) details** (`flashtest/ep2/test-result/6-rawdump/`; full layout in fovea `sdk/arch/ep2/README.md`, the grain hook point):
  - `hook img_exec install 0`, then `remove 0` after the shot; `wrote 49664 of 49664 bytes`, mask 17 (all three crops and the timing)
  - raw buffer at ctrl+0 = 0xA0AE1EE0 (uncached alias), output 0xAA544AE0, IMG_PARAM 0x6047D14C
  - layout: 12-bit samples, 10 per 16 bytes (little-endian, sample 0 in the low bits, byte 15 always 0); rows of 4,100 samples = 6,560 bytes (rows two apart correlate at 0.9 exactly 8,200 samples on); ctrl+0x48 = 4,092 × 3,084, probably the frame with margins, so about 19.3 MiB; black already subtracted (dark samples pile up at 0)
  - timing per MiB: uncached read 162 ms, cached read 79 ms, uncached read + write 657 ms. Over the whole buffer that is about 1.5 s to read it cached and about 12.7 s for an uncached read + write. The camera's own full-size pass: 0.26 s
  - passes of one JPEG still: 5, 6, **1** (full size, status 0x2D70), **0** (full size again, same raw in and same output), 5, 6, 4 (640 × 480 review), 21 (160 × 120 thumbnail). So mode 0 re-develops the still from the same raw after mode 1: grain added before mode 1 is still there for it
  - the grain draft's layout was wrong on all counts (u16 samples, stride 4,032, black 256)
  - the JPEG (`PC134741.JPG`, P, Natural, ISO 5000, f/5.6, 1/60, WB sunny): normal stock colours, no damage from the read + write pass. Its settings differ from the earlier tests in two ways, neither of which changes the layout or the timing: ISO 5000 (not the 200 the steps asked for; the maker note's black level is 67–68 against 64–65 at ISO 640–1000), and Large Normal (maker note compression factor 8, against 4 = Large Fine in tests 5 and 8), which explains its coarse quantization and 2.7 MB size. The ORF black level of about 64 against the buffer's pile at 0 confirms that black is subtracted before development
  - the JPEG has no embedded preview image (maker note 0x0100–0x0102 = 0; 3 JPEG streams in the file, 4 in every Large Fine test shot), although the 640 × 480 mode 4 pass ran. **Settled:** a stock Large Normal shot without `FOVEA.BIN` (`PC134742.JPG`, ISO 2500) has no preview either. So Large Normal leaves it out, not the probe's ~0.9 s inside the shot
- **Test 8 (filmlook, Portra 400) details** (`flashtest/ep2/test-result/7-filmlook/`; `PC134737`/`38` with the look, `PC134739`/`40` stock, all P, Natural, ISO 1000, f/3.5, 1/60, WB fixed at sunny):
  - log: `install 0` for both hooks; 4,782 builds in 2 min, all applied, `skipped 0, out of range 0`. Live view: about 60 builds a second, all mode 8. Stock matrix 165 −24 −13 / −16 168 −24 / −1 −38 167 (as in test 5), ours 138 42 −52 / −5 144 −11 / −32 4 156, the same as the simulator's prediction
  - at the shot the mode 1 build had a slightly different stock matrix (166 −26 −12 / −16 168 −24 / −1 −36 165) and the plugin composed it too (139 40 −51 / … / −32 6 154). So the still's own matrix gets the look, not a copy from live view
  - 2 JPEG-only stills added 6 builds to each of modes 0, 1 and 4 (test 5: 2 per mode per RAW+JPEG still). Not explained yet; it does not change the result
  - patches measured in the JPEGs (look vs stock): dark green jacket hue 103° → 72–76° (toward yellow, the look's foliage rule: +18°, ×0.70), the wall's lightness the same (0.73 / 0.63) and its slight green cast smaller (saturation 0.10 → 0.06), the forearm's skin hue 44° → 36° and a little more saturated, maroon cloth 345° → 359°. The skin patches are not from exactly the same spot (framing moved), so those numbers are indicative only
  - no bands, no change in sharpness: tone curve and sharpening stay the camera's, as built
- **Payload RAM:** `load` 0x6F4F0000, `max_size` 0x3E000 (248 KB, about half the E-PL3's), loader stack 0x6F52E000–0x6F532000. Now set in `target.toml`. **Not covered:** HDMI output (no cable), Art Filters, long movie clips.
- **Test 10 (film look tone and choice) details** (`flashtest/ep2/test-result/9-filmlook/`; `PC134759`/`61` Portra 400, `PC134762`/`63` stock, `PC134765` Velvia; ISO 200):
  - by eye: with the plugin, changing the menu's contrast does not change live view; without `FOVEA.BIN` it does. So the look's contrast wins over the menu's
  - P / Natural / Gradation Normal runs with ucTcp 0 (local+0x29 = 1), so the contrast step reaches the curve table: live curve 6f30a488 for Portra (contrast -1), 6f30a888 for Velvia (+2). Velvia's still build used the same curve
  - sharpening strength in live view: 22 with Portra (sharpness -1), 26-29 with Velvia (sharpness kept); Velvia stills 37. Natural's gain index is 5, so sharpness -1 predicts 27 x 208/256 = 21.9; 22 held over about 6,000 builds, so writing the input field does not compound
  - JPEGs at the same exposure (`759` against `763`, 1/13 f/3.5): highlights lower (90th percentile 187 against 203) and less edge contrast (4.8 against 5.5); framing differs a little and the colour matrix is in these numbers too. Velvia is clearly more saturated with deeper shadows
  - cfg library, first camera run: `FOVEA.CFG` imported (`look Velvia 50`), `FOVEA.CF0` saved (seq 1, 52 bytes), `FOVEA.CFG` deleted, and the next boot loaded Velvia from `FOVEA.CF0` (`cfg init 0`)
  - not shown: the Portra stills' tone values (taken after the log's 2 minutes; the JPEGs show the look), and saturation (the camera's value was 0 and both looks keep it)

## Test 33 details (Dec 14)

Indoor wall scene, hand-placed camera (the two runs are framed a little differently), P, Natural, Large Fine, JPEG.
Pictures and `FOVEA.LOG` in `flashtest/ep2/33-nrskip/result/`.

- **Log:** modes 0 and 1 were skipped on every shot logged, mode 4 (review) was not. Noise Filter Standard reads as
  `nf 0`, Off as `nf -2`, both with code 03: the menu's Off still runs the stage. ISO bands 1, 4, 5 for ISO 200, 1600,
  3200. The Grainy Film shot is not in the log (switched off before the 15 s quiet).
- **Black and white, ISO 1600** (the clean comparison): noise on the wall 2.9 luma levels (Standard) and 9.5 (skipped);
  luma quantizer (median) 2 and 10; 5.4 and 5.2 MB; no blocks.
- **Colour:** wall noise at ISO 1600 was 2.2 (Standard), 4.1 (Off), 7.2 and 6.2 (skipped, set to Standard and Off);
  at 3200: 2.6, 6.0, 8.5 and 8.6. **The skipped figures include JPEG block damage, so they are not grain strength.**
  Luma quantizer (median) 2 normally, 7 with Off at 3200, **21 at 1600 and 47 at 3200 when skipped**; files 3.0 to 3.8 MB
  against 5.4 to 6.5; 8x8 blocks visible when enlarged. Colour blotches rise too (Cb/Cr 0 to 0.3, then 1.4 to 2.0).
- **ISO 200:** skipping makes little difference to the eye (colour noise a little higher).
- Grainy Film: the wall is clipped to white, so it was not measured. By eye it is much harsher than the skipped shots.
- Not tried: a film look together with the skipped stage (the plugin replaced filmlook), other scenes, RAW+JPEG.

## Test 34 details (Dec 14)

Indoor wall scene, camera resting, M, Natural, Noise Filter Standard, JPEG. Five shots per series, one per variant.
Series: (1) ISO 1600, 1/60 f4, Large Fine; (2) ISO 3200, 1/50 f7.1, Large Fine; (3) ISO 1600, 1/50 f5, Super Fine
(inferred from 7.0 to 8.9 MB files and quantizers of 1 to 2; the EXIF does not name the mode). Exposures differ between
series, so compare inside one. Pictures and `FOVEA.LOG` in `flashtest/ep2/34-nrcycle/result/`, a crop sheet in
`flashtest/ep2/34-nrcycle/compare.png`.

- **Log:** all 15 shots cycled 0 to 4 as planned, no hang. One mode 3 pass in the first run, left alone by design.
- **Layers, read on the camera:** at all seven offsets the plugin changes, the block holds a threshold and two weights
  adding to 64. Threshold at ISO 1600 (3200 in brackets): +72 150, +84 8 (18), +96 7 (9), +104 4 (5), +116 12 (70),
  +128 11 (35), +136 9 (15). Weights filtered+original: 54+10, 24+40, 28+36, 28+36, then 51+13 three times. The word at
  +108 (not changed by the plugin) goes from 0 to 0x1010 at 3200.

Wall patch. Y: luma noise in 16x16 blocks. Cb/Cr: colour noise after 4x4 averaging. q: median luma quantizer.
Edge: step across 8x8 block edges over the step inside (about 1 means no blocks).

| Series | Variant | Y | Cb / Cr | q | Edge |
|---|---|---|---|---|---|
| 1600 Fine | stock | 2.1 | 0.1 / 0.3 | 2 | 1.11 |
| | brightness half | 3.8 | 0.1 / 0.3 | 3 | 1.05 |
| | brightness off | 5.1 | 0.2 / 0.3 | 7 | 1.12 |
| | colour off | 2.0 | 0.8 / 1.0 | 3 | 1.19 |
| | skipped | 3.5 | 0.9 / 1.0 | 15 | 1.44 |
| 3200 Fine | stock | 2.5 | 0.1 / 0.2 | 2 | 1.09 |
| | brightness half | 5.5 | 0.1 / 0.2 | 7 | 1.11 |
| | brightness off | 8.2 | 0.0 / 0.0 | 15 | 1.18 |
| | colour off | 2.6 | 1.1 / 1.4 | 3 | 1.13 |
| | skipped | 7.7 | 1.6 / 1.7 | 47 | 1.72 |
| 1600 Super Fine | stock | 2.1 | 0.2 / 0.3 | 1 | 1.02 |
| | brightness half | 4.6 | 0.2 / 0.3 | 1 | 1.00 |
| | brightness off | 6.7 | 0.1 / 0.3 | 2 | 1.00 |
| | colour off | 2.4 | 0.9 / 1.2 | 1 | 1.00 |
| | skipped | 6.6 | 1.2 / 1.2 | 5 | 1.04 |

- **The clean proof is Super Fine**, where compression is light: brightness off has the brightness noise of a skipped
  shot with the colour noise of stock, and colour off the reverse. In Fine the heavy quantizer can flatten colour by
  itself (the 0.0 at 3200).
- **Blocks come from compression, not from the grain:** they track the quantizer the camera picks to hold its file
  size. Fine at 3200 with brightness off is the one wanted case that compresses hard.
- **Horizontal lines on the flat wall** are in every variant, stock too: row noise over column noise is 1.5 to 1.9 in
  stock and 1.6 to 2.2 with brightness weakened. At ISO 1600 most of them repeat between separate shots (row correlation
  0.65 to 0.84 among the weakened shots), so they are mainly texture coming back, though fixed-pattern sensor noise
  would repeat too. At 3200 they mostly do not repeat (-0.1 to 0.4): random noise with a horizontal lean.

## Test 36 details (Dec 14)

The image of `ep2-film` `142a8a4` (`ac3b8421…`) flashed; `flashtest/ep2/36-grainflash`. With no `FOVEA.CFG` the looks and
the panel work and every slot's GRAIN reads OFF. The menu, Fn and panel checks with the card's `FOVEA.CFG` passed too
(the author's report). M, 1/50, Natural, NF Standard,
Large Fine; f7.1 at ISO 3200, f5 at 1600. Pictures in `36-grainflash/result/`; measures as in test 35.

| Shot | Wall Y | Wall Cb / Cr | q | Edge |
|---|---|---|---|---|
| 3200 Portra 2/3 (slot 3) | 5.4 | 0.1 / 0.1 | 6 / 9 | 1.06 |
| 3200 Portra full (slot 4, capped) | 5.5 | 0.1 / 0.1 | 6 / 9 | 1.06 |
| 3200 Velvia 2/3 | 6.7 | 0.3 / 0.6 | 10 / 17 | 1.17 |
| 1600 Portra off | 1.7 | 0.2 / 0.3 | 2 / 3 | 1.07 |
| 1600 Portra full | 5.4 | 0.1 / 0.3 | 5 / 8 | 1.04 |
| 1600 Portra full, RAW+JPEG | 5.3 | 0.1 / 0.3 | 5 / 8 | 1.05 |
| RAW Data Edit of that RAW | 5.3 | 0.1 / 0.3 | 5 / 8 | 1.05 |

- **The cap works on the camera:** full at 3200 comes out as 2/3 (same quantizer, same noise).
- **RAW Data Edit:** no hang; the developed JPEG has the grain and is pixel for pixel the in-camera one. It is a separate
  file (no ORF beside it; its bytes differ from the in-camera JPEG only in the first 36 KB, the header area).
- **Velvia 2/3 at 3200 is at quantizer 10**, the coarsest file so far and at the limit set for test 35. The wall crop
  shows no obvious blocks at 2x. No Velvia shot without grain was taken at 3200, so grain is not shown to be the only
  cause.
- The wall is darker than in test 35 (198 against 204 and up), so compare noise within this test only.

## Test 35 details (Dec 14)

The filmlook build of `ep2-film` `c8cbfb0` from the card (`FOVEADEV.BIN` `4db0b584…`), nothing flashed. Same indoor
scene, M, 1/50, Natural, NF Standard, Large Fine, JPEG; f4.5 at ISO 1600, f5.6 at 3200, f8 at 6400. All 13 shots are
in the planned order and each shows its slot's look. Pictures in `flashtest/ep2/35-grainsetting/result/`, a crop sheet in
`flashtest/ep2/35-grainsetting/compare.png`. No log (debug log off).

Y: luma noise in 16x16 blocks. Wall Cb/Cr: colour noise after 4x4 averaging. q: median luma / chroma quantizer.
The dark-patch columns are a coat (brightness about 30 of 255). Edge (block edges, about 1 means none) scatters by
about 0.05 between shots, so the quantizer decides.

| Shot | Wall Y | Wall Cb / Cr | q | Edge | Dark Y |
|---|---|---|---|---|---|
| 1600 Portra off | 1.7 | 0.4 / 0.3 | 2 / 3 | 1.07 | 3.2 |
| 1600 Portra 1/3 | 2.6 | 0.4 / 0.3 | 3 / 5 | 1.12 | 6.1 |
| 1600 Portra 2/3 | 3.9 | 0.4 / 0.3 | 3 / 5 | 1.04 | 9.0 |
| 1600 Portra full | 4.6 | 0.4 / 0.3 | 5 / 8 | 1.07 | 11.3 |
| 1600 Tri-X off | 2.9 | 0 / 0 | 2 / 3 | 1.02 | 3.2 |
| 1600 Tri-X full | 4.8 | 0 / 0 | 4 / 7 | 1.03 | 11.6 |
| 3200 Portra off | 2.2 | 0 / 0 | 2 / 4 | 1.08 | 5.2 |
| 3200 Portra 1/3 | 3.1 | 0 / 0 | 3 / 5 | 1.07 | 9.8 |
| 3200 Portra 2/3 | 3.9 | 0 / 0 | 5 / 9 | 1.11 | 14.6 |
| 6400 Portra off | 1.6 | 0.2 / 0.3 | 3 / 4 | 1.15 | 6.9 |
| 6400 Portra 2/3 | 3.3 | 0.3 / 0.3 | 5 / 9 | 1.14 | 16.2 |
| 1600 Velvia off | 2.9 | 0.3 / 0.5 | 2 / 4 | 1.06 | 3.3 |
| 1600 Velvia full (set in the panel) | 5.4 | 0.3 / 0.5 | 8 / 13 | 1.14 | 11.7 |

- **The thirds are real steps**, clearest in the dark patch (3, 6, 9, 11). Colour noise does not move with grain, in the
  wall or the dark patch. Black and white works this way too.
- **ISO cap:** 2/3 at ISO 3200 and 6400 is at quantizer 5, inside the limit set before the test (10), so full stays held
  at 2/3. Measured with Portra only; Velvia full at 1600 is already at 8. No shot ran full at ISO 3200 or up, so the cap
  itself has only run in the simulator.
- **Panel:** passed (the author's report): three lines without flicker with the histogram on and off, Up and Down
  wrapping, closing on OK, MENU and idle, and grain off again after a power cycle. Shots 12 and 13 show that the GRAIN
  line changes the picture.

## Looks from a card file (test 39, passed Dec 15)

`39-cardlooks/DCOLYMP/E0709999.BIN` (`8917eed2…`): test 38's image with a new plugin, which reads `FOVEA.LKS`
([16-card-looks](16-card-looks.md)). Way back: `39-cardlooks/fallback/` (the test 38 image), recovery card behind that.
The card file replaces Kodak Gold with `SWAP RB`, a look the flash does not have: most of red and blue change places
(reds turn blue, skies warm), greys unchanged.

1. Copy `39-cardlooks/DCOLYMP` to the card (no other `?070????.BIN`, no `FOVEADEV.BIN`, no `FOVEA.LKS` yet). Hold
   OK, switch on, release; fast blink = done. Switch off and on, delete `DCOLYMP`.
2. Copy `39-cardlooks/FOVEA.CFG` to the card root and restart. **Expected, as test 38:** the slots read PORTRA,
   ULTRA, TRI-X, GOLD, ...; the picture and panel as before.
3. Copy `39-cardlooks/FOVEA.LKS` to the card root and restart. **Expected:** slots 1 and 4 read SWAP RB, in the
   menu and (as "Swap RB") in the Fn panel; live view and the JPEG have red and blue mostly swapped with them. Other
   slots as before.
4. Change strength and grain with SWAP RB; take a few photos; play them back.
5. Model check: RAW+JPEG with FILM LOOK OFF, then develop that RAW in RAW Data Edit with SWAP RB on.
6. Replace the card's `FOVEA.LKS` with `39-cardlooks/broken-FOVEA.LKS` (renamed to `FOVEA.LKS`) and restart.
   **Expected:** the camera works; slot 1 reads PORTRA and slot 4 GOLD.
7. Delete `FOVEA.LKS` and restart: the same as step 2.

Pictures and notes into `39-cardlooks/result/`. To check the model:
`uv run ep2look check <folder of the two JPEGs> --stock <stock .BIN> --card ../flashtest/ep2/39-cardlooks/FOVEA.LKS`.

**Result (Dec 15): passed**, nothing odd. The pictures show: `PC154937` SWAP RB at 100%, `938` at 50% (its recorded
matrix is exactly the half blend), `939` the camera's own colour; `940` stock and `941` the same RAW developed with
SWAP RB, where the model is within 0.26 (mean Oklab x100, stock against SWAP RB 4.75). The menu names, the broken
file and the removal (steps 2, 3, 6, 7) rest on the report "nothing odd".

## Warmth, white balance gains from the card (test 40, passed Dec 17)

`40-warmth/FOVEADEV.BIN` (`6eb157a9…`, oly-film `filmlook` with `filmlook.wbr` / `wbb`) runs from the card instead of the flashed plugin; nothing is flashed. `FOVEA.LKS` puts the XZ-1 Natural look in slot 1; `warm/FOVEA.CFG` has `wbr=38`, `wbb=40`, `debuglog=on`. The plugin multiplies IMG_PARAM's R and B gains (+0x22, +0x28) before the builder runs and restores them after (static trace: `docs/ep2-port.md`, Hook points).

1. Card root: `FOVEADEV.BIN` and `FOVEA.LKS` only. Manual WB 5300 K, Natural, ISO 200, FILM LOOK = XZ-1 NAT, strength 100%, grain OFF, tripod, one scene. Shoot 2 at G-M 0, then 2 at G-M G-2.
2. Add `warm/FOVEA.CFG`, restart, G-M 0: shoot 2. Live view should look like the G-2 shots'. Then FILM LOOK OFF: 1 shot, no warmth expected. Last, with the same card: WB AUTO, pan live view between the wall and another light, 1 shot at each; WB must follow as stock (the gains are saved and restored around the builder, which runs about 60 times a second in live view).

**Expected:** the step 2 JPEGs match the G-2 ones; both differ from the G-M 0 control by R and B up. `FOVEA.LOG`: `wb scaled N, bad pointer 0, R 424 -> 440`, `B 356 -> 370`. The code before the change rebuilds byte-identical to test 39 (`694849ce…`, image `8917eed2…`), so only the warmth is new. In the log every report must show the stock gain (R 424), never an already scaled one (R 440 -> 456 would be double scaling). A freeze means battery out and `FOVEADEV.BIN` off the card. Measure with the same alignment and wall-ratio method as the Dec 17 WB shots.

**Result (Dec 17): passed.** Nine photos and the log in `flashtest/ep2/40-warmth/result/` (not in any repository). The recorded gains: control 424 / 356, menu G-2 440 / 370,
the plugin's shift 424 / 356 (the maker note does not see the scaled gains). On the wall (R/G, B/G): control 0.872 / 0.880,
menu G-2 0.923 / 0.922, plugin 0.923 / 0.924. The camera moved about 12 pixels when the card was changed; once the shots are
registered the plugin against the menu G-2 is 0.59 and 0.68 (mean Oklab x100, shot to shot 0.37 to 0.41), with a mean colour
(a, b) difference of 0.02 or less. Look OFF: no warmth (wall 0.857 / 0.859), and the log's count of scaled builds stayed at
1796 across two reports while it was off. `FOVEA.LOG`: `bad pointer 0` throughout, the starting gains are stock values with the
scaled ones 3.8% and 4% above them, no sign of scaling twice. With auto white balance the live gains follow the light
(244 -> 253 and 215 -> 223 in the log). Not checked: the flashed image with this plugin, RAW Data Edit, and the look file
carrying the shift.

## The look carries its warmth (test 41, passed Dec 17)

`41-warmlook/FOVEADEV.BIN` (`2d20a237…`, oly-film `filmlook` with a per-look `warmth`, 282 tests pass) from the card, nothing flashed; `FOVEA.LKS` has XZ-1 Natural in slot 1 with `|38,40`; no `FOVEA.CFG`. Steps in `flashtest/ep2/README.md`: the look at 100% (warm, as test 40), look OFF and another look (no warmth), 50% strength (about half). **Expected:** the first JPEGs match test 40's G-2 shots.

**Result (Dec 17): passed.** Five photos in `flashtest/ep2/41-warmlook/result/` (not in any repository) (no log: no `FOVEA.CFG`, so no debug log). Each shot against the camera model's
prediction from the look-OFF shot (`PC174976`), registered, mean Oklab x100 (a, b) of the extra shift: XZ-1 NAT at 100% +0.56, -0.31 and
+0.56, -0.33 (test 40's warmth was +0.53, -0.28); Velvia (slot 2) -0.08, +0.06 (none); XZ-1 NAT at 50% +0.14, -0.23, which is about
half in size (0.27 against 0.64) with a noisier direction (the model is least exact on blended matrices). The look-OFF shot has none
(otherwise the 100% shift would not show against it). The recorded gains are still the unscaled 424 / 356 and the recorded matrices are
the looks' (288 / 332 / 464 / 312, Q8). Repeat shots differ by 0.49. Not checked: the flashed image with this plugin, RAW Data Edit
with the shift, the auto white balance with a look that carries warmth.

## The recipe WB shifts as warmth, a trial (test 42, passed Dec 18)

Question: should the 12 flashed looks' `wb_shift` (Fuji recipe steps, 1% raw each, never applied) become `warmth` (ten times, per mille)? `42-warmtrial/` (`FOVEADEV.BIN` `2d20a237…`, `FOVEA.LKS`; oly-film `cardlooks/trial/`): slot 2 PORTRAW and slot 3 GOLDW are Portra 400 and Kodak Gold with warmth 10 x wb_shift ([20, -40], [30, -50]), slots 1 and 4 the plain looks. Shoot each slot in the room scene (manual 5300 K) and a scene you like; say which of each pair you prefer. The warm copies' matrices are nudged by 2 to 4 (of 4096) so photos can be told apart.

**Result (Dec 18):** the warm copies are preferred and about right (the user's report; eight photos, not in any repository). Warm minus plain, mean (a, b) x100: Portra +0.09, +0.57 (room, manual WB) and +0.13, +0.44 (second scene, auto WB); Gold +0.02, +0.86 and +0.13, +0.59. In ratios of the whole frame, R/G up about 3 to 4% and B/G down about 4 to 6% (Portra) and 8 to 10% (Gold), with manual and with auto WB. Slot 2 was Velvia (no `FOVEA.CFG`).

## The looks' warmth flashed (test 43, ran Dec 18)

`43-warmflash/DCOLYMP/E0709999.BIN` (`0e947fa4…`, plugin `32fcfe8a…`): test 39's image with `warmth` = 10 x the recipe `wb_shift` on the 12 looks that had one (Portra 400 [20, -40] and Kodak Gold [30, -50] as judged in test 42; Kodachrome, Ultramax, ClassicNeg, Cinestill, Ektachrome, Superia, Pro400H, Reggie Portra, Reggie Superia and Vision250D by the user's decision, not yet seen on the camera); the other 14 looks have none. **It flashes the firmware.** Way back: `43-warmflash/fallback/` (test 39's image `8917eed2…`). Steps in `flashtest/ep2/README.md`: flash, the menus as test 39, one shot in every slot and with OFF (the cast of the warm copies, K64 as warm as Portra, CINE800 cooler, TRI-X, ORTHO and OFF none), a scene of your own, strength 50% and OFF; then say which of the new ones to keep.

**Result (Dec 18): the flashed warmth works** (eleven photos `PC184988`-`98`, in `flashtest/ep2/43-warmflash/result/` (not in any repository); the user shot the eight slots, OFF, Portra at 50% and at strength OFF, and did not report anything odd). Each slot against the camera model's
prediction from the look-OFF shot (`PC184996`), registered, mean Oklab x100 (a, b) of the extra shift, shown as the photo / the model with the look's warmth: PORTRA +0.12, +0.51 / +0.13, +0.54; ULTRA +0.01, +0.29 / +0.03, +0.34; GOLD +0.05, +0.84 / +0.10, +0.90;
K64 +0.11, +0.41 / +0.16, +0.48; CL.NEG +0.16, +0.04 / +0.11, +0.12; CINE800 -0.39, -0.43 / -0.45, -0.39 (cooler, as expected). The model with the warmth is within 0.55 to 0.69 of each photo, without it 0.69 to 1.06 (repeat shots about 0.5).
TRI-X and ORTHO have none (0, 0 and the same error either way). PORTRA at 50% +0.04, +0.24 (the model's half: +0.05, +0.27); at strength OFF it is the look-OFF shot (a, b difference 0.00, -0.01). Recorded matrices are the looks' (Portra -5, 144; Gold -6, 143; the others as flashed in test 39).
Not reported or checked: the menu and panel steps and the shots in a scene of the user's own; the user's verdict on which of the ten new warm looks to keep.

## Screen probe for the look tag (test 44, ran Dec 18)

`44-screenprobe/FOVEADEV.BIN` (`aedae342…`, `plugin/screenprobe`), from the card, **nothing flashed**; no film looks while it is on the card. Each Fn release saves the screen layers and display registers ([17-look-tag](17-look-tag.md)). Steps in `flashtest/ep2/44-screenprobe/README.txt`.

**Result (Dec 18): passed.** 19 snapshots, no failed file, no freeze reported; the writes waited for the one photo
(`flashtest/ep2/44-screenprobe/result/`, not in any repository). Shots 1 and 2 were screens 1 and 2 with the wrong
settings (RAW+JPEG); shots 3 to 19 are screens 1 to 6 and 8 to 18 (7, MF magnify, was not reached). Screen 16
(half-press) was taken in movie mode.

- The layers and their addresses are as in test 17. `PORTRA` at (8, 217) is clear on every shooting screen.
- Live Control's strip covers the spot. The Super Control Panel leaves it clear and keeps the mode box.
- Picture only, playback, the review picture and the dialogs have no mode box at top left.
- Live view builds: running on shooting screens, the Super Control Panel and the review picture (4 to 26 ms old);
  stale in the menu (8 s), playback and the dialogs.
- Fn's handler ran on shooting screens, the menu and the review picture; not on the Super Control Panel, in playback,
  the playback OK menu or RAW Data Edit.
- In playback the camera itself acts on Fn (the author; the dumps suggest a zoom frame).

## The look tag (test 45, ran Dec 18)

`45-looktag/FOVEADEV.BIN` (`b87e722b…`, filmlook with the look tag), from the card, **nothing flashed**. Steps in
`flashtest/ep2/45-looktag/README.txt` ([17-look-tag](17-look-tag.md)).

**Result of test 45 (Dec 18):** all works as expected, except that the tag flickers sometimes, which the camera's own
controls never do (the author's report).

## Less tag flicker (test 46, passed Dec 18)

`46-tagflicker/FOVEADEV.BIN` (`c1027ad4…`), from the card. The task now looks every 5 ms (test 45's build: about every
30 ms) whether the tag was drawn over, and takes it out only after the screen has failed the rules for 40 ms. With
`filmlook.debuglog=on` the reports count the repaints, to find the cause if it still flickers. Steps in its `README.txt`.

**Result (Dec 18):** the tag looks like it no longer flickers (the author, by eye). No log was needed.

## The look tag flashed (test 47, passed Dec 18)

`47-looktagflash/DCOLYMP/E0709999.BIN` (`b00023f0…`, plugin `c1027ad4…` as test 46): test 43's image with the look tag.
**It flashes the firmware.** `FOVEADEV.BIN` must be off the card. Way back: `47-looktagflash/fallback/` (test 43's image
`0e947fa4…`). Steps in its `README.txt`.

**Result (Dec 18): it works** (the author). This is now the image on the camera.

## Dialog detection and the EXIF hook (test 48, ran Dec 19): EXIF passed, detection failed

`48-rawprobe/FOVEADEV.BIN` (`6910cfb6…`, `plugin/rawprobe`), from the card, nothing flashed: a log-only probe
([15](15-in-camera-editor.md), [18](18-look-in-exif.md)). Log, dumps and photos in `flashtest/ep2/48-rawprobe/result/`.
The camera's language is Japanese. No freeze, no failed file, no dropped record.

**Dialog test (`osdtext_raw_dialog`): failed.**
- RAW Data Edit's dialog matches with Execute or Cancel selected, on each buffer as it is drawn (dumps 4, 5).
- **The erase confirm also matches** (dumps 6, both buffers; the log at erase key `0x86`). It is the same screen but for
  the title text: colour 3 there, 7 on RAW Data Edit.
- No match on: playback (4, "above" only), the playback OK menu (9), the reset confirm, a menu list, the develop's
  progress screen (0). UP and DOWN on the dialog logged no change.
- The buffer not on screen can be stale (shot 4: `f 9`).

**EXIF hook (`exif_serialize`): passed.** Called for the JPEG shot (type 0), the ORF (2) and JPEG (0) of RAW+JPEG, and
the develop (0); record `add3d400` each time. RAW+JPEG runs still builds 1, 0, 4 twice, the ORF's EXIF after the first
set. All files decode, ImageDescription is the stock text.

**Also seen.**
- No live view build on the dialog or during the develop. A shot has one between its modes 0 and 4.
- RIGHT and a right dial turn leave the dialog up; LEFT and a left turn go back. Both turns logged event `02030041`,
  param 0: the direction is not in what was logged.
- `OLYMPUS DIGITAL CAMERA` is in each file twice: ImageDescription (IFD0) and maker note tag 0x0209 (CameraID).

## The look's name in EXIF (test 49, passed Dec 19)

`49-exifname/FOVEADEV.BIN` (`7f4ae6dd…`, filmlook at `bec5847`), from the card, nothing flashed: writes the look,
strength and grain into ImageDescription ([18](18-look-in-exif.md)). Steps in `flashtest/ep2/49-exifname/README.txt`,
REC VIEW on.

**Result (Dec 19):** photos all show normally (the author). Files in `49-exifname/result/`, checked on the computer:
- JPEG, RAW+JPEG (both files), 5 sequential frames (all five) and RAW Data Edit carry the right look, strength and
  grain (`Vision3 250D 50% Grain High`; a develop of a test 48 ORF: `Reggie Portra 100% Grain High`).
- With the look OFF, a shot and a develop keep the camera's text. CameraID (maker note 0x0209) never changes.
- All 16 JPEGs decode, and all ORFs with libraw.
- JPEG Edit after power-on of an unnamed photo gave the camera's text, which does not show whether it was left alone.
  Step 9 was not in these files; it was run again, below.

**Step 9 (Dec 19, `result/step9/`): passed.** A new Kodak Gold shot, then a JPEG Edit of the step 1 photo: the edited
file keeps `Portra 400 100% Grain Low`, so JPEG Edit takes no waiting name. REC VIEW ON was asked for; the author did
not confirm the setting.

## The look's name in EXIF, flashed (test 50, passed Dec 19)

`50-exifflash/DCOLYMP/E0709999.BIN` (`2acd0804…`, plugin `7f4ae6dd…` as test 49): test 47's image with the look name in
EXIF. **It flashes the firmware.** `FOVEADEV.BIN` must be off the card. Way back: `50-exifflash/fallback/` (test 47's
image `b00023f0…`). `olyfw check` passes. The
image differs from test 47's only in the plugin region of block 0, and the plugin in it is test 49's file byte for byte.
Steps in its `README.txt` (ART and a JPEG Edit after it included: the ART case has only run in the simulator).

**Result (Dec 19): passed.** The menu functions work as before (the author). Their steps: Portra 400, a RAW Data Edit in
Vision3 250D, an ART1 shot, a JPEG Edit to sepia. On the computer (`result/`, 10 files):
- RAW+JPEG with a look, a shot after switching off and on, and a RAW Data Edit with another look carry the right text;
  the look OFF and an ART shot (maker note ArtFilter 2) carry the camera's. The JPEG Edit after the ART shot keeps its
  source's caption. All files decode.
- Photo 065 is not in the folder. REC VIEW was not reported.

**This is now the image on the camera.**

## Look pick on RAW Data Edit (test 51, ran Dec 19): no text on the dialog

`51-rawpick/FOVEADEV.BIN` (`a5ad959f…`), from the card. Step 2 failed: nothing left of Execute. No other step was run.

- No screen record from playback: the screen stack the plugin read stayed at depth 0 there (test 52), so nothing
  changed to log.
- Not the drawing rule: test 48's dumps of this dialog have the area left of the buttons clear (colour 0).
- Next, test 52 (`ab918eed…`): the same plugin with the whole stack, each LEFT/RIGHT and the drawing in the log; the
  screens are sampled for about 10 minutes after the last report, not only until it.

## Look pick: why nothing showed (test 52, ran Dec 19)

`52-rawpick-log/FOVEADEV.BIN` (`ab918eed…`), from the card. No text; LEFT on the dialog closed it, as stock.

- Each LEFT on the dialog logged screen stack depth 0: the plugin looked for the dialog in a place playback does not
  use: the stack does not hold its screens. The key hook itself works there.
- Next, test 54 (`996bf100…`): the dialog recognised from the screen (15).

## Highlight and Shadow on the tone curve (test 53, ran Dec 19): passed

`53-tonecurve/FOVEADEV.BIN` (`4d5b16e5…`, test 50 plus the curve only), from the card. One RAW developed with the curve
on and off.

- Brightness, curve on against off, at stock levels 32 / 64 / 128 / 192 / 224: CineStill -5 / -12 / -26 / -26 / -17,
  Vision3 250D -13 / -16 / -3 / +11 / +10, Reggie Superia -3 / -6 / -10 / -8 / -5, Reggie Portra -1 / -2 / -6 / -7 / -5,
  Velvia 0 everywhere. All within 1 level of the model. CineStill at 50% is about half.
- Log: live view's curve made on every build, no bad pointer, the camera's curve the same in all 29 reports (nothing
  piles up), live view at the same rate with the curve on and off.
- Part C (no debug log): the Fn panel flickers the same with the curve on, off and with the flashed plugin (test 50).
  It was the histogram view; in the normal view it flickers less, as before, at a level the author accepts. Not from
  the curve.
- The movie clip played back with the look and without flicker.

## Look pick on RAW Data Edit (test 54, ran Dec 19): works, text left after MENU

`54-rawpick/FOVEADEV.BIN` (`996bf100…`), from the card. Log and photos in `flashtest/ep2/54-rawpick/result/`.

- The dialog is recognised; LEFT and RIGHT step the pick. Captions of the develops: the picked look (CineStill 800T
  100% Grain Low), the camera's text with Off, the current look (Kodak Gold) with CURRENT.
- The dial is as stock: left goes back, right does nothing.
- **MENU left part of the text on the playback menu for a while**: lines are up to 192 pixels wide and reach under
  the menu (x 130 on), and were erased only whole. Now erased column by column, leaving what the camera drew.
- Test 55 (`2539079c…`) checks that.

## Look pick on RAW Data Edit (test 55, passed Dec 19)

`55-rawpick/FOVEADEV.BIN` (`2539079c…`), from the card, nothing flashed. "All fine": no text left after MENU, the menu
whole, the develop as before. No log or photos were kept.

## Highlight and Shadow and the RAW look pick, flashed (test 56, passed Dec 19)

`56-curveflash/DCOLYMP/E0709999.BIN` (`51a72b4a…`, plugin `107013f0…`), flashed.

- One RAW taken with CineStill, then developed with OFF and with Kodak Gold. Against the OFF develop, the camera
  model is off by 0.22 (Oklab x100) for CineStill (5.4 with the curve left out) and 0.27 for Gold.
- Captions: CineStill 800T 100% Grain Low, `OLYMPUS DIGITAL CAMERA`, Kodak Gold 100% Grain Low.
- The author: all menu operations seem fine.

**This is now the image on the camera.**

## Toning probe (test 57, passed Dec 20)

`toneprobe` (`090b0caf…`) as `FOVEADEV.BIN` from the card, nothing flashed. Log and photos in `flashtest/ep2/toneprobe/`.
The three colour tables read back and take a written curve; P mode JPEGs are tinted in the dark tones, and stock
again with the tint off and in Cross Process. The order against the tone curve is not settled. Details:
[19-toning.md](19-toning.md).

## Split toning in filmlook (test 58, passed Dec 20)

`58-toning/FOVEADEV.BIN` (`ed32fd6d…`), from the card, nothing flashed. Log and photos in `flashtest/ep2/58-toning/result/`.

- Log run (live view, Velvia): all hooks installed, the upload hook toned every pass that had the look (7687 in
  132 s), its slowest 2.3 ms. No lag in live view (the author).
- One RAW, developed with Velvia and Kodachrome, toning on and off. The develop with toning is pixel for pixel the
  camera's own JPEG of the shot. On minus off matches the preview's tint: by luma within 0.4 levels for Velvia (up to
  R+4, G-3, B+4) and Kodachrome (R+2.5, B-3.6).
- **The tint comes before the tone curve.** The same pairs against the model with the other order fit worse: the
  best scale of the measured tint is 0.99 (Velvia) and 0.96 (Kodachrome) with the tint before the curve, 1.13 and
  1.07 after it. In Velvia's darks (luma 48, B) measured +2.8, before +2.7, after +2.0.
- Look OFF and ART Cross Process: nothing seen wrong.
- **Open:** in step 3 the RAW Data Edit dialog showed no look pick; the author picked the look in live view. In step 4,
  the same plugin after another switch-on, it showed. Cause unknown; no log of it. The dialog is read off the screen
  layer, which the tint does not touch. But the boot of step 4 had `filmlook.toning=off`, which also leaves out the
  upload hook, so toning is not ruled out. **Test 59** (`flashtest/ep2/59-lookpick`, not run) logs the dialog's
  detection bits (1f = recognised) with toning on and off.

## Look pick missing on RAW Data Edit (test 59, ran Dec 20): not toning, the title bar's colour

`flashtest/ep2/59-lookpick/result/FOVEA.LOG`. No pick with toning on or off, so **toning is ruled out**. The
dialog's detection bits were 0e: buttons, clear above and footer matched, the title bar's corners (colour 10) did
not. After one pass through the playback view without text (INFO) the bits were 1f and the pick showed, also back
on the view with text (the author). Later the INFO way no longer worked; DELETE on the dialog showed the pick once
and not again, so neither is a workaround. The recognition is test 54's and in the test 56 flash, so the fault is older
than toning. **Test 60** (`flashtest/ep2/60-titlebar`, not run): rawprobe's screen dumps of the failing dialog.

## Look pick with a low battery (test 61, passed Dec 20)

The author: the battery icon at the top right of the screen showed, and with it the dialog shows no pick. The check
read two title bar points at the far right (x 310); they are now at x 60. `flashtest/ep2/61-battery` (plugin
`136bdc1a…`). The author: all as expected. Test 60 (screen dumps) is not needed.

## Toning and the look pick, flashed (test 62, passed Dec 20)

`62-toningflash/DCOLYMP/E0709999.BIN` (`4e05b3a3…`, plugin `136bdc1a…`, `olyfw check` ok). Fallback in its
folder: test 56's image (`51a72b4a…`). Steps in its README.txt.

- The author: nothing odd. Vision3 250D used instead of Velvia. Photos in `result/`: Vision3 250D, a Kodachrome 64
  (toned) develop, a movie, and shots with the camera's own caption.
- Two quirks, kept for later ([05-next-steps.md](05-next-steps.md), section 7): a thin part of the pick's text
  rarely left after MENU on RAW Data Edit; the Fn panel flickers when changing looks, most in the histogram view.

## Card files renamed to FILMFX, flashed (test 63, passed Dec 20)

`63-filmfx/DCOLYMP/E0709999.BIN` (`721341e4…`, plugin `e3a13404…`, `oly-film` b666a6b), flashed. Card files are now
`FILMFX.*` and the development override `FILMDEV.BIN`. Fallback: test 62's image (it reads `FOVEA.*`). Logs and
photos in `result/` by step.

- From the card first (old loader, `FOVEADEV.BIN`): `FILMFX.CFG` and `FILMFX.LKS` read, the card look SwapRB in
  slot 1, red and blue swapped in the JPEG.
- Flashed: the same card look; a Velvia RAW+JPEG with the normal colours; RAW Data Edit showed the look pick.
- `FILMDEV.BIN` (`hello`) ran instead of the flashed plugin and wrote `FILMFX.LOG`, so the new loader reads it.
- The author: all as expected. `result/3/PC205163.ORF` and, taken later,
  `result/PC205164` (tag showing Portra 400) have the camera's stock colours and no name: shot right after switch-on.
  An older fault, fixed in test 65, below.

## Highlight, Shadow and toning from the card, then flashed (test 64, passed Dec 20)

`flashtest/ep2/64-curvecard`: image `DCOLYMP/E0709999.BIN` (`396e487f…`, plugin `ce5cf201…`, `oly-film` 381cd25),
flashed. Fallback: test 63's image (`721341e4…`). Steps in its README.txt. Photos and logs in `result/` (step 1, from
the card with `FILMDEV.BIN`) and `result/3/` (flashed).

- From the card: `FILMFX.LKS` read, three looks replaced, none refused. Live view and stills applied Highlight and
  Shadow at 35 and -35 tenths (Curve Hi); Tone applied its toning (105 pass uploads toned in the first report, 2213 us
  slowest).
- Flashed: the same log. Curve Hi on stills (`PC205175`, `PC205176`, developed in RAW Data Edit) against the camera's
  own OFF develop (`PC205177`), checked with `looklab check`: Oklab error x100 mean 0.27 (p90 0.49) against 8.91
  untouched.
- The author: nothing odd on the camera.
- Not checked: Tone and Plain have no stock pair, so only the log and the EXIF look names show them.
- Logged, not judged: the tag's "text lost" counter reads 7 in the flashed run (4 in the card run). Nothing seen on
  the camera. Also `still used contrast 2` for Plain in the card run, not explained.

## A shot right after switch-on, then flashed (test 65, passed Dec 20)

`flashtest/ep2/65-bootshot`: plugin `4f8a5cf9…` (`oly-film` 8c895f3) from the card, then flashed (image `a57e8371…`; fallback
test 64's, `396e487f…`). Photos and logs in `result/on-card/` and `result/flashed/`.

From the card:

- `PC205181`-`190`, taken after switch-on with the debug log on and then off: all black and white, JPEG and ORF
  previews, with "Tri-X 400 100% Grain Off" in the EXIF.
- `PC205191` (ART): the Art Filter picture, no look name.
- Log: the new plugin ran ("26916 bytes"). The three test boots read "look Tri-X 400" before the hooks, 0.04 to 0.16 s
  after the log's start, so **the camera has the setting that early**. (The first boot, the setup one, read Ultramax,
  the row's value then.)
- The files do not show how long after switch-on each shot was taken.

Flashed:

- Shots after switch-on (`PC205199`-`201`, `204`): black and white ORF previews with "Tri-X" in the file; the JPEGs of
  200, 201 and 204 are black and white with the name (199's JPEG is not in the results).
- RAW+JPEG `PC205202` with Velvia; its develop in RAW Data Edit, `PC205203`, is named Portra 400.
- Log: "26916 bytes", and "look Tri-X 400" read before the hooks on both logged boots.
- The author: nothing odd.

## Fn panel flicker, lines changed in place (test 66, ran Dec 20): partly

`66-panelswap/FILMDEV.BIN` (`0c8b2072…`, `oly-film` 0ab6a19), from the card, against the flashed plugin `4f8a5cf9…`.
The author:

- Still flickers on a look change: GRAIN, and "sometimes also strength (like 70-80% of the time)".
- "Histogram flickers more (and feel slower)". Not said whether slower than with the flashed plugin.
- Closing with OK, MENU and after 10 s: no letters left behind.
- The flashed plugin flickers more: all three lines on every change. So the in-place change helps.

Log: `66-panelswap/result/FILMFX.LOG`. Its histogram setting was not recorded. It has lines drawn over (0 to 4 a change,
both after look and after strength changes; the count cannot be told apart by cause), and 100 to 300 ms between a panel
change and the text being replaced: the plugin's task (priority 12) runs late while the camera takes the setting.

## Fn panel, lines swapped with interrupts off (test 67, ran Dec 20): failed

`67-panellive/FILMDEV.BIN` (`589babc4…`, `oly-film` 69f4304), from the card. The author: the camera freezes after
changing looks, and the look tag at the bottom left flickers (before: only very rarely). No log. The one new thing in
that build that can stop the camera is the stretch with interrupts off around each line's swap; not proven.

With `FILMDEV.BIN` deleted the camera starts and works as before (the author).

## Fn panel, only changed lines redrawn (test 68, ran Dec 20): passed

`68-panelbusy/FILMDEV.BIN` (`4fc6fb70…`, `oly-film` 7fd705b), from the card. The author: "it only very rarely flickers
now". No freeze reported. Nothing said about the look tag.

Log (`68-panelbusy/result/FILMFX.LOG`; histogram setting not recorded): every change redrew only its own lines, none was
missing at a change. The camera draws over the panel on most frames, and the display hook puts it back before the frame
is shown; only twice was a line found drawn over in the buffer already on screen.

## Panel flicker fix, flashed (test 69, passed Dec 20)

`69-panelflash/DCOLYMP/E0709999.BIN` (`4fe6ca4b…`, plugin `4fc6fb70…`, `oly-film` b973c85). The author: everything works.
The log reads "28068 bytes" (`69-panelflash/result/`, with RAW+JPEG shots and a movie). One quirk, kept for later: with
the panel open, moving the camera around quickly tears the live view; with the panel closed it does not. Not compared
with the earlier plugin.

## Strength and warmth session (Dec 21, no flash)

Image `4fe6ca4b…` already on the camera; photos in `flashtest/ep2/70-warmth-session/result/` (not in any repository), sheet
and script `tools/warmcheck.py`. One room scene (door, coats, bag), manual WB, JPEG+RAW; card sets `set1` and `set2`
(FILMFX.CFG, eight slots each; the author's FILMFX.LKS swapped out for Ultramax).

- **A, strength steps (Portra 400; PC215223, 225-230; 224 not taken).** Whole-frame R/G and B/G: 100% 1.057 / 0.859, 80%
  1.045 / 0.865, 60% 1.036 / 0.867, 40% 1.017 / 0.876, 20% 1.006 / 0.879, 10% 1.001 / 0.880, OFF 1.000 / 0.878 (an OFF
  RAW+JPEG, PC215235: 0.999 / 0.877). Monotonic and near linear. 20% and 10% are within 0.6% of OFF, so the last two steps
  hardly show. EXIF text reads `Portra 400 <n>% Grain Off`, `0%` at OFF.
- **C, RAW Data Edit (PC215236, Portra 400 picked, executed on the OFF shot) against a live Portra 400 JPEG (PC215237):**
  R/G 1.050 against 1.055, B/G 0.863 against 0.859, and the live shot at 100% (PC215223) 1.057 / 0.859. The same within
  about 0.5%. The EXIF text has the look. So the shift reaches RAW Data Edit.
- **D, maker note:** all 20 JPEGs read 424 / 356 / 256 / 258, whatever the look and strength.
- **B, the ten looks at 100% (PC215238-247).** R/G, B/G: Gold 1.060 / 0.779, Kodachrome 1.050 / 0.852, Reggie Portra
  1.057 / 0.884, Reggie Superia 1.036 / 0.870, Ultramax 1.013 / 0.825, Classic Neg 1.050 / 0.915, Vision3 250D 0.998 /
  0.898, CineStill 0.963 / 0.915, Ektachrome 0.942 / 0.892, Pro 400H 0.976 / 0.936. The order follows the warmth values
  (Gold and Ultramax the lowest B/G, the three cool looks the lowest R/G). The matrices differ per look, so this is not
  warmth alone. The scene changed a little after the card swap (the last three are from set2). The author judged them (Dec 21): all fine, none to tone down.

## Saturation steps from the card (Dec 21, no flash)

Image `4fe6ca4b…` on the camera; `flashtest/ep2/71-saturation-steps/` (card files `FILMFX.LKS` and `FILMFX.CFG`; photos in
`result/`, not in any repository; read with `tools/satcheck.py`). Five card looks `SATM2` .. `SATP2` replaced Velvia, Ektar100,
Bleach, TealOrange and Aerochrome; they differ only in the look's saturation field (-2 to +2, contrast and sharpness kept)
and a 1 to 3 % blue-into-red matrix nudge (the card refuses looks that compose to the same matrix). Room scene, tripod, P /
Natural, manual WB, ISO 200, strength 100%, grain off. The camera took all five looks (names show in the EXIF text).

**Result: the saturation field reaches the JPEG and the steps are even.** Whole-frame chroma against the look-OFF shot
(PC215248), over pixels whose reference chroma is above a floor:

| Look | SAT -2 | SAT -1 | SAT 0 | SAT +1 | SAT +2 | OFF again |
|---|---|---|---|---|---|---|
| Chroma | 0.799 | 0.889 | 0.988 | 1.084 | 1.195 | 0.959 |
| Cb / Cr gain | 0.788 / 0.802 | 0.874 / 0.877 | 0.982 / 0.974 | 1.073 / 1.058 | 1.180 / 1.162 | 0.930 / 0.909 |

Against SAT 0 each step is about x0.90 down and x1.10 up (0.809, 0.900, 1.097, 1.209), matching the +1 factor 1.09 from the
stock menu. Cb and Cr scale alike and brightness stays within 1 (Y change -0.9 to +0.2). The OFF repeat reads 0.959, so
shot-to-shot drift is about 4 %; the matrix nudge adds about 1 %. The optional shot 8 (camera saturation +1) did not do
that: PC215255 records contrast +1 (maker note 0x521), not saturation, so it says nothing. Live view was not reported.

## Fn panel over a directional menu (Dec 22, no flash)

Card test `flashtest/ep2/73-fn-over-menu`: image 4fe6ca4b (test 69) as it was, no card files. The ISO, AF, WB and Drive menus
all behaved the same.

**Result: the panel opens over the menu, and the menu stays alive under it.**

- Fn with a menu open: the panel opens over the menu (not replaced, not ignored).
- With the panel up, the direction keys move the panel, but the dials still change the menu's setting.
- Closing the panel leaves the menu on screen. No leftover drawing.
- Control: Fn on the normal shooting screen works. A double press and a 2 s hold gave nothing odd. A menu left to time out, then Fn: normal.
- Panel open first, then a direction key: the panel keeps priority and the menu does not open.
- Super Control Panel open, then Fn: the panel did not open.

## Grain open items (card test 72, shot Dec 22, no flash)

Image `4fe6ca4b…` as it was, card `FILMFX.CFG` only (`flashtest/ep2/72-grain-open`, pictures in `result/`). Indoor wall
scene, M, 1/50, Natural, FILM STRENGTH 100%, JPEG; f5 at ISO 1600, f7.1 at 3200, f10 at 6400. All 18 shots are in the
planned order (`PC225256` to `266`, `269` to `275`), with look and grain confirmed by the EXIF text. The Noise Filter
setting is not in it: the order Off, Low, Standard, High is inferred from the falling noise of the grain-OFF shots. The
scene held across the card swap (wall mean 192 and 193 for Portra and 208 to 210 for Velvia; dark patch 30 to 31).

Measured with `tools/graincheck.py`, wall box 0.10,0.10,0.40,0.40, dark box 0.575,0.30,0.625,0.45 (the coat). Luma noise
does not compare with tests 35 and 36 (other patch); quantizers do (Standard, full at 1600: 5 / 8, as test 36).

| Shot | Wall Y | Dark Y | q | Edge | MB |
|---|---|---|---|---|---|
| 1600 LF NF Off, grain off / High | 2.6 / 3.1 | 7.8 / 10.7 | 3 / 4 | 1.05 / 1.05 | 6.0 / 6.1 |
| 1600 LF NF Low, off / High | 1.8 / 3.4 | 5.3 / 10.9 | 2 / 5 | 1.08 / 1.06 | 5.6 / 5.8 |
| 1600 LF NF Standard, off / High | 1.5 / 3.3 | 3.9 / 10.7 | 2 / 5 | 1.08 / 1.05 | 5.1 / 5.9 |
| 1600 LF NF High, off / High | 0.8 / 2.4 | 2.5 / 8.4 | 2 / 3 | 1.25 / 1.06 | 4.1 / 5.9 |
| 3200 LF Velvia off / 2/3 / High (capped) | 2.7 / 5.1 / 5.0 | 4.4 / 11.4 / 11.2 | 3 / 10 / 10 | 1.09 / 1.15 / 1.15 | 5.6 / 4.9 / 4.9 |
| 3200 SF Portra off / High, no cap | 1.7 / 4.8 | 5.0 / 15.5 | 1 / 2 | 1.01 / 1.00 | 7.6 / 8.8 |
| 3200 LF Portra High, no cap | 4.5 | 15.6 | 9 | 1.13 | 5.1 |
| 3200 SF Velvia off / 2/3 / High, no cap | 2.7 / 4.9 / 5.4 | 4.3 / 11.4 / 13.9 | 1 / 3 / 4 | 1.01 / 1.01 / 1.00 | 8.2 / 8.5 / 8.3 |
| 6400 SF Portra High, no cap | 5.8 | 16.6 | 3 | 1.00 | 8.4 |

- **Every Noise Filter setting shows grain and stays clean** at ISO 1600 (quantizer 5 or less). The 1.25 edge ratio at NF
  High, grain off, is a near-flat wall (Y 0.8), where the ratio says little.
- **NF High keeps some filtering at full grain:** noise is lower (dark patch 8.4 against 10.7 to 10.9). Not traced; the
  layers were read at Standard (test 34).
- **Velvia's quantizer 10 is from the grain:** 3 with grain off. The cap works (High equals 2/3).
- **`graincap=off` was read** (Velvia High differs from 2/3, unlike with the cap on).
- **Super Fine is clean** at full grain at 3200 and 6400 (quantizer 4 or less, edge 1.00).
- **Large Fine, full, uncapped, Portra:** quantizer 9, about what Velvia gets with the cap (10). No blocks seen in 3x
  crops of either.
- **Speed:** the author felt some shots were slower, not which. The files cannot tell: their time is the capture time.

## Fn over a directional menu, probe (test 74, Dec 22, no flash)

`flashtest/ep2/74-fn-menu-probe`, debug log on, no photos, 19 Fn releases. `menu`, `edges`, `last build` and the UI words did not
tell the cases apart, and `opaque` did not (the histogram alone reads 100). The OSD buffer on screen at the release did: ISO,
AF, Drive and WB menus, and the ISO menu with the histogram and with the level gauge, all 0xAF010000; the plain screen, twice,
and the plain screen with the histogram, 0xAF064600. Used for the fix (flash test 75, not run).

## Fn ignored in a directional menu (tests 75 to 78, Dec 22): passed

- **Test 75** (from the card, flip-buffer check): failed. The panel still opened in menus, then Fn stopped opening it on plain screens and could not close it. The flipped buffer follows our own drawing, a parity, not a menu flag.
- **Test 76** (card, middle-box share, band 1 to 50): menus ignored Fn; the crosshair grid read 1 per cent and was blocked. Readings: menus 8 to 28, plain 0, crosshair 1, level gauge 55, histogram 100.
- **Test 77** (card, band 4 to 40): passed.
- **Test 78** (flashed, image ca0dfcf8, plugin 2fad6f66; fallback was test 69's image): passed. Menus ignore Fn, the panel opens and closes on every plain screen tried. Full suite 513 passed. Untried: AF frame and focus peaking on a plain screen.

## Passes of a Grainy Film shot (test 79, Dec 22, no flash): froze

`flashtest/ep2/79-grainyprobe` (`plugin/grainyprobe` at `f35b0b0`, plugin `bd720311`). The P shot worked (`PC225280.JPG`); the camera
froze on turning to ART, with Cross Process selected from before. The log has two boots and no report, so no times.

- **Cause (static, reproduced in the simulator):** the hook read `ucExpose` through ctrl+0x3C for every pass it kept. On
  a change of the live view frame, `FUN_6f55cf76` runs a border fill (`FUN_6f562be0`, mode 23, output 1920 wide), which leaves that
  pointer unset. The plugin took it for a big pass and read from whatever address the stack held.
- **filmlook is not affected:** it follows ctrl+0x3C only inside the two curve builder hooks, for white balance, where the stock
  builder follows it too.
- Fixed: the pointer is read only in modes whose handler reads it, and only if it points into RAM. Test 80 repeats the test.

## Passes of a Grainy Film shot (test 80, Dec 22, no flash): passed

`flashtest/ep2/80-grainyprobe` (`plugin/grainyprobe` at `740289d`, plugin `92d318e7`). No freeze on entering ART, so the fix after
test 79 holds. Five Large Fine shots at ISO 800, all in the log, no pass dropped. By the user: Grainy Film took a few seconds longer, with
the loading bar on screen.

| Shot | Tiling | Develop | Mix | Curve | Small copies | Encode | All passes |
|---|---|---|---|---|---|---|---|
| P (`PC225281`, `84`) | | | | | | | 0.73 s |
| Grainy Film, first (`82`) | 0.10 | 0.15 | 0.49 | 0.10 | 0.12 | 0.48 | 1.42 s |
| Grainy Film, straight after (`83`) | none | 0.15 | 0.49 | 0.09 | 0.11 | 0.48 | 1.32 s |
| Grainy Film, after P (`85`) | 0.10 | 0.15 | 0.48 | 0.10 | 0.12 | 0.48 | 1.42 s |

- **The texture is kept between Grainy Film shots** and made again after a shot in P, as the code says.
- **Mix = picture + texture, clipped at 255**, in all 96 luma samples of three shots. The curve after it is the same for all.
- **Loading the texture** (flash read and widening by the CPU, before the tiling) is outside the passes, so not timed. From the photos'
  times in EXIF (whole seconds) it is between 0.1 and 1.6 s, if the camera takes as long from shutter to develop in every shot.
- The passes explain 0.6 to 0.7 s of the wait the user saw. The rest is the loading or something outside `img_exec`; not measured.
- The mix buffer (0xAA53BAE0, 24 MB, from `FUN_6f204720`) covers the place a P shot's JPEG goes to (0xAA544AE0). Grainy Film
  frees it before it encodes to the same address.

## A colour still by way of memory (test 81, Dec 22, no flash): passed

`flashtest/ep2/81-memshot` (`plugin/memshot` at `6a73e8c`, plugin `5cc5172f`). Six Large Fine shots in mode M, f/8, 1/4 s at ISO 200 (four)
and 1/30 s at ISO 1600 (two); every second one developed to memory (mode 4) and encoded from there (mode 21), no grain.

| | Develop | Encode (two calls) | In all |
|---|---|---|---|
| Stock (3 shots) | | 0.36 to 0.37 s | 0.36 to 0.37 s |
| By way of memory (3 shots) | 0.17 to 0.18 s | 0.31 to 0.33 s | 0.49 to 0.50 s |

- **Same picture, as far as measured.** Mean colour within 0.1 in Cb and Cr; mean brightness within 0.8 of 255 (two stock shots
  differ by 0.3). At ISO 1600 the noise is the same in every band, brightness and colour. Same quality steps (8 or 9), same
  quantizer entries checked, no missing edge rows or columns, no clear shift of colour against brightness.
- One memory shot (`PC225289`) is softer on the wall than the other three at ISO 200, but the other memory shot there
  (`PC225287`) is the sharpest of the four. At 1/4 s that is most likely movement, not the route.
- **The detour costs 0.12 to 0.14 s.** With the mix (0.49 s in test 80) a shot with grain would take about 0.6 s longer, plus loading.
- The heap was as expected: JPEG in blocks 0 to 2, picture from block 3 (0xAACA5EE0), empty at the report.

Run B, a burst of 7 (Large Fine, ISO 200, 1/4 s; frames from 12:01:07 to 12:01:11): passed, no freeze, all seven pictures whole (48 px block
means within 5 of 255 of the first, colour within 1.4).

| Frame | Route | JPEG at block | Blocks in use | Time |
|---|---|---|---|---|
| 1 | stock | 0 | 0-2 | 0.34 s (two calls) |
| 2 | memory | 3 | 0-5 | 0.32 s |
| 3 | stock | 0 | 0-5 | 0.17 s |
| 4 | **no room**, so stock | 6 | 0-8 | 0.17 s |
| 5 | stock | 0 | 0-2, 6-8 | 0.17 s |
| 6 | memory | 3 | 0-5 | 0.33 s |
| 7 | stock | 0 | 0-5 | 0.17 s |

- **Frame 4 is the hang that waiting would have caused:** its own JPEG buffer sat in blocks 6 to 8, so 10 blocks in a row could not
  come free before it was done. Not waiting is right.
- After the first frame a burst encodes in one call (mode 0, the quality of the frame before), so the detour costs 0.15 s.
- The raw frames were in pool buffers 1 to 7, 0xA0AE1EE0 to 0xA7EA53E0: a burst does use Grainy Film's working area.
- Only every second frame asked for memory here. With grain on every frame, more would find no room.

## The camera's grain texture on colour stills (test 82, Dec 22, no flash): run A passed

`flashtest/ep2/82-grainmix` (`plugin/grainmix` at `f75d1d1`, plugin `8d743d32`). Eight single Large Fine shots at ISO 200, 1/15 s: a room
(f/3.5) and a plant at a window (f/7.1), each stock, then weight 0x20, 0x40, 0x80. No failed step, no freeze, heap empty after each scene.

| | Develop | Load | Widen | Mix | Encode | In all |
|---|---|---|---|---|---|---|
| Stock (2 shots) | | | | | 0.33 to 0.34 s | 0.33 to 0.34 s |
| With grain (6 shots) | 0.16 to 0.17 s | 0.01 to 0.02 s | 0.37 to 0.38 s | 0.78 to 0.80 s | 0.33 to 0.37 s | 1.66 to 1.72 s |

- **The mix is exact:** picture + (texture x weight >> 8), all 192 logged bytes; colour bytes unchanged. Replaying the plugin's random
  sequence on the PC gives the same texture address and all 48 logged samples in the six shots, so the whole grain field is known.
- **The grain is in every part of the JPEGs:** 0.93 to 1.0 of the computed grain is left up to brightness 220, 0.75 to 0.89 at 220 to 240,
  none in clipped white (18% of the plant scene), where a sum cannot go higher.
- **Colour:** median Cb and Cr within 0.04 of the stock shot. Brightness goes up by about 3, 6 and 13, the texture's mean.
- **No seams and no visible repeat:** steps at the pass edges are no larger than between any other rows; the largest repeat is
  5 to 9% of the grain. No extra 8-pixel JPEG block edges at any strength.
- **Compression** (the camera's own rate control, two calls as always):

| Scene | | Stock | 0x20 | 0x40 | 0x80 |
|---|---|---|---|---|---|
| Room | quality number | 9 | 12 | 22 | 62 |
| | JPEG | 5.35 MB | 5.55 MB | 5.16 MB | 4.15 MB |
| Plant | quality number | 8 | 9 | 12 | 22 |
| | JPEG | 3.70 MB | 4.93 MB | 5.38 MB | 5.29 MB |

  At 0x80 in the room the camera compresses more than its budget (about 6.1 MB) asks for. With the computed grain taken off, the
  fine brightness difference from the stock shot is 7.4 there, against 3.3 at 0x20 and 3.9 at 0x40 (plant: 2.7, 2.9, 3.6). This
  includes the two shots' own noise.
- The JPEG sizes are the log's; the files are 0.5 to 0.6 MB larger.
- Not covered: a film look with the grain, higher ISO, other sizes, bursts (run B).

**Super Fine** (the author, same day): four more shots of the plant (focused elsewhere, same exposure), after switching on again.
All three grain shots took the grain route, no failed step.

| | Stock | 0x20 | 0x40 | 0x80 |
|---|---|---|---|---|
| Quality number | 2 | 3 | 4 | 4 |
| JPEG | 5.37 MB | 6.28 MB | 7.22 MB | 8.75 MB |
| Fine brightness difference left (Large Fine) | | 2.2 (2.7) | 2.2 (2.9) | 2.3 (3.6) |
| Time | 0.33 s | 1.69 s | 1.74 s | 1.72 s |

- **At 0x80 the camera hardly compresses harder** (4 against 22 at Large Fine), and the difference left does not grow with the grain.
  The files are 5.9 to 9.2 MB. The room, where Large Fine did worst, was not shot in Super Fine.
- The JPEG buffer takes blocks 0 to 3 (0 to 2 at Large Fine) and the picture starts at block 4, so 14 of 16 blocks are in use: a burst has
  less room still.
- The random sequence starts over at power-on, as known: these shots have the same grain as the first scene.

## Strong grain with a curve after it (test 83, Dec 22, no flash): run A passed

`flashtest/ep2/83-graincurve` (`plugin/grainmix` at `53e59e1`, plugin `5c9b7969`). Six single Super Fine shots at ISO 200: the room (f/7.1,
1/5 s) and the plant (f/8, 1/25 s), each stock, 0x80, 0x80 with the curve. No failed step, no freeze, heap empty after each scene.

| Mean brightness where the stock shot is | 0-6 | 6-15 | 15-30 | 30-60 | 60-120 | 120-200 |
|---|---|---|---|---|---|---|
| Room, stock | 4.7 | 10.8 | 22.0 | 44.3 | 88.9 | 153.7 |
| Room, 0x80 | 17.4 | 23.4 | 34.6 | 56.9 | 101.6 | 166.5 |
| Room, 0x80 with the curve | 6.6 | 11.0 | 21.8 | 44.3 | 89.1 | 154.4 |
| Plant, stock | | | 24.0 | 49.1 | 71.7 | 166.0 |
| Plant, 0x80 with the curve | | | 23.6 | 48.7 | 71.3 | 166.9 |

- **The curve is ours and acts on brightness only:** all 32 logged brightness samples are within 0.5 of the table / 4, all 32 colour bytes unchanged.
- **Colours:** median Cb and Cr within 0.22 of the stock shot in every group from grey to saturated; saturation within 1% where there is
  colour to measure.
- **No lines:** steps at the band edges (rms 0.05 to 0.06 of 255) are no larger than between other rows.
- **Compression in Super Fine:** quality number 14 in the room (62 in Large Fine, test 82), 9 at the plant; files 8.3 to 8.7 MB. The
  curve makes no difference to it.

| | Develop | Load | Widen | Mix | Curve | Encode | In all |
|---|---|---|---|---|---|---|---|
| Stock (2) | | | | | | 0.33 to 0.36 s | 0.33 to 0.36 s |
| 0x80 (2) | 0.16 to 0.17 s | 0.02 to 0.04 s | 0.35 to 0.58 s | 0.77 to 0.81 s | | 0.40 s | 1.70 to 2.00 s |
| 0x80 with the curve (2) | 0.16 to 0.17 s | 0.02 to 0.03 s | 0.36 to 0.60 s | 0.78 to 0.82 s | 0.38 to 0.42 s | 0.40 s | 2.18 to 2.37 s |

- Loading and widening were slower in the first scene; why is not known.
- Not covered: a film look with the grain, higher ISO, other sizes, bursts (run B).

## Strong grain, faster (test 84, Dec 22, no flash): run A passed, the 16-bit trial failed

`flashtest/ep2/84-grainfast` (`plugin/grainmix` at `505241d`, plugin `4656a7a0`). Six single Super Fine shots at ISO 200, 1/4 s: the room
(f/8) and the plant at the window (f/10), each stock, 0x80 with the curve, and the same mixed as 16-bit pixels (the trial). No failed step,
no freeze, heap empty after each scene.

| | Develop | Load | Widen | Mix | Curve | Encode | In all |
|---|---|---|---|---|---|---|---|
| Stock (2) | | | | | | 0.34 s | 0.34 s |
| Test 83 (2) | 0.16 to 0.17 s | 0.02 to 0.03 s | 0.36 to 0.60 s | 0.78 to 0.82 s | 0.38 to 0.42 s | 0.40 s | 2.18 to 2.37 s |
| Faster (2) | 0.16 s | 0.03 s | 0.16 s | 0.62 to 0.63 s | 0.15 to 0.16 s | 0.40 to 0.41 s | **1.52 to 1.54 s** |
| 16-bit trial (2) | 0.16 to 0.17 s | 0.03 s | 0.15 to 0.16 s | 0.40 s | 0.15 s | 0.39 to 0.41 s | 1.30 to 1.31 s |

- **The faster shots are as good as test 83's:** the logged mixes are exact (16 of 16 words each), brightness where the stock shot is 6 to 200 is
  within 1.7 of it (6-15: 11.3 -> 11.4), median Cb and Cr within 0.25 where there is colour, except the plant's palest group (Cr -0.66).
- **No lines:** steps at the pass edges (every 72 rows for the mix, 144 for the curve) are about as large as between other rows.
- **The gain is from holding the image semaphore** (mix and curve), and from half the strip and a cached read (widening).
- **The trial turns white black:** where brightness plus grain passes 255 it wraps round (99% of those pixels came out dark; the whole window). It also
  keeps only 64 brightness levels. The room, with nothing that bright, looks right. Not worth 0.23 s: dropped.
- Compression: quality number 14 in the room, 9 at the plant, as in test 83.
- Not covered: a film look with the grain, higher ISO, other sizes, bursts (run B not taken).

## The grain texture in the film-look plugin (test 85, Dec 22, no flash): run A passed

`flashtest/ep2/85-filmgrain` (`plugin/filmlook` at `d030ded`, plugin `24df26f5`). 15 JPEGs of the room, no freeze, no failed step. Every still took
the route it should (texture for each grain shot; off for GRAIN OFF and for the look OFF; the noise filter grain at ISO 3200), and
every photo has its own look and grain in EXIF, none left over. Run B (RAW) was not run.

| | Setting | Quality number | JPEG | Time |
|---|---|---|---|---|
| Portra | OFF / LOW / STANDARD / HIGH | 3 / 4 / 4 / 13 | 5.5 / 7.4 / 8.8 / 7.8 MB | 0.36 / 1.54 / 1.57 / 1.60 s |
| Velvia | OFF / HIGH | 3 / 10 | 6.3 / 8.0 MB | 0.38 / 1.68 s |
| CineStill 800T | OFF / HIGH | 3 / 13 | 5.1 / 7.9 MB | 0.37 / 1.61 s |
| Tri-X | OFF / HIGH | 2 / 4 | 4.9 / 8.8 MB | 0.36 / 1.57 s |
| Portra, Large Fine | OFF / HIGH | 8 / 60 | 4.8 / 4.2 MB | 0.36 / 1.51 s |
| Portra, ISO 1600 | HIGH | 12 | 8.0 MB | 1.46 s |
| Portra, ISO 3200 | HIGH (old grain) | 4 | 7.9 MB | 0.53 s |

- **The grain is the one the PC works out from the logged seed,** at the row's weight: measured 0.122, 0.250 and 0.48 to 0.51 for 0.125, 0.25 and 0.5; each
  photo has another grain. No lines at the pass edges.
- **Colours:** Super Fine median Cb and Cr within 0.5 of the photo without grain, for all four looks, toning (Velvia) and Highlight / Shadow (CineStill)
  included. Tri-X stays neutral. Brightness 6 to 200 within 1.4.
- **Bright areas get brighter at HIGH:** where the photo without grain is 200 to 240: Portra 221 -> 230 (LOW 223, STANDARD 226), Velvia 223 -> 231,
  CineStill 210 -> 216, Tri-X 222 -> 231. Pixels at 254 and up: Portra 0 -> 2.7%, Tri-X 0.3 -> 18%. The brighter mean is our curve's way back
  to white, as worked out (the PC predicts the photos' mean within 1), not a fault of the camera; the near-white pixels are mostly grain cut off at 255 in the mix. Tests 83 and 84 had too little in that range to show it.
- **Large Fine at HIGH** compresses as in test 82: the error in fine detail is 6.1 against 2.3 to 3.3 for the colour looks in Super Fine.

## Grain that lifts bright areas less, and RAW (test 86, Dec 22, no flash): passed

`flashtest/ep2/86-filmgrain2` (`plugin/filmlook` at `9922ebc`, plugin `38560f35`). The room at ISO 200, 1/4 s, f/5, Super Fine. No freeze, no failed
step, every photo named right in EXIF, none left over.

| Brightness without grain | 6-15 | 15-30 | 30-60 | 60-120 | 120-200 | 200-240 | Pixels at 254 and up |
|---|---|---|---|---|---|---|---|
| Portra, OFF -> HIGH | 12.1 -> 12.0 | 22.9 -> 22.3 | 43.1 -> 42.5 | 89.7 -> 89.2 | 169.7 -> 169.7 | 221.2 -> 226.1 | 0 -> 2.6% |
| Tri-X, OFF -> HIGH | 10.5 -> 10.7 | 22.0 -> 21.4 | 45.7 -> 44.9 | 87.9 -> 87.0 | 158.9 -> 158.4 | 222.6 -> 226.7 | 0.3 -> 17.6% |

- **As worked out on the PC,** within 1 in every group. The lift of bright areas is 4 to 5 (8 to 9 in test 85). The near-white pixels are as many as
  before, as expected: grain cut off at 255 in the mix. Colours unchanged (median Cb and Cr within 0.02), no lines at the pass edges. 1.54 to 1.55 s a photo.
- **RAW + JPEG: no texture.** The RAW's preview (3200 x 2400) comes first and is another size; when the full JPEG is made 13 of the 16 memory blocks are in use
  ("no room"). Both got the noise filter grain. At ISO 200 that hardly shows: fine detail on the wall 4.2, 3.6 without grain, 13.8 with the texture.
- **RAW Data Edit: texture.** The dialog's pick (Velvia) with grain HIGH, 1.21 s; the grain is the one of the logged seed.

## The grain texture for RAW + JPEG (test 87, Dec 22, no flash): passed

`flashtest/ep2/87-rawgrain` (`plugin/filmlook` at `7650aa6`, plugin `6fdd3f54`). The room, ISO 200, 1/4 s, f/5, RAW + Super Fine, Portra, grain HIGH: one
photo, then four with the shutter 1 to 2 s apart (EXIF times). No freeze, no failed step.

- **All five JPEGs got the texture,** each the grain of its own logged seed: correlation 0.955 to 0.960, at least 0.90 in every 72-row band, 0.00 with the
  other photos' grain.
- **All five RAWs are whole,** as far as the PC can tell (sensor data decoded with rawpy, not the preview). Each matches its own JPEG over the frame as closely
  as the RAW of test 86 (no borrowed frames) matches its own; the largest difference between 32 px blocks is 33 to 35, there 30, at the same kind of edge. No row
  or band with odd noise. No two RAWs share data (2.4 to 3.1% equal pixels, at most 4.6% in any 24-row band). The camera was not turned between the
  shots, so the comparison with the JPEG alone would not show a band of a neighbouring photo; the equal pixels check covers that for the saved five.
- **Frames:** the photo's own frame was 0, 0, 3, 0, 1; the two borrowed ones were given back each time. During the second photo's grain the camera took frame 3
  for the next shot, next to the borrowed 1 and 2, so its allocator respects the marks. For that next photo the camera itself held three frames (map `0b`),
  exactly the guard's limit, and frames 4 and 5 were borrowed. With one more in use the photo gets the old grain: expected in a sequence.
- **Time:** 1.30 to 1.61 s per photo, against 0.37 s with the old grain for RAW + JPEG in test 86.
- **Run B passed** (one photo and PLAYBACK at once; a sequence of five, turning the camera; one Super Fine without RAW). No freeze, no failed step.

| Photo | Frames in use | Grain |
|---|---|---|
| single, then playback | `01` | texture, 1.65 s |
| sequence 1 | `ff` (all eight) | old: no room |
| sequence 2 | `1e` (four) | old: no room |
| sequence 3, 4, 5 | `1c`, `18`, `10` | texture, 1.68, 1.44, 1.44 s |
| Super Fine without RAW | not asked, the heap had room | texture, 1.62 s |

  - The guard works: the sequence takes all eight frames, and the plugin borrows only once three or fewer are in use. A sequence so mixes two kinds of grain.
  - All six RAWs are whole by the same checks, now with different views in the sequence (at most 1.9% equal pixels in any 24-row band of any two). The texture
    is each photo's own seed (correlation 0.95 to 0.98).
  - No frame is lost: after the pause only the next photo's own frame was marked (`01`).
  - Not tried: a sequence started while a single photo's grain is still being made (two of the eight frames are then borrowed).

## The flash of the grain texture (test 88, Dec 22): passed, flashed

`flashtest/ep2/88-grain-flash` (image `7b160bbd`, plugin `6fdd3f54`, the one of test 87). Part A: sequential shooting, one photo, then a held sequence; done
twice (the second time with two or three single photos before it). 14 RAW + JPEG photos, no freeze, no failed step.

- **All 14 RAWs whole,** by test 87's checks (no two share data: at most 3.3% equal pixels in any 24-row band). All ten texture JPEGs have their own seed's grain
  (correlation 0.94 to 0.98). The first two photos of each sequence got the old grain (`ff` and `3c`), the other three the texture, as in test 87.
- **The overlap it was made for did not happen.** Every single photo's grain was finished, its frames given back (`now 01`), before the sequence took any. The
  sequences began about 3 s after the photo before them by EXIF, though the finger waited 1 to 2 s; whether the camera holds the shutter back in sequential
  shooting while a photo is processed, and whether it does so without the plugin too, is not known.
- **From the code** (static): `FUN_6f408549` reserves the frames of a sequence one at a time through the allocator that skips marked frames, and stops asking when it
  gets none. So with two borrowed it would reserve six, not write into ours. In test 87 a single shot did take a frame during the grain, and went round them.

**Part B, the flash, passed.** Portra, RAW + Super Fine, single shots; the log is on. Nothing odd seen (Fn panel, look tag, ISO menu, movie). No failed step.

| Photo | Grain | Fine detail | Strength found (meant) | Correlation with its seed's grain |
|---|---|---|---|---|
| ISO 200, OFF | none | 2.9 | | |
| LOW | texture | 3.9 | 0.122 (0.125) | 0.66 |
| STANDARD | texture | 6.1 | 0.248 (0.25) | 0.88 |
| HIGH | texture | 11.3 | 0.502 (0.5) | 0.96 |
| ISO 3200, HIGH | old, as meant | 13.1 | | |
| after switching off and on, HIGH | texture | 11.0 | 0.500 (0.5) | 0.97 |

- **All six RAWs whole** by the same checks. Two RAW Data Edits of the ISO 3200 photo got the old grain, as they should: Cinestill, and Portra, whose JPEG
  has the size of the photo's own.
- **Bug found: a wrong grain name in EXIF.** The LOW JPEG says `Grain Med`, the STANDARD one `Grain High`; their RAWs say Low and Med, and the pictures are right.
  `fl_note_still` takes the settings at the still's last pass (mode 4), which the camera runs after the JPEG pass. With the texture that is 1.5 s later, and the
  grain had been changed on the panel in between. Strength and look can go wrong the same way.

## Looks made in the look editor (test 89, Dec 23, no flash): passed

`flashtest/ep2/89-editor-looks`, image `7b160bbd` (test 88) as it was. Eight looks saved with the editor page (`oly-film` 7e9bb71) and
put in the slots by its picker (`FILMFX.CFG` and `FILMFX.LKS`, as written). One RAW developed with each in RAW Data Edit, against the
model from its look-OFF JPEG (`looklab check --card`), Oklab x100 over 44,000 block means. A dim room, ISO 200, grain off, nothing clipped:

| Look | Sliders | Error mean (p90) | Look against stock |
|---|---|---|---|
| ED WARM | Temp +60 | 0.26 (0.37) | 1.00 |
| ED COOL | Temp -60, Sharpness -2 | 0.17 (0.28) | 0.91 |
| ED TINT | Tint +40, Sharpness +2 | 0.14 (0.23) | 0.63 |
| ED WIDE | Temp +200 | 0.37 (0.49) | 2.63 |
| ED TONE | Highlights -2, Shadows +3 | 0.11 (0.19) | 3.13 |
| ED GRAD | Color Grading | 0.20 (0.32) | 1.27 |
| ED MONO | B&W Mix, toned shadows, Contrast +1 | 0.21 (0.33) | 2.28 |
| ED MIX | from Kodak Gold, a bit of all, Saturation +1 | 0.17 (0.27) | 1.95 |

- **The editor's preview is right**, Temp and Tint included, and its files are taken as they are: all eight names in the EXIF.
- **Sharpness works:** fine detail (spread of the pixel Laplacian) 0.94 at -2, 1.29 at the camera's own, 1.59 at +2.
- **No steps:** no empty brightness level in any channel of any look, Temp +200 included.
- **Live shots** (separate photos, the camera moved about 4 pixels between them): ED WARM 0.39, ED COOL 0.44, ED WIDE 0.46, ED TONE 0.69.
- The author: nothing odd in live view or on the camera.
- Not covered: strong colours and bright highlights (the scene has few), Camera Saturation -2, -1 and +2 from the editor.

## The picked look on RAW Data Edit's photo (test 90, Dec 23): passed from the card

`flashtest/ep2/90-raw-preview`, the plugin from the card, nothing flashed. Questions: does the photo behind the dialog change to the
pick, in what time, with the colours Execute gives; does the photo come back after MENU; do Execute, its grain and the EXIF names
work as before.

**Run 1 (plugin `8be8491b`): the photo did not change** (the author). The log ends just before the dialog, because it is written only 15 s after
the dialog has gone, so it does not say why. Found in the code, either enough to stop it for every photo, but not proven to be what did:

- The "zoomed" check took IMG_CTRL +0x48/+0x4A for the photo's size. `FUN_6f5811e0` puts the source buffer's row length and rows there.
- A pass with a rotation flag was refused. The flag follows property 0x9451, the display's. Playback turns upright photos in a pass
  of its own (`FUN_6f580bef`) and then uses `image_convert`, as the preview does.

**Run 2 (plugin `04f4e449`): works.** The author: DEVELOPING shows, then the look. From the log, several
picks in each of two dialogs, no failed step:

- **Rotation was the blocker:** the camera's own pass has flags 0x18000, so run 1 refused every photo.
- The photo is at 0 0, 960 x 240 (wide pixels; the develop is 960 x 720), frame 0xAE9FBC00, mode 22.
- Load 0.73 s, once per dialog; then 0.25 s develop and 0.04 s convert a pick. The first look comes about 1 s after the press.
- 7552 of the stack's 8192 bytes were never used. One raw frame in use, ours.
- After MENU ours was not put back: the frame on screen was no longer the one we drew in, or the camera had drawn it again.

**Run 3 (the same plugin): passed.** Six dialogs with a preview, no failed step, about 11.5 minutes without a freeze.

- **Fast presses:** a pick that changed during the load or a develop was never shown; the last one was.
- **Execute after a preview,** four times. The names are right: Velvia, Tri-X (twice, byte for byte the same JPEG), Portra with Grain High; a shot
  taken straight after has the shooting look, Kodak Gold.
- **The developed colours are the looks':** against the look-OFF JPEG (`looklab check`) Velvia 0.17, Tri-X 0.08.
- **Grain HIGH after a preview** found room in the heap (texture, 1.2 s).
- OK reached the camera 0.04 s after our memory was back, with the photo put back first. Cancel puts the photo back too.
- Leaving with the shutter button and from another INFO view: no trouble in the log. All seven ORFs decode, with no empty rows.
- **Upright photo:** the name only (NO RATIO), as meant. Its place is 540 x 240 at 210 0, already turned.
- Not covered: an OK that came during a load or develop (the one meant for it came 0.1 s after the develop; simulator only), and the preview's colours
  measured against the JPEG's (nobody photographed the screen).

Changed for run 2: both checks gone; with the log on, the dialog shows the preview's step or the reason; the log is written 2 s after
a dialog left without OK.

## The preview and the EXIF name fix (test 91, Dec 23): passed and flashed

`flashtest/ep2/91-raw-preview-flash`, plugin `3d538f8c`, image `9336c975`. Part A from the card: settings changed on the panel straight after the shot.

| Photo | Developed with | Changed while the picture was still being made | Name (JPEG and ORF) |
|---|---|---|---|
| PC235423 | Portra 400, HIGH | grain to LOW and OFF, 0.1 to 0.7 s before its end | Portra 400, High |
| PC235424 | Velvia, HIGH | look to CineStill, 0.4 s before its end | Velvia 50, High |
| PC235426 | Kodak Gold, STANDARD | nothing | Kodak Gold, Med |

- **The fix works:** the names are the pictures'. Test 88's plugin would have named the first two wrong. The grain and the colours in the JPEGs fit the names.
- In PC235422 and PC235425 (grain OFF, so no texture) the change came after the picture was done: right, but no proof.
- RAW Data Edit of PC235425 with Velvia, after a preview: named Velvia 50, Grain Med. All five ORFs decode, no empty rows; no failed step.

**Part B, the flash, passed.** The flashed image starts with the plugin of part A (38,380 bytes in the log); no failed step.

- **OK while the preview is being made** (step B5): two steps on right after the load, OK before any preview was shown. The log has no convert, our memory
  given back, then OK passed on and Execute 2 s later: PC235430, named Tri-X, black and white, as picked.
- Execute after a preview: Velvia 50, Grain High (PC235429). The texture is in all four JPEGs, also in the shot after switching off and on.
- MENU from a preview, a movie, and Fn's panel: no trouble in the log. Both ORFs decode, no empty rows.
- Not reported: the dialog without the log's words, with the author's own settings.

## The preview for upright photos (test 92, Dec 23): passed from the card

`flashtest/ep2/92-upright-preview`, from the card, nothing flashed.

**Run 1 (plugin `0da77c65`):** the author: L (shutter button up, EXIF orientation 8) works, R (orientation 6) does not. In the log:

- L: turned 8, at 210 0, 540 x 240; load 0.85 s, develop and turn 0.29 to 0.32 s, convert 0.04 to 0.06 s. Twice, with no failed step. Landscape as before.
- R: turned 6 was seen, but the preview stopped with NO CARD in the dialog's first moment, and stayed off for that dialog.
- **Cause, not R's direction:** `preview.c` refused while the camera's stop flag (0x60472FC8) was set. Changing photos sets it (`FUN_6f578f5e`), and only the camera's
  next load clears it, as its first step (`FUN_6f5815a4`). With no load after, it stays set. It can happen with any photo, also with the flashed test 91.
- No Execute and no upside-down photo in this run.

**Run 2 (plugin `8f6eb1e8`): passed.** The flag is cleared before the load, as the camera does, after half a second. The author: nothing odd on screen.

- **R works** (turned 6), L and landscape too; no failed step in six dialogs. Develop and turn 0.29 to 0.33 s, landscape 0.26 s.
- **The leftover flag came up once,** in L's dialog opened right after leafing: cleared after 0.5 s, then the preview came as usual.
- Execute of R with Velvia: PC235440 is named Velvia 50 and has R's orientation (6).
- The log lost 52 lines at 67 to 72 s: it holds 512 and is not written while a dialog is up. No effect on the preview.
- Not covered: an upside-down photo.

## Flash of the upright preview (test 93, Dec 23): passed

`flashtest/ep2/93-upright-flash`, image `fc3c36f8`, plugin `8f6eb1e8` (test 92's; the log shows its 39,148 bytes). No failed step.

- Upright photo, turned 6: preview, then Execute with Velvia, Grain High (PC235443, orientation 6). Landscape: the leftover stop flag came up again in the
  dialog opened right after leafing, was cleared, and the preview and Execute (PC235444, Tri-X) followed.
- The grain texture is in all four JPEGs, both ORFs decode with no empty rows, and the names are right.
- The log has one start after the flash: no switching off and on with a photo after it, as the steps asked. The movie is not reported.

## Looks by picture mode (test 94, Dec 26): the rows were not drawn

`flashtest/ep2/94-looks-by-mode`, plugin `27cc8006`, from the card without the log, nothing flashed. The author: the pages of Vivid, Natural, Muted and Portrait still
show three rows, but up and down go through five. Nothing else reported.

- **Cause:** the camera draws a page from a list of its own ([21](21-looks-by-picture-mode.md), The pages), which the plugin did not know of. The simulator test covered the cursor
  and the values, not the drawing; it now runs the camera's drawing function too, and failed the same way before the fix. Next: test 95.

## Looks by picture mode, drawn (test 95, Dec 26): passed from the card

`flashtest/ep2/95-five-rows`, plugin `f9bfef16`, no `FILMFX.CFG` and no log, nothing flashed. The author: all steps passed. That is the five rows on the four pages, the
list of 26 on six pages, other pages unchanged, leaving a page by OK, MENU and half-press, Fn, power-off and RAW Data Edit.

The photos agree. The picture mode is the one in the camera's own EXIF:

| Photo | Picture mode | Name in the EXIF | Seen |
|---|---|---|---|
| PC265452 | Vivid | Tri-X 400, Grain Off | black and white |
| PC265453 | Natural | none (OFF) | natural |
| PC265454 | Muted | Aerochrome, Grain Off | the red ball is yellow |
| PC265455 | Portrait | Teal Orange, Grain Off | orange ball |
| PC265456 | i-Enhance | none | no look |
| PC265457 | Natural, Grainy Film | none | the art filter alone |
| PC265459, 60 | Natural (RAW Data Edit) | none | no look |
| PC265461 | Muted (RAW Data Edit) | Portra 400, Grain Med | the look |
| PC265462 | Vivid (RAW Data Edit) | Velvia 50, Grain Off | the look |

- So setting 175's numbers and the work block's agree for the four modes: the look in the picture is the one its mode has in the name.
- PC265447 to 50 are from before this plugin was built (test 94's).
- Not covered: RESET, Myset, a change of look file, the work block's numbers in the log, and a picture compared with test 93's plugin.

## Flash of the looks by picture mode (test 96, Dec 26): passed

`flashtest/ep2/96-looks-by-mode-flash`, image `4785478e`, plugin `f9bfef16` (test 95's). No log. The author reported no fault.

- **The same look before and after:** the RAW of PC265463 developed with Portra 400 by the old plugin in Natural (PC265464, strength 100%) and by the new one in Vivid (PC265472).
  The mean difference is 0.002 of 255 and the largest 7; 0.01% of the values differ by more than 2. 99.8% of the pixels are identical; the rest lie in patches in the lower half (cause not looked into). So the picture does not depend on which picture mode has the look. The old plugin's development
  was identical with its own JPEG from the shot.
- **Each mode has its own:** Vivid Velvia 50, Natural none, Muted Portra 400 with Grain Med, Portrait Reggie Portra with Grain Med, then High. The names and the pictures agree.
- **Grain** is in the JPEGs: fine noise 5.5 with Med and 10.9 with High (same mode and look, ISO 500), and High again after the movie (PC265471, 10.9).
- **The author's own card files:** a `FILMFX.CFG` with eight looks, one of them a look of their own (Airy Blue), works.
- Not reported: RESET, and Velvia before and after. A Myset recall was not in the test.
