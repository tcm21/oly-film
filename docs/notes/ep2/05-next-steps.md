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
- **Preview on the dialog (asked by the author, Dec 19):** the photo changes to the picked look while choosing. Built Dec 23
  (`preview.c`, [15](15-in-camera-editor.md)), works on the camera from the card: about 1 s for the first look, 0.3 s for each next
  (test 90 run 2, [04](04-camera-tests.md)). **Next: the rest of test 90** (Execute, grain, EXIF names, Cancel, upright), nothing flashed:
  `flashtest/ep2/90-raw-preview`. Flash only after its log has been read.
- Later, if the preview works: upright and non-4:3 photos (they keep the name only), and the grain in the preview.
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
- The editor's preview of Camera Saturation -2, -1 and +2 has not been compared with a photo of an editor look; its factors are
  measured (saturation steps, Dec 21), and +1 passed in test 89.

## 4. Grain

Explained in [oly-film/README.md](../../../README.md) and the grain tests in [04](04-camera-tests.md). The CPU grain
route is too slow (6 to 10 s a shot against a 3 s target) and stays a diagnostic. Shipped since test 88: the camera's grain
texture, with the noise filter stage where that cannot be used.

Card test 72 (Dec 22, [04](04-camera-tests.md)) covered every Noise Filter setting, Super Fine with `graincap=off` and
Velvia at 3200: all passed. Open:

- The ISO cap stays as it is (the author, Dec 22; do not propose it again unasked). It follows neither the quality mode
  nor the look: Super Fine is clean uncapped, Large Fine Velvia at the capped 2/3 is at quantizer 10 (from the grain),
  Portra uncapped at 9, no blocks seen. `filmlook.graincap=off` lifts it, for Super Fine.
- NF High keeps some filtering at full grain. Not traced.
- **The camera has a grain texture of its own** (Dec 22, static; [ep2-port](../../ep2-port.md), Grainy Film): 1536 x 1536
  noise in flash, tiled over the frame and mixed in by a hardware pass (mode 24). It could give grain at low ISO, where
  `filmlook`'s has little noise to let through, without the CPU loop that was too slow. **Fast enough**
  (camera test 80, [04](04-camera-tests.md)): 1.32 s of image passes a shot against 0.73 s in P, plus once 0.1 s of tiling and
  up to about 1.6 s of loading. The mix is plain addition. **A colour still can
  take this route** (static, Dec 22; [ep2-port](../../ep2-port.md), "A normal colour still by way of memory"): one hook, the picture and
  a strip of texture in the JPEG heap. Not Grainy Film's own buffers: they are raw frames 2 to 4 of a burst. Never wait for heap
  space while holding the JPEG buffer (hang). First step: camera test 81
  (`flashtest/ep2/81-memshot`, `plugin/memshot`, from the card, nothing flashed): every second shot by way of
  memory with no grain. Passed: same picture, 0.13 s longer, and a burst of 7 without a
  freeze. Camera test 82 (`flashtest/ep2/82-grainmix`,
  `plugin/grainmix`, from the card, nothing flashed): the texture at weights 0x20, 0x40 and 0x80. Run A (single shots) passed: exact
  grain, same colours, no seams, 1.35 s longer. Open after it:
  - **Strength: 0x80, the strongest tried (the author, Dec 22).** So the compression comes first: at Large Fine the camera can
    compress far more than it needs to (quality number 62, 4.15 MB of about 6.1, fine detail damaged; test 82, the room).
    To trace: how the number for the second call is worked out from the first call's measurement. Super Fine does not have
    the problem on the plant scene (4 at 0x80, 8.75 MB; the room 14, 7.7 MB, against 62), so it is the way round it until then.
  - The lifted blacks (3, 6, 13 of 255). The look's curve comes before the mix, so it cannot correct the deepest
    blacks. **Grainy Film's curve pass can be used, with our own table and one more hook** (static, Dec 22; [ep2-port](../../ep2-port.md), "A
    curve after the mix"). On the PC, on test 82's strong room photo, "subtract the mean, ease back to white at the top"
    puts everything from brightness 6 up within 1 of the stock shot, and the deepest blacks at 6.9 (17.7 without the curve, stock
    4.9). They cannot get all the way: grain only adds brightness there. A deeper toe crushes shadows (22 -> 16). **Done: camera test 83 passed** (Dec 22,
    [04](04-camera-tests.md)): the deepest blacks at 6.6 (17.4 without the curve, stock 4.7), the rest within 1, same colours, no steps.
  - Time: **1.52 to 1.54 s a shot in all, 1.2 s longer than stock (camera test 84 passed, Dec 22,
    [04](04-camera-tests.md)),** from 2.18 to 2.37 s. The 16-bit mix tried in it (0.23 s less) turns white black and keeps 64 brightness levels: dropped.
    Left to gain, if wanted: widening during the develop pass (up to 0.16 s, not tried).
  - **Camera test 85, run A passed** (Dec 22, [04](04-camera-tests.md); `flashtest/ep2/85-filmgrain`, from the card, nothing flashed): the grain in `filmlook`
    (`grain.c`), on the FILM GRAIN row: LOW 0x20, STANDARD 0x40, HIGH 0x80, each with its curve. The noise filter grain stays as the fallback (ISO
    above 2304, other sizes, no room, a failed step). `filmlook.graintexture=off` turns it off.
  - LOW and STANDARD are right as steps, and the detail HIGH loses at Large Fine is acceptable (both the author, Dec 22, after test 85: quality
    number 60, about twice the error in fine detail of Super Fine). **Bursts are shelved** (the author, Dec 22): a frame that finds no room gets the noise filter
    grain, so one burst can mix two kinds. Neither holds up a flash.
  - **Camera test 86 passed** (Dec 22, [04](04-camera-tests.md); `flashtest/ep2/86-filmgrain2`, plugin `38560f35`, from the card, nothing flashed): HIGH
    lifts brightness 200 to 240 by 5 (9 in test 85), and RAW Data Edit gives the texture.
  - **RAW + JPEG decides** (the author, Dec 22): it is how the author mainly shoots. If its JPEG cannot get the texture, the old noise filter grain stays
    and the texture is not flashed. In test 86 it did not: 13 of the 16 heap blocks in use.
  - **Camera test 87 passed** (Dec 22, [04](04-camera-tests.md); `flashtest/ep2/87-rawgrain`, plugin `6fdd3f54`, from the card, nothing flashed):
    the texture in every RAW + JPEG photo taken singly, also shot fast, and all eleven RAWs whole. In a sequence of five the first two got the
    old grain. How: with no room in the heap, `grain.c` takes two
    neighbouring raw frames that no shot uses, marked taken in the camera's own list so that the shutter goes round them ([ep2-port](../../ep2-port.md)).
  - **Flashed: camera test 88 passed** (Dec 22, [04](04-camera-tests.md); `flashtest/ep2/88-grain-flash`, image `7b160bbd`, the plugin of test 87). All levels at
    their strength, 20 RAWs whole, sequences and RAW Data Edit fine.
  - **For the next flash (the author, Dec 22): fix the EXIF name of a photo,** which can be wrong when look, strength or grain is changed within about 1.5 s after the shot (found in test 88; the picture and the
    RAW's name are right). To fix: note the settings when the picture is developed (modes 0, 1 and grain.c's own develop), and use them at the mode 4 pass
    (`fl_note_still`). Not started. Card test first, then in the next flash; not worth one of its own.
  - Not tried: other sizes (they get the noise filter grain).

  Open for bursts: one frame of three that asked found no room and would have no grain; to
  give every frame grain, the picture's blocks must be taken before the JPEG's (in `FUN_6f59f7b6`) or held for the burst.
- Some shots felt slower (not identified). Untimed; to check, time Super Fine grain OFF against HIGH with a stopwatch.

## 5. Look editor, conversions and card looks

Explained in [14-lut-editor](../common/14-lut-editor.md), [16-card-looks](16-card-looks.md) and
[oly-film/README.md](../../../README.md). Open:

- **Looks made in the editor, its slot picker, Temp and Tint, Color Grading and Sharpness passed card test 89** (Dec 23,
  [04](04-camera-tests.md)): within 0.11 to 0.37 of the preview (Oklab x100). Not covered: strong colours, bright highlights.
- The XZ-1 Natural look is a card file only and not in `looks/index.json`. To ship it flashed: add it to
  `looks/index.json`, rebuild, and run a camera test.
- The camera's 6-colour saturation and hue stage ([14](../common/14-lut-editor.md)) is traced statically only (Dec 16) and
  not tested; a card test of it was declined (Dec 17) as too much work
  for the gain (the author, confirmed Dec 21; do not propose it again unasked). Not the same as the single saturation step (local+0x21, read
  point traced Dec 21 in section 3), which passed a card test on Dec 21 ([04](04-camera-tests.md), saturation steps).
- A real film cube has not been fitted (fitting was tried only on exported cubes).
- Highlight, Shadow and toning in a card look (`FILMFX.LKS`, optional fields 8 and 9) passed camera test 64 (Dec 20),
  flashed and from the card ([04](04-camera-tests.md)). A look saved from the editor
  with a curve or toning passed test 89. Not yet checked on the camera: the Tone and Plain looks against a stock pair.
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

- The real plugin binary never runs in a test; the simulator links the sources against mocks.
- Not the simulator: `test_every_look_comes_back_from_its_exported_cube` (`test_fit.py`) says it holds warmth and Highlight
  and Shadow, but its looks come from `test_camera.py`, which takes both out. They are fitted on made-up looks only.
- Room: the simulator test links into the plugin's own 248 KB, with about 4 KB left (Dec 22). Put large buffers at
  `SIM_SCRATCH` (`test_ep2.c`).
- Alignment: checked on the linked plugin since Dec 22 (`olyfw/align.py`, [01](01-firmware-and-cpu.md)). Not seen: a misaligned
  pointer from memory, an argument or a computed index; the simulator does not trap on one.
- Loops and unknown calls with interrupts off: noted by the build and refused by the tests since Dec 22 (`olyfw/irqoff.py`,
  [07](07-lessons.md), test 67). Not seen: hooks the firmware itself calls with interrupts off, and the loaders.
- **Hooks across a 16-byte line:** the 5-byte jump does so at `img_curve_build89`, `img_curve_upload` and `exif_serialize`,
  and in the card diagnostic `grainmix` at `img_block_convert`.
  This matters only if a second core runs that code while the hook is written. [olympus-firmware-notes](https://github.com/nsud-dev/olympus-firmware-notes) finds the CPU1 and CPU2
  interrupt controllers only from the E-P3 on, which hints that the E-P2 has one core: a lead, not checked here.

## 7. Look tag and the name flash

[17-look-tag](17-look-tag.md) (Risks) has the details. Open:

- A very rare flicker of the name flash, up to 1.5 s on the playback screen.
- **To do later (the author, test 69):** with the Fn panel open, moving the camera quickly tears the live view; not with
  the panel closed. Not looked into. Not known whether test 65's plugin did the same. One thing to check first: while
  the panel is up, the display hook repaints it on nearly every frame before the stock job writes the layer addresses
  (test 68's log), which may make that write late.
- **Fn panel over a directional menu: done** (Dec 22, tests 75 to 78, [04](04-camera-tests.md)). Fn is ignored while the ISO,
  AF, WB or Drive menu is open: with the panel closed, 4 to 40 per cent of the middle box opaque means a menu (menus read 8 to 28,
  plain 0, crosshair grid 1, level gauge 55, histogram 100). Flashed, passed (image ca0dfcf8). Panel mode only. Open: the AF
  frame and focus peaking on a plain screen were not tried; if Fn does nothing on one, read `opaque` with the log on.
- **To do with the next plugin change (the author, Dec 22): an invisible Fn panel.** If the name's task does not start
  (`osdname_start` only logs that), Fn still opens the look panel, but nothing draws it, and it keeps OK and the arrows
  from the camera until it closes (Fn, another button or 10 s). Seen in the simulator only, never on the camera.
  - Fix: `osdname_start` returns the task's result, and `plugin_main` leaves `panel_start` out when it failed. Fn then
    steps the FILM LOOK row, as it does without the panel, and the camera keeps its keys, also on the RAW dialog.
  - Test: in `sim_start_failures` (`test_ep2.c`), a boot with `osdname_task` refused: every hook but `queue_send` in, no
    task running.
  - Then a card run and a flash, together with the other change: too rare to flash for alone.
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

Open work has its own list: [xz1/05-next-steps.md](../xz1/05-next-steps.md).

## 10. Repository

- Read decompiled E-P2 code in the new Ghidra project (`tools/ghm.sh`, [01](01-firmware-and-cpu.md)). The old module's C is wrong
  for signed bytes and halfwords. The notes on the 66 cited functions that use them were rechecked Dec 22 ([01](01-firmware-and-cpu.md)).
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
