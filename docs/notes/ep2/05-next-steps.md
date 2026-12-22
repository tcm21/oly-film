# Next steps (open items only)

Status of each camera: [the notes index](../README.md). Results of each camera test: [04-camera-tests.md](04-camera-tests.md).
How each feature works: [15](15-in-camera-editor.md), [16](16-card-looks.md), [17](17-look-tag.md) and [oly-film/README.md](../../../README.md).
Only what is still open is listed here.

## 1. Looks on RAW files already taken

[15](15-in-camera-editor.md). LEFT and RIGHT on RAW Data Edit's Execute / Cancel dialog pick the look (the author's
choice, Dec 18; stock LEFT goes back there, taken anyway). The choices include CURRENT, the default: the stock develop
with the current settings (Dec 19). UI: layout A in 15, not final.

Built (Dec 19); on the camera (test 54) the picker and the develop work.

- Camera test 55 passed from the card (Dec 19): no text left after MENU.
- Flashed with test 56.
- **To do later (the author, test 62):** rarely, after MENU from the RAW Data Edit dialog, a thin part of the pick's
  text stays on the menu until another menu is shown. The erase (`osdtext_column_erase`, test 55) keeps any column
  the camera has drawn into; whether that is the cause is not checked.
- **Preview on the dialog (asked by the author, Dec 19):** the photo should change to the picked look while choosing.
  Not looked into (15).
- Layout A is for the author to judge on the camera.
- `osdtext_raw_dialog`, the pixel test that failed (test 48), is still used by the plugin (`osdname.c`, with `osdtext_raw_title`) and by rawprobe.

## 1a. The look in EXIF

[18](18-look-in-exif.md). Flashed, camera test 50 passed (Dec 19). Still open, later: the RAW dialog opening on the
shot's look (needs the photo's text read back from RAM).

## 2. In-camera editor

- Not decided: more panel rows (saturation, contrast, sharpness).
- Live Control and the Super Control Panel: not done. The panel's grid has no spare cell; Live Control needs its choice
  drawing decoded. Do it after the menu rows, if still wanted.

## 3. Strength and warmth

Explained in [oly-film/README.md](../../../README.md) (Warmth) and [12-phase2](12-phase2-film-simulation.md). Checked on the
camera and by static trace on Dec 21 ([04](04-camera-tests.md): strength and warmth session, saturation steps). Done:

- **Strength steps** are steady and near linear; the 20% and 10% steps are within 0.6% of OFF.
- **RAW Data Edit with the shift** works: the same R/G and B/G as a live shot within about 0.5%.
- **The maker note** shows the unscaled gains (424 / 356 / 256 / 258 in every photo); nothing reads them back.
- **The ten warmed looks** were shot in a room scene and the author judged them all fine.
- **`looklab fit`** gives a warmth back from an `.xmp` as well as a `.cube` (Portra 400 `[20, -40]`: R +19 B -40 and R +20 B -40).
- **Saturation**: the camera reads local+0x21 (the field `filmlook` replaces) in `FUN_6f1ffa4c` (Cb) and `FUN_6f1ffa85` (Cr),
  inside both builders `filmlook` wraps. Card looks with saturation -2 to +2 give chroma x0.81, 0.90, 1.0, 1.09, 1.21 (`SATURATION`
  in `looklab/camera.py` has all five since e15273a).
- **The matrix normaliser** (`FUN_6f1ff5c5`) sets each diagonal to 0x80 minus the off-diagonals, so rows always sum to 1.0
  through IMG_PARAM. Rows that do not are only possible by a write into the curve block after the build; not wanted.

Still open:

- The other two callers of the gain code (`FUN_6f1fed89`, sites 6F1FEB14 in `FUN_6f1fea0d` and 6F1FCF58) are traced to the call
  sites only (`research/ep2/ghidra/out/wb_calls2.txt`, `wb_calls3.txt`). `FUN_6f1fea0d` runs from `FUN_6f1fcc87` on another block
  (0x603F6ECC); 6F1FCF58 is in code Ghidra has no function for. Not needed so far, since JPEG, live view and RAW Data Edit
  all match the model.
- A Lightroom edit made outside this project has not been fitted: a colour shift may come back as warmth or as the matrix.
- A scene with sky, sea or foliage is untried for the warmed looks.
- Live view with a saturation other than 0 was not reported (the saturation steps test).
- The editor's warmth sliders and its preview of saturation -2, -1 and +2 have not been compared with a camera photo
  (section 5).

## 4. Grain

Explained in [oly-film/README.md](../../../README.md) and the grain tests in [04](04-camera-tests.md). The CPU grain
route is too slow (6 to 10 s a shot against a 3 s target) and stays a diagnostic. The shipped route is the noise filter
stage.

Card test 72 (Dec 22, [04](04-camera-tests.md)) covered every Noise Filter setting, Super Fine with `graincap=off` and
Velvia at 3200: all passed. Open:

- The ISO cap stays as it is (the author, Dec 22; do not propose it again unasked). It follows neither the quality mode
  nor the look: Super Fine is clean uncapped, Large Fine Velvia at the capped 2/3 is at quantizer 10 (from the grain),
  Portra uncapped at 9, no blocks seen. `filmlook.graincap=off` lifts it, for Super Fine.
- NF High keeps some filtering at full grain. Not traced.
- Some shots felt slower (not identified). Untimed; to check, time Super Fine grain OFF against HIGH with a stopwatch.

## 5. Look editor, conversions and card looks

Explained in [14-lut-editor](../common/14-lut-editor.md), [16-card-looks](16-card-looks.md) and
[oly-film/README.md](../../../README.md). Open:

- Looks made in the editor, and its slot picker (`FILMFX.CFG` and `FILMFX.LKS`), have not been on the camera.
- The editor's warmth sliders have not been checked against a camera photo.
- The XZ-1 Natural look is a card file only and not in `looks/index.json`. To ship it flashed: add it to
  `looks/index.json`, rebuild, and run a camera test.
- The camera's 6-colour saturation and hue stage ([14](../common/14-lut-editor.md)) is traced statically only (Dec 16) and
  not tested; a card test of it was declined (Dec 17) as too much work
  for the gain (the author, confirmed Dec 21; do not propose it again unasked). Not the same as the single saturation step (local+0x21, read
  point traced Dec 21 in section 3), which passed a card test on Dec 21 ([04](04-camera-tests.md), saturation steps).
- A real film cube has not been fitted (fitting was tried only on exported cubes).
- Highlight, Shadow and toning in a card look (`FILMFX.LKS`, optional fields 8 and 9) passed camera test 64 (Dec 20),
  flashed and from the card ([04](04-camera-tests.md)). Not yet checked on the camera: a look saved from the editor
  with a curve or toning, and the Tone and Plain looks against a stock pair.
- `looklab fit` (cube to look) finds warmth, Highlight and Shadow and toning as well as the matrix, contrast and
  saturation (Dec 20, host only; the 25 looks come back from their cubes, [14](../common/14-lut-editor.md), step 4).
- `cardlooks/AiryBlue.json` (Dec 21): a card look fitted by eye and measurement to an Instagram photo (airy, cool, milky
  blacks; target cube built in `out/fit_airy.py`, error 3.15 against 7.22 for no change, greys 2.15). Host only, not on
  the camera; blacks cannot be lifted by the camera's controls, so they stay darker than the reference. Needs a card
  test (`looklab card`) and a judgement on real scenes (sky, sea, foliage).
- Fitted maps and Color Chrome are stored but not applied. The maps' `y` curve could go into the tone curve;
  their `r`, `g`, `b` curves and Color Chrome need the three per-channel tables.
  [19](19-toning.md): toning is built and passed card test 58 (Dec 20): it matches the preview and comes before the
  tone curve. Flashed (test 62); the look pick was missing once on RAW Data Edit in that test (a low battery icon covered a point the dialog check read; fixed, test 61 passed).

## 6. Gaps in the simulator tests

Most useful first. Explained in the test files under `tests/`.

- Start failures: a hook or task start failing in `plugin_main` and `panel_start`, and the others being undone.
  The mocked `OlyTaskCreate` always succeeds, and no test makes an install fail.
- Card settings: nothing reads the shipped `card/FILMFX.CFG` and `card/everyday/FILMFX.CFG` against the option names
  and look ids (both files are right, checked by hand Dec 22; the look editor replaces a wrong name without a word, so
  its test would not notice). No test of a bad look name. An unknown key is covered.
- Small panel cases: a second press after a lost release, more than 16 queued keys.
- The logger: that its lines stay for the next flush after a failing card write is not covered (the file layer's own
  failed write is), and nor is a `FILMFX.CFG` of 4096 bytes or more (low priority, since the plugin
  logs only for camera tests).
- The real plugin binary never runs in a test; the simulator links the sources against mocks.
- Instruction set: fovea checks a built plugin with Ghidra (`fovea/toolchain/isacheck/`); the E-P2 plugin has no such check,
  and the simulator may accept instructions the camera's CPU does not.

## 7. Look tag and the name flash

[17-look-tag](17-look-tag.md) (Risks) has the details. Open:

- A very rare flicker of the name flash, up to 1.5 s on the playback screen.
- **To do later (the author, test 69):** with the Fn panel open, moving the camera quickly tears the live view; not with
  the panel closed. Not looked into. Not known whether test 65's plugin did the same. One thing to check first: while
  the panel is up, the display hook repaints it on nearly every frame before the stock job writes the layer addresses
  (test 68's log), which may make that write late.
- **Plan (Dec 21, the author): the Fn panel can open while a directional menu is open** (the ISO, AF, WB or Drive
  pick, opened with a direction key on the shooting screen). Reproduced Dec 22 ([04](04-camera-tests.md), card test 73),
  the same for all four: the panel opens over the menu, the direction keys then move the panel but the dials still change
  the menu's setting, and closing the panel leaves the menu up. Not a problem: Fn on the normal screen, the Super Control
  Panel (the panel does not open over it), the panel opened first (the menu then does not open). Steps:
  1. ~~Reproduce on the camera~~ done. The wanted behaviour is not stated yet: ignore Fn while a menu is open (assumed), or
     close the menu and then open the panel.
  1a. Wanted: ignore Fn while a menu is open (the author, Dec 22). The plugin's `fl_menu_up` (screen pixels, or no live view
     build for 0.7 s) does not see these menus, and no state flag is known; the UI words read 0 ([15](15-in-camera-editor.md)).
     Probe card written Dec 22, not run: `flashtest/ep2/74-fn-menu-probe` (log on, no photos): the existing per-Fn log lines
     (opaque, edges, last build) for each menu against the plain screen. If they differ, the fix is a check in `fl_menu_up`;
     if not, search Ghidra for the menu's state, or track the direction keys in the key hook.
  1b. Probe run Dec 22 ([04](04-camera-tests.md), test 74): with a directional menu up the last OSD flip is to the first
     buffer (0xAF010000), on the plain screen (also with the histogram or the level gauge) to the second (0xAF064600): 6 of 6
     and 3 of 3. Built Dec 22 (`osdname_dirmenu`, used by the Fn hook only; simulator checks added; 513 tests pass): plugin
     4bddf0d1, image d1b0c1dd. Card test 75 written, not run (`flashtest/ep2/75-fn-menu-fix`: part A from the card as FILMDEV.BIN, part B flash with a fallback image). The check is a flip parity, not a
     menu flag, so the risk is Fn doing nothing on a plain screen; the test hunts for that. Not in `[known.*]` until it passes.
  1c. Test 75 part A from the card (Dec 22): **failed**, the panel still opened in the menus (stopped, no log). So the flip
     check of 1b does not hold (a parity of flips, from one run), or the plugin differs when run from FILMDEV.BIN. Next: part
     A2 with the log on (`cardlog/`) to see `shown` per Fn. Not flashed; the image `d1b0c1dd` is not to be flashed.
  1d. Test 75 part A2 log (Dec 22): the flip check is dead. `shown` follows our own panel drawing (a parity), got stuck on
     0xAF010000 on the plain screen so Fn never opened the panel again, and blocked Fn when the panel was open (it could
     not close). Replaced by the middle box's opaque share, which separated the cases in both logs (menus 9 to 28, plain 0,
     plain with histogram 100): ignore Fn when the panel is closed and the share is 1 to 50 (panel mode only; simulator
     checks pass). Card test 76 written, not run (`flashtest/ep2/76-fn-menu-pixels`, from the card only; no flash image
     until it passes). Untried: grid, level gauge, AF frame on a plain screen.
  1e. Test 76 (from the card, Dec 22): menus ignored Fn and the plain screens worked, except the crosshair grid, which reads 1
     per cent of the box (the band was 1 to 50). Menus read 8 to 28, the level gauge 55, the histogram 100. Band now 4 to 40
     (plugin 2fad6f66, simulator checks for the crosshair and the gauge). Card test 77 written, not run
     (`flashtest/ep2/77-fn-menu-band`, from the card). Then a flash image with a fallback (test 69's image).
  1f. Card test 77 passed (Dec 22, the author): menus ignore Fn, the crosshair grid and the other plain screens open the panel;
     no log needed. Flash test 78 written, not run (`flashtest/ep2/78-fn-menu-flash`: image ca0dfcf8, plugin 2fad6f66, fallback
     test 69's image). `[known.*]` in `cameras/ep2/camera.toml` to be updated after it passes. Open: the AF frame and focus
     peaking on a plain screen were not tried.
  2. Find how the plugin's Fn press handler decides to open the panel, and what it can read to tell that a directional
     menu is up (a stock state flag or the menu's task, from the Ghidra project). The Super Control Panel already blocks
     the panel, so find what that check reads and whether the four menus can use the same one.
  3. Make the handler ignore Fn while any of the four menus is open; test in the simulator, then on the camera with a card
     test for all four menus, and check that Fn still opens the panel on the normal shooting screen.
- Fn panel flicker on a change (test 62): fixed and flashed (test 69), only very rarely now
  ([04](04-camera-tests.md)). Never draw with interrupts off (test 67 froze).
- The look tag flickered in test 67 (the build that froze). Not reported on in test 68.
- The Fn panel flickers more with the histogram on, where the panel sits over it (test 53, also with test 50's
  flashed plugin). Acceptable in the normal view.
- For the tag: EVF, MF magnify, half-press on stills and the warnings have not been checked (test 45's list).

## 8. Camera checks

- Card dirty flag (test 29): Windows asked to scan the card, and `chkdsk` found no problems. The source is unknown. To find
  it: repair the card once (admin `chkdsk J: /F`), safe eject, boot the camera without the debug log, power off, and run
  `fsutil dirty query J:` at once. Then repeat with the debug log on.
- HDMI: untested. Until it is tried with a cable, plugins could stop themselves while HDMI is connected.
- Art Filter canary: partly done (the looktest ran in Pop Art without a crash). The plugin's looks have not been tried
  with every Art Filter.
- Setting 266 is assumed dormant. A read by a computed id is not ruled out.

## 9. XZ-1

[xz1/README.md](../xz1/README.md) has the Phase 0 steps. Next, each with your go-ahead: the loader with `hello` (image from
`olyfw --camera xz1 build`), then the RAM canary check. Not done: decoding which key-table index OK is (OK works, test 1),
hooks, menu rows and the film-look plugin.

## 10. Repository

- A GitHub remote, when wanted. Nothing has been pushed.
- The `oly-film` history was squashed to one commit on `main` (Dec 21) and these notes moved into `oly-film/docs/notes/`
  (the old separate `plan/` repo is retired). The 169 old commits are the local branch `archive/pre-squash`, and
  `tone-curve-card` (an old side branch, its one commit is already in main) is kept beside it. Both have the old author
  address: before any push, push only `main` by name, never `--all` or `--mirror`. Commit hashes named in the notes are
  explained in [07-lessons.md](07-lessons.md). Author is now `TCM` with the GitHub noreply address (repo-local config).
- A native Windows mn10300-elf toolchain: the code path exists (`EP2_TOOLCHAIN`) but is untested. A different GCC build may
  not give identical bytes, which the hash check would show.

## Shelved

- **Art Filter film looks** (data only, [artlooks/](artlooks/README.md)): removed from the code, not needed any more.
  The P/A/S/M route for them ([pasm-route-a](artlooks/pasm-route-a.md)) goes with them.
- **Fn one-row menu** (as in pen-ep-mods 2.5; E-P2 press handler 0x6F3E0B27, release 0x6F3E0C9A). Not built.
- **Choosing a look with any other button:** needs the E-P2's button event path, which is not found.
