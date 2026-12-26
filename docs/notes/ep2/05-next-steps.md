# Next steps (open items only)

Status of each camera: [the notes index](../README.md). Results of each camera test: [04-camera-tests.md](04-camera-tests.md).
How each feature works: [15](15-in-camera-editor.md), [16](16-card-looks.md), [17](17-look-tag.md) and [oly-film/README.md](../../../README.md).
Done, decided and shelved items: [20-done.md](20-done.md). Missing section numbers have nothing open.

**Next (asked Dec 26): looks in the Picture Mode menu, one for each mode, and no strength.**
[21-looks-by-picture-mode.md](21-looks-by-picture-mode.md). Built and passing in the simulator: the kept choices, the look and grain by mode, the rows on
the four pages with a list of any length, and the image without the old rows. Nothing of it has run on the camera. Next: the invisible Fn panel
(section 7) goes in with it, then the card test (the note has the list), on today's image, and only then the flash.

## 1. Looks on RAW files already taken

[15](15-in-camera-editor.md). The picker, the develop and the preview on the dialog are flashed.

- **To do later (the author, test 62):** rarely, after MENU from the RAW Data Edit dialog, a thin part of the pick's
  text stays on the menu until another menu is shown. The erase (`osdtext_column_erase`, test 55) keeps any column
  the camera has drawn into; whether that is the cause is not checked.
- Later: non-4:3 photos (the preview keeps the name only), and the grain in the preview.
- Layout A is for the author to judge on the camera.

## 1a. The look in EXIF

- Later: the RAW dialog opening on the shot's look (needs the photo's text read back from RAM).

## 2. In-camera editor

- Not decided: more panel rows (saturation, contrast, sharpness).
- Live Control and the Super Control Panel: not done, if still wanted. The panel's grid has no spare cell; Live Control needs
  its choice drawing decoded.

## 3. Strength and warmth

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

- NF High keeps some filtering at full grain. Not traced.
- Other photo sizes get the noise filter grain; the texture was not tried with them.
- Some shots felt slower (not identified). Untimed; to check, time Super Fine grain OFF against HIGH with a stopwatch.

## 5. Look editor, conversions and card looks

[14-lut-editor](../common/14-lut-editor.md), [16-card-looks](16-card-looks.md).

- Strong colours and bright highlights are not covered by card test 89 (editor looks against the preview).
- The XZ-1 Natural look is a card file only and not in `looks/index.json`. To ship it flashed: add it to
  `looks/index.json`, rebuild, and run a camera test.
- A real film cube has not been fitted (fitting was tried only on exported cubes).
- The Tone and Plain looks have not been checked on the camera against a stock pair.
- `cardlooks/AiryBlue.json` (Dec 21): a card look fitted by eye and measurement to an Instagram photo (airy, cool, milky
  blacks; target cube built in `out/fit_airy.py`, error 3.15 against 7.22 for no change, greys 2.15). Host only, not on
  the camera; blacks cannot be lifted by the camera's controls, so they stay darker than the reference. Needs a card
  test (`looklab card`) and a judgement on real scenes (sky, sea, foliage).
- Fitted maps and Color Chrome are stored but not applied. The maps' `y` curve could go into the tone curve;
  their `r`, `g`, `b` curves and Color Chrome need the three per-channel tables.

## 6. Gaps in the simulator tests

Most useful first. Explained in the test files under `tests/`.

- The real plugin binary never runs in a test; the simulator links the sources against mocks.
- Room: the simulator test links into the plugin's own 248 KB, with about 4 KB left (Dec 22). Put large buffers at
  `SIM_SCRATCH` (`test_ep2.c`).
- Alignment: not seen is a misaligned pointer from memory, an argument or a computed index; the simulator does not trap on one.
- Interrupts off: not seen are hooks the firmware itself calls with interrupts off, and the loaders.
- **Hooks across a 16-byte line:** the 5-byte jump does so at `img_curve_build89`, `img_curve_upload`, `exif_serialize`, `camera_info_set` and `menu_page_run`.
  This matters only if a second core runs that code while the hook is written. [olympus-firmware-notes](https://github.com/nsud-dev/olympus-firmware-notes) finds the CPU1 and CPU2
  interrupt controllers only from the E-P3 on, which hints that the E-P2 has one core: a lead, not checked here.

## 7. Look tag and the name flash

[17-look-tag](17-look-tag.md) (Risks) has the details.

- **To do with the next plugin change (the author, Dec 22): an invisible Fn panel.** If the name's task does not start
  (`osdname_start` only logs that), Fn still opens the look panel, but nothing draws it, and it keeps OK and the arrows
  from the camera until it closes (Fn, another button or 10 s). Seen in the simulator only, never on the camera.
  - Fix: `osdname_start` returns the task's result, and `plugin_main` leaves `panel_start` out when it failed. Fn then
    steps the current mode's look, as it does without the panel, and the camera keeps its keys, also on the RAW dialog.
  - Test: in `sim_start_failures` (`test_ep2.c`), a boot with `osdname_task` refused: every hook but `queue_send` in, no
    task running.
  - Then a card run and a flash, together with the other change: too rare to flash for alone.
- A very rare flicker of the name flash, up to 1.5 s on the playback screen.
- **To do later (the author, test 69):** with the Fn panel open, moving the camera quickly tears the live view; not with
  the panel closed. Not looked into. Not known whether test 65's plugin did the same. One thing to check first: while
  the panel is up, the display hook repaints it on nearly every frame before the stock job writes the layer addresses
  (test 68's log), which may make that write late.
- The AF frame and focus peaking on a plain screen were not tried with Fn; if Fn does nothing on one, read `opaque` with the
  log on.
- The look tag flickered in test 67 (the build that froze). Not reported on in test 68.
- For the tag: EVF, MF magnify, half-press on stills and the warnings have not been checked (test 45's list).

## 8. Camera checks

- Card dirty flag (test 29): Windows asked to scan the card, and `chkdsk` found no problems. The source is unknown. To find
  it: repair the card once (admin `chkdsk <card>: /F`), safe eject, boot the camera without the debug log, power off, and run
  `fsutil dirty query <card>:` at once. Then repeat with the debug log on.
- HDMI: untested. Until it is tried with a cable, plugins could stop themselves while HDMI is connected.
- Art Filter canary: partly done (the looktest ran in Pop Art without a crash). The plugin's looks have not been tried
  with every Art Filter.
- Setting 266 is assumed dormant. A read by a computed id is not ruled out.

## 9. XZ-1

Open work has its own list: [xz1/05-next-steps.md](../xz1/05-next-steps.md).

## 10. Repository

- The GitHub remote (`origin`) has the first commit only (`2749307`, Dec 21); everything after it is local. Never push without the author's go-ahead. Then push only `main` by name, never `--all` or
  `--mirror`: the branches `archive/pre-squash` and `tone-curve-card` have the old author address.
- A native Windows mn10300-elf toolchain: the code path exists (`EP2_TOOLCHAIN`) but is untested. A different GCC build may
  not give identical bytes, which the hash check would show.
