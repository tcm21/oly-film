# Lessons, dead ends and renames (E-P2)

> **Record.** New lessons are added; old ones stay as written. It names files and commits as they were. Now: [the status table](../README.md#status).

What the `oly-film` commit messages recorded that the other notes would lose when the history is squashed. Results and
hashes of every camera test are in [04-camera-tests.md](04-camera-tests.md); open work is in
[05-next-steps.md](05-next-steps.md). The names in old test notes (`FOVEA.BIN`, `FOVEADEV.BIN`, `FOVEA.CFG`) are those of
their day: see Renames below.

## Camera tests that failed or only half worked

| Test | What happened | Cause | What to do |
|---|---|---|---|
| 1 | Loader with its hook in usr1: did not boot, even without `FOVEA.BIN` | The loader stub sat in RAM that `USTART1` fills only later | A hook and everything it calls must be in RAM when the hook runs. The simulator loads every byte first, so it cannot see this. The card updater runs before any hook, so the recovery card still worked |
| 25 | The panel image froze at a half-press after a strength change, then the camera would not write to the card | Not found. With a new card: no freeze, but slow live view and the panel opened in upper menu levels | Never write to the card while pictures are taken (`d4bbd99`); skip settings files nothing writes (`8a6e540`). The plugin that only reads the card passed (test 26), then no panel in any menu level (27), then flashed (28) |
| 30 | A much simpler logger: the FILM LOOK row showed, no look applied, Fn did nothing | A leftover `if (fl_logging)`: it worked only with the debug log on | Reverted (`b797d52`), found later, redone as `da91935` (test 31 passed). Test the shipping setting, with the debug log off |
| 67 | The Fn panel redrawn line by line with interrupts off: froze the camera, and the look tag flickered | The stretch with interrupts off around each swap (not proven) | **Never draw with interrupts off.** Fixed by swapping only the changed lines (`7fd705b`, test 68), flashed in 69. `olyfw/irqoff.py` (Dec 22) now notes such loops: six in this build's drawing, none in test 68's |
| 18, 19 | The look name on screen flickered, and MENU left black letters | Drawn over by the camera | Time it by the clock and paint it at the buffer flip (test 20) |
| 48 | Recognising RAW Data Edit's dialog from pixels also matched the erase confirm | Same screen but for the title text | Recognise it from the screen layer, with title bar points (test 54) |
| 51, 52 | No text on the dialog | The plugin looked on the screen stack, which playback does not use (depth 0) | Same fix as test 54 |
| 59, 61 | The look pick was missing when the battery icon showed | The check read title bar points at x 310, under the battery icon | Points moved to x 60 (test 61) |
| 66 | The Fn panel still flickered on a look change | Lines redrawn whole | In-place change helped but did not cure it; tests 67 (failed) and 68 (passed) |
| 9 | CPU grain: 62 to 72 s for a whole image | Slow loop | Faster loop (test 32): 5.8 to 9.7 s, still above the 3 s target. Shipped route is the noise filter stage (tests 33, 34); CPU grain stays a diagnostic |
| 9, first run | No grain pass ran at all | The frame size is at ctrl+0x48, not 0x44. The notes had the wrong offset and the simulator test copied it | A simulator test that copies a note cannot catch a wrong note: check against a camera dump |
| 33 | Skipping the whole noise filter stage made colour JPEGs blocky (luma quantizer 21 to 47) | The camera compresses harder to hold file size | Weaken one layer set at a time instead (test 34) |

## Dead ends and reversals in the code

- **Art Filter looks** (tests 6 and 16): built as data-only looks in the six ART slots and passed, then removed
  (`f546061`): the camera's Art Filters stay stock. Shelved, see 05-next-steps.
- **The simpler logger**: `4dec85c` replaced the logger with a ring and a flusher, `b797d52` reverted it (test 30), `da91935`
  put it back without the leftover condition. `efd50ef` ("heap.c is gone") and its revert `6cb9cdf` came with it; no
  reason for the revert was written down.
- **Code cuts**: `af723fb` (fovea code that never reached the image) was byte-identical to the test 28 build, so it needed
  no test; `85bcefc` (unused library code) changed the image and passed test 29.
- **Buttons**: no button event goes through `appevent_post` (test 21); on queue 6 events can be read, but claimed arrows and OK
  did nothing (test 22). Choosing a look with any other button needs the E-P2's button event path, which is not found.
- **Fn in menus**: stepping looks with Fn is off while a menu is on screen (test 23).
- **Card dirty flag** (test 29): Windows asked to scan the card; `chkdsk` found nothing. Source unknown.

## Renames

| Old | New | Commit (old history) |
|---|---|---|
| repo `ep2-film`, commands `ep2fw` and `ep2look`, flat layout | `oly-film`, `olyfw` and `looklab`, `cameras/<id>/` (the old commands still work) | `6c5302f` |
| `fovea_*` identifiers and files | `oly_*`, byte-identical with the test 62 build | `5884cf2` |
| `FOVEA.CFG`, `.LKS`, `.LOG`, `FOVEADEV.BIN` | `FILMFX.CFG`, `.LKS`, `.LOG`, `FILMDEV.BIN` (test 63) | `3102669`, `b666a6b` |
| `olyfw/gf1*.py`, `tests/test_gf1*` | `lumixfw/`, `tests/gf1/` | `4851084` |

## Habits that paid off

- Run a new plugin from the card (`FILMDEV.BIN`) first, then flash it. Put a fallback image beside every image that is flashed.
- A byte-identical rebuild of a camera-tested image needs no new test. `[known.*]` in `camera.toml` always holds the last
  passed build.
- Check the log counters, not only the pictures: a look can look right in live view and still miss the still.
- **A pointer in a firmware structure is only good in the calls that use it.** Camera test 79 froze because a hook on `img_exec` followed ctrl+0x3C in a pass that never sets it. Before a hook reads a field, check every caller of the hooked function, not only the ones of interest, and give the simulator test a caller that leaves rubbish there.

## Diagnostics removed (Dec 26, 2026)

Their camera tests are done and the shipped plugins do not use them. The notes still name them; the code is in git up to
`b073742` ("AGENTS, README: before a commit run all tests in one command, not four parts"): `git checkout b073742 -- plugin/<name> tests/sim/<name> tests/test_<name>.py`,
then add the test to `PARTS` in `tests/conftest.py` (and `poolprobe` to `XZ1_PLUGINS`).

| Plugin | What it was for | Camera tests |
|---|---|---|
| `grain` | Grain on the raw image, by the CPU: too slow | 32 |
| `nrskip` | Stills without the noise filter, or with parts of it weakened | 33, 34 |
| `grainyprobe` | The image passes of a Grainy Film shot | 79, 80 |
| `memshot` | A still developed to memory and encoded from there | 81 |
| `grainmix` | The camera's grain texture mixed in; finished in `plugin/filmlook/grain.c` | 82 to 84 |
| `poolprobe` | XZ-1: which picture memory is free | XZ-1 test 9 |

## Commits named in the notes

Before the history was squashed (Dec 21, 2026), these notes named commits by hash. Each line gives what the commit was, so
the reference still means something. The old history is the local branch `archive/pre-squash` in `oly-film` (it has the
old author address: never push it). (`2d9d3b8`, named in `02-card-updater.md` and `06-port-notes.md`, is in the fovea repo, not this one.)

| Hash | Date | Subject |
|---|---|---|
| `f546061` | Dec 13 | Remove the Art Filter looks; the camera's Art Filters stay stock |
| `932284e` | Dec 13 | osdprobe: also dump the face-frame plane and the display control registers |
| `1ef1bfa` | Dec 14 | ep2look: one JSON file per look, film_looks.h generated from them |
| `b8a3cc4` | Dec 14 | looks: the menu name is in the look file |
| `4dec85c` | Dec 14 | Replace the logger with a much simpler one (test 30 failed) |
| `da91935` | Dec 14 | The simpler logger again, without the leftover condition (test 31) |
| `85bcefc` | Dec 14 | Cut library code the plugin does not use (test 29) |
| `bae89f8` | Dec 14 | grain: the boot measurements sleep instead of holding the CPU (test 32) |
| `c8cbfb0` | Dec 14 | filmlook: a grain setting in thirds for each slot (test 35) |
| `142a8a4` | Dec 14 | README: camera test 35, the grain setting works from the card (test 36 image) |
| `ff532de` | Dec 15 | ep2look: a model of the E-P2's JPEG, checked against camera shots |
| `ccce1db` | Dec 15 | camera: every contrast setting is now measured |
| `3652a0c` | Dec 15 | camera: saturation +1 is a 1.09 gain on Cb and Cr |
| `5dbfc48` | Dec 15 | ep2look: read and write .cube, export the looks |
| `7ba76f5` | Dec 15 | ep2look: fit a look to a .cube |
| `057723a` | Dec 15 | filmlook: looks from a card file (test 39) |
| `43a5909` | Dec 15 | ep2look: Lightroom profiles, out and in |
| `1da10b3` | Dec 16 | ep2look: a colour chart, to bring Lightroom edits back |
| `9109218` | Dec 16 | ep2look edit: the look editor, in the browser |
| `5884cf2` | Dec 20 | Rename the fovea_ identifiers and files to oly_ |
| `3102669` | Dec 20 | Card files and loader strings: FOVEA.* becomes FILMFX.* and FILMDEV.BIN |
| `b666a6b` | Dec 20 | Rename notes: card names in NOTICE and ep2-port (test 63) |
| `381cd25` | Dec 20 | Look editor and card: Highlight and Shadow, toning, warmth (test 64) |
| `8c895f3` | Dec 20 | ep2: read the settings before the hooks, so a shot right after switch-on gets the look (test 65) |
| `0ab6a19` | Dec 20 | panel: change the lines in place (test 66) |
| `69f4304` | Dec 20 | panel: swap each line with interrupts off (test 67, failed) |
| `7fd705b` | Dec 20 | panel: no interrupts off; swap only changed lines (test 68) |
| `b973c85` | Dec 20 | ep2: plugin passed camera test 68 (test 69 image) |
