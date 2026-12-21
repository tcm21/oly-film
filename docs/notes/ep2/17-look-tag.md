# The current look, always on the shooting screen

Asked Dec 18, 2026. Built Dec 18. Camera test 45: works, but flickers sometimes. Test 46, the fix, passed. Test 47, flashed, passed: **done**.

## Goal

The name of the current look stays on the live view screen, in both layouts the camera uses there: the short one
(mode, IS, quality, shutter and aperture, shot count) and the full one with the setting columns, which shows after
a change in Live Control.

## Where it goes

**Bottom-left, on the shutter speed's line: x = 8, y = 217** (screen 320 x 240), left-aligned.

- The test 17 screen dumps (`../../flashtest/ep2/17-osdprobe/result`, P mode) have nothing at y 214 to 239 left of the
  shutter speed, which starts at x = 121 to 131 there. The shot count starts at x = 262.
- In the full layout the left column ends at about y = 193 (test 44 dumps), so the spot is free there too.
- The menu name (`fl_tab[].menu`, at most 7 characters, so at most 84 pixels) ends at x = 92. The full label (up to 14
  characters, 168 pixels) would run into the shutter speed.
- The present name flash sits at y = 190 in the middle, over the histogram. That is too central for a permanent tag.

Test 44 confirms the spot: on every shooting screen it is empty, also with the histogram (y 153 to 211) and in S and M,
where the shutter speed's box starts at x = 98, 6 pixels right of a 7 character name. Not seen: a half-press on stills,
the flash and battery warnings.

## When it shows

The dumps give simpler rules than first planned. All must hold:

| Rule | Hides the tag on |
|---|---|
| The mode box is at top left: OSD16 pixels (8, 8) and (34, 8) are white | picture only, menus, playback, the review picture after a shot, the playback OK menu, RAW Data Edit |
| Nothing but the tag is in its rectangle | Live Control (its strip of choices lies over the spot) |
| The centre (x 100 to 219, y 90 to 105) is under 90% opaque (dumps: Super Control Panel and menu 100, playback OK menu 67, shooting screens 0) | Super Control Panel (it keeps the mode box, leaves the spot clear and live view builds running) |
| A recent live view build | a backstop for menus and playback |
| Look not OFF, not ART or SCN, look panel closed | |

The review picture needs the first rule: live view builds keep running there.

OSD256 is left out of the rules. Its dumps are not zero at the spot on some shooting screens (stale looking values,
for example the same counts on different screens), yet nothing shows there, so it is taken as not visible.

## Decisions (defaults, say if you want otherwise)

- **Text:** the menu name only (`PORTRA`, `K64`, `TRI-X`), as in the menu row. No strength or grain: they would
  double the width.
- **Look OFF:** nothing, so the screen is stock.
- **Picture-only screen** (no camera information): no tag (the mode box rule).
- **Option:** `filmlook.tag` in `FILMFX.CFG`, on by default, `off` to remove it.

## Steps

1. **Probe: done, camera test 44** ([04](04-camera-tests.md)). `plugin/screenprobe`.
2. **Read the dumps: done.** `flashtest/ep2/44-screenprobe/result/screens-with-tag.png` (not in a repository) shows each
   screen with `PORTRA` drawn at the spot, before any hide rule.
3. **Build: done (Dec 18).** `osdname_tag` in `osdname.c`, `osdtext_tag_*` in `osdtext.c`, `fl_tag_text` in `main.c`.
   As planned below, except: the tag only paints onto an empty spot, so it keeps no record of what is under it, and
   removing it clears its own pixels only while the spot holds nothing else. There is no wait after a shot (builds there
   are under the 0.7 s limit). Strength OFF hides it too.
   - `osdname.c`: a third kind of text besides the timed name and the pinned panel: a tag with its own x and y that is
     put back after a menu, playback or the panel. Today a covering menu ends the text for good (`osd_end`).
   - The show rule above, in the task and in the display job wrapper (Live Control's strip must be seen before the tag
     is painted into the buffer about to be shown). A change of look redraws the tag at once (menu row, panel, Fn).
   - **Removing the tag must not damage the camera's drawing.** `osdtext_restore` writes the recorded pixels back
     wherever the layer holds the ink's colours, so after Live Control or a menu drew over the spot it would punch
     holes in their black and white pixels. Decide "something else is here" from the gap pixels (inside the tag's
     rectangle, clear in the tag). If any is not clear in a buffer, forget that buffer's record and do not restore it.
     Restore only when the spot is still the tag's own (look OFF, panel opening, option off). Host test: paint,
     draw a strip with those colours over it, hide, and the strip is unchanged byte for byte.
   - Wait a short time of steady live view before showing it again, so it does not blink around a shot (builds drop
     to about 4 a second just after one).
   - Cost: the tag is up for as long as the camera is on, so poll every 20 to 30 ms, not the panel's 5, and leave the
     repainting to the display job wrapper (`osdflip_paint`).
4. **Tests on the computer: done** (335 pass; `tests/data/tag_screens.json` holds what the rules read of each test 44
   screen). As planned: `tests/test_osdtext.py` for the left-aligned spot (the menu and full screen checks read
   the line's row) and for restore; `tests/test_ep2_sim.py` for the show and hide rules. Also run
   the rule code over what it reads from each test 44 dump (the two box pixels, the spot and the centre box, kept as a
   small fixture): shown on shots 3, 4, 7, 9, 10, 16, 17, hidden on the rest (ART, shot 15, by the mode lock).
5. **Camera test 45, from the card: ready** (`flashtest/ep2/45-looktag`, `FOVEADEV.BIN` `b87e722b…`, its `README.txt`
   has the steps): the screens of step 1 by eye; MENU in and out leaves no black
   letters; playback; a burst; no tag in photos; whether live view or shooting is slower with the tag, by eye (no
   debug log: card writes while shooting are the test 25 risk). Also iAUTO, A and P with program shift (the mode box rule), a few seconds of movie
   recording, frame assist on (a line may cross the centre box) and a half-press on stills.
6. **Camera test 46, from the card: passed** (`flashtest/ep2/46-tagflicker`): no flicker seen. Likely cause, not measured:
   the camera redraws the layer on screen and the task only looked about every 30 ms.
7. **Camera test 47, flashed: passed** ([04](04-camera-tests.md)).

## Risks

- **Leftover letters** if the camera draws over the tag without clearing the layer first: the tag then leaves its
  pixels. Fix if test 45 shows it: erase the tag in the key queue hook when MENU, Play, INFO or OK is pressed, before
  the camera gets the key (that hook is installed only with the panel today).
- **Flicker.** The name flash has a very rare flicker; a permanent tag makes it easier to see.
- **Screens not probed** (MF magnify, EVF, half-press on stills, warnings): the tag may show or hide wrongly there.
  Test 45 looks at them.
- **Playback** should lose the tag at once by the mode box rule; checked on dumps only.
