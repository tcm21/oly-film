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
- `osdtext_raw_dialog`, the pixel test that failed (test 48), is now used by rawprobe only.

## 1a. The look in EXIF

[18](18-look-in-exif.md). Flashed, camera test 50 passed (Dec 19). Still open, later: the RAW dialog opening on the
shot's look (needs the photo's text read back from RAM).

## 2. In-camera editor

- Not decided: more panel rows (saturation, contrast, sharpness).
- Live Control and the Super Control Panel: not done. The panel's grid has no spare cell; Live Control needs its choice
  drawing decoded. Do it after the menu rows, if still wanted.

## 3. Strength and warmth

Explained in [oly-film/README.md](../../../README.md) (Warmth) and [12-phase2](12-phase2-film-simulation.md). Open:

- Menu steps: tried Dec 21 (04, strength and warmth session): steady and near linear; the 20% and 10% steps are within
  0.6% of OFF.
- The two other callers of the gain code (`FUN_6f1fed89`) are traced as far as the call sites (Dec 21,
  `research/ep2/ghidra/out/wb_calls2.txt`, `wb_calls3.txt`): both read IMG_PARAM (A1) as the hooked builders do.
  `FUN_6f1fea0d` is called only from `FUN_6f1fcc87` (6F1FCCA3), which works on another block (0x603F6ECC, not the curve
  block 0x603F55BC); the site at 6F1FCF58 is in code Ghidra has no function for. Which pass or mode reaches them is not
  found. Test 43 matched the model in JPEG and live view, so they are not needed there. Open: whether either runs on
  RAW Data Edit. RAW Data Edit with the shift works (Dec 21: same R/G and B/G as a live shot within about 0.5%); whether either of the two
  callers runs there is moot. The maker note shows the unscaled gains (confirmed Dec 21 with `tools/warmcheck.py` on test 43's eleven photos: all read
  424 / 356 / 256 / 258 whatever the look, while R/G and B/G of the frames differ). Nothing reads them back so far.
  The shoot sheet for items A to C is `flashtest/ep2/70-warmth-session/README.txt` (not committed).
- Fit of a warmth (Dec 21, host): `looklab fit` gives the warmth back from an `.xmp` as well as a `.cube` (Portra 400
  `[20, -40]` exported to both: xmp fit R +19 B -40, cube fit R +20 B -40, error 0.03 and 0.00). Not tried on a
  Lightroom edit from outside, where a colour shift may be fitted as warmth or as the matrix.
- The ten recipe looks given warmth in test 43 were shot in a room scene on Dec 21 (04); the numbers follow the warmth
  values. The author judged them all fine (Dec 21). Only a scene with sky, sea or foliage is untried.
- Saturation (traced Dec 21, static): the camera reads local+0x21, the field filmlook replaces, in `FUN_6f1ffa4c` (Cb
  gain) and `FUN_6f1ffa85` (Cr gain), called from both builders `filmlook` wraps (6F1FD473 in `FUN_6f1fd3a7`,
  6F1FE8EB in `FUN_6f1fe82f`) and from `FUN_6f2024dc` (6F20254D). Gain = `*table[DAT_6f310330[local+0x25] + local+0x21]`
  x 0x90 (Cb) or x 0xB6 (Cr), >> 8, unless local+0x2A is set (then IMG_PARAM's emode +0x20 / +0x22). The 0x6038AE88 and
  0x6038AEB4 pointer arrays are filled at run time, so the table values are not static. Seen on the camera on Dec 21 (the
  saturation steps card test, [04](04-camera-tests.md)): card looks with saturation -2 to +2 give chroma x0.80, 0.89, 0.99, 1.08, 1.20
  against OFF, steady and without a brightness change.
- The normaliser (`FUN_6f1ff5c5`, traced Dec 21): it keeps each row's two off-diagonals (m1 and m7 rounded down to even)
  and sets the diagonal to 0x80 minus them, so rows always sum to 0x80 whatever `ashMat` holds. Rows that do not sum to
  4096 (1.0) are therefore impossible through IMG_PARAM; only a write into the curve block (+0x38..+0x49) after the build
  could do it, and it would skip the normaliser. Not wanted so far.

## 4. Grain

Explained in [oly-film/README.md](../../../README.md) and the grain tests in [04](04-camera-tests.md). The CPU grain
route is too slow (6 to 10 s a shot against a 3 s target) and stays a diagnostic. The shipped route is the noise filter
stage. Open:

- Noise Filter on, high ISO, Super Fine at ISO 3200, and `graincap=off` are untried.
- Velvia at 2/3 and ISO 3200 is at quantizer 10. If it looks blocky in use, cap the high-contrast looks lower.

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
- Card settings: nothing reads the shipped `card/FILMFX.CFG` and `card/everyday/FILMFX.CFG` against the option names.
  No test of a bad look name or an unknown key.
- Small panel cases: Up with the panel open, a second press after a lost release, more than 16 queued keys.
- The logger: a failing card write is not covered, and nor is a too-large `FILMFX.CFG` (low priority, since the plugin
  logs only for camera tests).
- The real plugin binary never runs in a test; the simulator links the sources against mocks.
- Instruction set: fovea checks a built plugin with Ghidra (`toolchain/isacheck/`); the E-P2 plugin has no such check,
  and the simulator may accept instructions the camera's CPU does not.

## 7. Look tag and the name flash

[17-look-tag](17-look-tag.md) (Risks) has the details. Open:

- A very rare flicker of the name flash, up to 1.5 s on the playback screen.
- **To do later (the author, test 69):** with the Fn panel open, moving the camera quickly tears the live view; not with
  the panel closed. Not looked into. Not known whether test 65's plugin did the same. One thing to check first: while
  the panel is up, the display hook repaints it on nearly every frame before the stock job writes the layer addresses
  (test 68's log), which may make that write late.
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
