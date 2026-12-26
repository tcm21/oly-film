# In-camera look editor: feasibility

Dec 13, 2026. Editing a look on the camera, with the change visible in live view. The computer-side editor is a
separate plan ([14-lut-editor](../common/14-lut-editor.md)). The key probe and a first panel are built.

## Verdict

**Feasible for a small panel on the Fn button: look, strength, saturation, contrast, sharpness.** fovea already has
such a panel on the E-PL3. On the E-P2 the arrows and OK can be kept from the camera (camera, test 22).

| Part | State on the E-P2 | Evidence |
|---|---|---|
| Change a look and see it in live view | Works | Camera: Fn steps the looks (test 14) |
| Draw text over live view | Works, one line so far | Camera: test 20. A panel needs several lines |
| Fn opens the panel | Works as a hook | Camera: test 14 |
| Arrow and OK keys reach the plugin | Works, and can be kept from the camera | Camera: test 22 |
| Know when live view is on screen | **Not located** | fovea reads GUI state at 0x60702278 on the E-PL3 |
| Save the edit on the card | Works | Camera: the cfg library's save loads at the next boot (logs of tests 9, 12, 13, 20) |

**Input path, first guess (static, Dec 13; test 21 showed it wrong for buttons, see Steps).** fovea's key layer hooks `appevent_post` (E-PL3 0x6EA6D213), through which the camera
posts key events. A masked byte match of that function (as `tools/funcmatch.py` does) has one hit in the E-P2 main
code: **0x6F3383E2**. It has 40 CALLs, all with the E-PL3's shape (no saved registers, frame 32; the E-PL3 has 48).
The E-P2's state tables use the same event format (Fn press 0x0200000D; E-PL3 Fn is code 0x000B, so codes differ).
Not checked: the hook's entry bytes against branches into them, which task posts, CPU1 callers, the E-P2 arrow codes.

Fallback without that hook: hook the arrow handlers in the live view state tables, as the Fn hook does.

**Holding a key (E-P2, camera, test 22).** A held, claimed RIGHT did nothing in live view. On the E-PL3, claiming hides
the press and release but not the hold (menu repeat and playback scroll still run), so claim only in live view with the
panel open; holds on other screens are untested.

## What a panel could change

| Control | How | State |
|---|---|---|
| Look (25) | As today | Works |
| Strength | Blend the look's matrix toward identity | Matrix path works; blend not built. Tone fields are whole steps |
| Saturation, hue turn | Scale or rotate in the matrix (rows still sum to 1, so greys stay grey) | Not built |
| Contrast, sharpness -2..+2 | The look's tone fields | Works (test 10) |
| Warmth, tint | White balance gains or the R, G, B curves (the matrix leaves greys alone) | Neither tried |
| Per-colour saturation and hue (6 colours) | The camera has this stage for its Art Filters ([artlooks](artlooks/README.md)); E-P1 card looks set it ([pen-ep-mods](https://github.com/Ilia/pen-ep-mods/blob/main/docs/look-files.md)) | Runs in P/A/S/M already, with the Picture Mode's values (static, [14](../common/14-lut-editor.md)); not set by us, not tried |
| Tone curve points, per-channel curves | | Not built (14, step 7) |
| Grain | | Too slow as built (test 9) |

[14-lut-editor](../common/14-lut-editor.md)'s control table leaves out the 6-colour stage; it is the biggest possible gain for
`.cube` fitting too.

fovea's panel ran on the E-PL3, where holding its bitmaps in the firmware pool was the suspected cause of a crash
(`sdk/docs/hud.md`); the E-P2 draws into the OSD layer instead. The arrows' hold behaviour in live view was not checked
there either.

## Steps

1. **Key probe** (`ep2-film/plugin/keyprobe`, no flash).
   - **Test 21 (camera, Dec 13):** loading from the card works. Buttons do **not** go through `appevent_post`, which
     carries only class 0x03 and 0x04 events. The Fn handler gets its state table entry in A0, not the GUI state.
   - **The key driver has its own path (static):** its post is 0x6F1C2CA7, queue id at 0x603E60F0, and the message
     {flag, event, param} goes through the queue write 0x6F190232. Codes: OK 4, arrows 5 to 8, Fn 0xD (key name table
     0x6F369164). In one driver mode (0x6038983C = 1) it sends no arrow presses.
   - **Test 22 (camera, Dec 13): the input path works.** The probe hooked the queue write for about 230 s with no fault
     and nothing dropped from its log.
     - Buttons post to queue 6: press 0x0200xxxx, release 0x0201xxxx, param 0. Codes: OK 4, Up 5, Down 6, Left 7,
       Right 8, Fn 0xD, INFO 0x83, MENU 0x85, Play 0x87, half-press 0x100. The rear dial sends 0x02030041 (its
       direction was not checked).
     - **Claiming works:** with Fn's window open, the arrows and OK did nothing on the camera, a held RIGHT included.
     - The Fn handler does not run in playback or on the RAW Data Edit dialog, but Fn's key events arrive there too.
     - The driver mode read 0 throughout. The two UI words read 0 at every event, in live view, menu and playback alike,
       so they do not tell screens apart.
2. **Panel** with Look and Strength: **works (camera, test 24)**, loaded from the card; flashed and passing since test 28 ([04](04-camera-tests.md))
   (`plugin/filmlook/panel.c`, on `main`).
   **Failed flashed (test 25, Dec 13):** froze at a half-press after a strength change, then would not write to the
   card. Likely cause (the card, Dec 13): the settings save wrote while the camera was writing a photo. `FOVEA.CF0`
   (seq 3) and `PC134801.ORF`/`.JPG` carry the same 2 s timestamp; `chkdsk` finds that JPG's first cluster invalid and
   one lost 32 KB chain, nothing else. Not proven, and the log missing its later lines is not explained. Since `8a6e540`
   the plugin does not write (no saver task, old `CF0`/`CF1` not read, `filmlook.debuglog=on` logs for tests); test 26
   checks it. With a new blank card it mostly works (no
   freeze); live view was much slower after shooting (not compared with test 23), and Fn opened the panel in the menu
   levels above the tabs, so the screen test for menus misses them.
   Since `ac7096d` 0.7 s without a live view build also counts as a menu (test 27, passed). **Flashed, both fixes passed test 28 (Dec 14).** Its own code rather than a port: keys at the queue write, two lines drawn with
   `osdtext` by `osdname.c`, Look as the FILM LOOK row and Strength (0 to 100 per slot) saved by the cfg library.
   Live view rebuilds its curves continuously (test 9's counts), so a new strength should show at once. Fn opens it instead of stepping; `filmlook.panel=off` brings stepping back.
3. **More rows:** saturation, contrast, sharpness. The plugin does not write the card (test 25), so how edits are kept
   follows [next steps](05-next-steps.md), item 2.
4. **Later:** the 6-colour stage, warmth.

The shared part with 14 is the look file: define it once, so a look edited on the camera opens on the computer.

**Menu rows** were first set aside (a spare setting each, and the menu hides live view). They were asked for on
Dec 14: see the next section. The panel stays for changes while looking at live view.

## Menu rows for look, strength and grain on the first menu tab: feasibility

Asked Dec 14: add strength and grain to the menu like the look, and move all three from Custom Menu A to the first menu
screen. Read as **Shooting Menu 1**, the first tab after MENU. Static only; nothing built or tried on the camera.

**Verdict: feasible**, with the method that works for the FILM LOOK row (tests 11 and 12). Two parts are new and
untested: two more dormant settings, and editing the top menu's screens.

**The screens.** Custom Menu is screen 5 of the descriptor table (0x6F4A5F5C, 24 bytes a screen). Screens 1 to 4 are
variants of the top menu. Each has a first group with header 2065: Shooting Menu 1. The top menu's tabs are Shooting
1, Shooting 2, Playback, Custom, Setup (`menu_imgs/IMG_20261213_050821.jpg`), and the screens' five groups run in
that order (the third holds the slideshow's START, the fourth the Custom Menu's A to I).

| Screen | States | Rows in that group (setting ids) |
|---|---|---|
| 1 | 44 | 34, 2030, 175, 315, 14, 398 (6) |
| 2 | 50 | 34, 2030, 315, 14, 398 (5) |
| 3 | 34 | 34, 14, 398 (3) |
| 4 | 42 | 34, 175, 315, 14, 398 (5) |

Which shooting mode shows which screen is not traced. Editing all four puts the rows in every mode that uses them.
Three more rows make at most 9. Group 2032 has 9 items on all four screens, which suggests that 9 rows scroll; not proven.

**Settings.** Two more settings have 266's shape: a ready-made row with a blank label, its pop-up and current-value
elements, a value list [0, 1], an entry in the item to element table, on no menu screen, no constant get or set, and
the property id never used as a constant.

| Setting | Row element | Property | Proposed use |
|---|---|---|---|
| 266 | 589 | 0x9A21 | look (as today) |
| 281 | 683 | 0x9B11 | strength |
| 89 | 263 | 0x8C31 | grain |

These are the only two spares found with everything in place. A read by a computed id is not ruled out. If one fails,
264 is unused too but has no row element or value list, so its row would be built from nothing.

**Room.**
- **Menu data:** an estimated 15.0 KB of the 16.0 KB free at 0x6F338430, with the Custom Menu A row gone (four state
  tables with 6 more states each, state maps, three pop-ups, value elements). Tight. The next word that points into
  that 0xFF run is at 0x6F33C408, so it cannot simply grow. The 54 KB run at 0x6F1ACD04 has pointer-like words into it
  and is not cleared for use.
- **Value elements:** 18 new ones (look 7, strength 9, grain 2) of the 62 free ids.
- **Pop-up:** strength's 11 values (0 to 100%) is the most the copied layout takes.
- **Text:** the weakest point. Needed: 2 labels, 11 strength names, "1/3" and "2/3" (OFF and FULL exist as strings).
  Of the direct-printing run the look uses, 6 ids are left, so about 9 more unused text ids must be found, in the
  English and Japanese tables. Fewer strength steps would need fewer.

**What changes in the code.**
- `ep2fw/menurow.py`: screens 1 to 4 instead of screen 5 (Custom Menu A goes back to stock); `ep2fw/check.py` to match.
- filmlook: it knows the row by screen 5's 132 states and 266's value count; both change. Strength and grain come from
  `camera_info_get` / `set` on 281 and 89, as the look does from 266, in the panel and the hooks. The slot names are
  still rewritten.
- This covers both items of [next steps](05-next-steps.md) item 2: the two values become global, and the camera keeps
  them over power-off. Value 0 must mean the default (strength 100%, grain off), since a new or reset setting is likely
  0; so strength is listed 100% first.

**Built (Dec 14, `ep2-film`), passed camera test 37.** As above, with these choices: grain is named OFF, LOW, STANDARD,
HIGH (existing strings; the panel still says 1/3, 2/3, FULL), strength 100% to 10% and OFF. 12 new names went into
direct printing's strings, so no more text ids are missing. Menu data is 15,256 of 16,336 B, with 24 value elements.
The plugin's only change is how it recognises the row (screen 1 has 50 states).

**After test 37:** the rows work and are kept over power-off. The "value 0 first" assumption is wrong for grain: its
default and RESET value is 1 (LOW). The three settings have stock lock rules that grey them in ART and SCN; kept, and the
plugin does nothing in those modes. Its default is patched to 0.

**Order of work.**
1. Camera test 37: passed.
2. Plugin connected (Dec 14); camera test 38 passed (Dec 15).

## Live Control and Super Control Panel: feasibility

Asked Dec 14. Static only. Screens are entries of the same descriptor table as the menus (0x6F4A5F5C, 24 bytes each).

| Screen | Is | Items (setting ids) |
|---|---|---|
| 25, 22 states | Super Control Panel | 9, 175, 12, 14, 431, 24, 123, 2, 36, 27, 60, 202, 85, 10, 11, 84, 315, 2053, 364, 35, 398 (21) |
| 41, 13 states | Live Control | 175, 12, 2053, 431, 398, 14, 24, 9, 2, 36, 364, 123 (12) |
| 42, 13 states | Live Control, another mode | as 41 with 35 in place of 175 |
| 43, 10 states | Live Control, another mode | 35, 12, 2053, 431, 36, 14, 123, 9, 158 (9) |

175 is taken to be Picture Mode, so 41 is likely P, A, S and M (inferred; which mode shows which screen is not traced).

**Super Control Panel: not worth it.** Each of its 21 cells has its own up, down, left and right neighbours in the state
table: a fixed grid with no spare cell (that it fills the screen on the camera is from general knowledge, not checked).
Adding three means giving up three stock cells, or redrawing the grid (cell positions, sizes and neighbours).
pen-ep-mods did not change it either.

**Live Control: possible, clearly more work than the menu rows.**
- **Precedent:** pen-ep-mods 2.3 added a 13th row (Picture Mode) on the E-P1, then 2.4 removed it; no reason is stated
  ([live-control.md](https://github.com/Ilia/pen-ep-mods/blob/main/research_notes/E-P1%20art%20filters%20in%20PASM/live-control.md),
  read through a subagent). It is one row, for a setting that already had its icons. Three rows (15) have no precedent.
- **In favour:** it sits over live view, so strength and grain are judged by eye. It can use the same settings as the
  menu rows (266, 281, 89). Its states call the same handlers for every row and look the item up by id. Choice names
  are text elements, as in the menu (Face Detect, an on/off list like 266, has "OFF" and "ON").
- **To build, for each of screens 41 to 43 used:** one more state a row, the item list and row map, and an entry for
  each item in the column, title and choice tables (0x6F48F6DA, 0x6F486000, 0x6F4860EA). Code points at those tables
  (for 0x6F48F6DA: 0x6F395056 to 0x6F395076), so they must be moved and the pointers changed.
- **Not decoded:** how the row of choices is drawn. Stock items use icons there (new pictures are out of reach for now);
  whether strength's 11 text values fit and draw is the thing to settle first. The column also needs an icon for each row.
- **Unknown:** whether 15 rows fit or scroll.
- **Room:** the menu rows nearly fill their 16 KB. The candidate for more is 0x6F1ACD04 to 0x6F1ADDD0 (4.3 KB, no
  pointer into it, not proven unused; [pasm-route-a](artlooks/pasm-route-a.md)). pen-ep-mods planned 1.8 KB for one
  row, so menu rows and three Live Control rows on several screens may not both fit.

**Suggested order:** menu rows first. Then, if Live Control is still wanted, decode the choice drawing and try one row
(Strength) on screen 41. The Fn panel already gives live adjustment.

## Looks on photos already taken (RAW Data Edit)

**Works with no new code (camera, Dec 13): a RAW Data Edit gave the selected look, and the whole of it** (test 36,
Dec 14): the RAW of a RAW+JPEG shot (Portra, full grain, ISO 1600, Large Fine), developed again, gave a JPEG pixel for
pixel the in-camera one. Other looks and settings were not compared. Which pass mode RAW Data Edit runs is not traced.
The result is a separate JPEG; the ORF stays as it was.

### How to use it today

Pick the look first, then develop. With Custom Menu B > Fn FUNCTION at OFF, the quick way is:

1. In live view press Fn, set the look with LEFT and RIGHT (UP and DOWN for the grain), press OK.
2. Press Play and show a photo that has a RAW file.
3. Press OK, choose RAW Data Edit and confirm.
4. **Set the look back** before the next shot: it is the same setting the camera shoots with, for the picture mode set now.

Without the panel: MENU > Shooting Menu 1 > Picture Mode > right arrow on the mode set now > the Film Look and Film Grain rows, then steps 2 to 4.

- Needs the ORF. A look cannot be applied to a photo saved only as JPEG.
- With the mode dial on ART or SCN the plugin does nothing, so a develop there gets no look.
- Whether RAW Data Edit takes the camera's other current settings (Picture Mode, white balance) or the shot's own is
  not checked.
- Grain is the sensor's own noise let through, so a low-ISO photo shows little of it.

### Plan: LEFT and RIGHT on the Execute / Cancel dialog

The steps above are not intuitive (the author, Dec 13): the look is picked somewhere else. The author's choice (Dec 18):
pick it on the RAW Data Edit dialog itself, with LEFT and RIGHT. Planned; not built. This replaces the Dec 15 plan (Fn
steps the look in playback), which test 44 blocked.

    Play > photo > OK > RAW Data Edit > LEFT / RIGHT to the look > Execute

**Options weighed.**

| Option | For and against |
|---|---|
| LEFT and RIGHT on the dialog | **Chosen.** The pick is where it is used. Stock LEFT goes back, so LEFT has to be taken from the camera (MENU still goes back) |
| Today's way: pick in live view, then develop | Works, no code. Not intuitive |
| Fn in playback | The camera acts on Fn there (zoom frame, test 44) |
| Rear dial on the dialog | Stock left turn goes back too. It is in the key queue (0x02030041); direction and claiming not checked |
| A look row in the playback OK menu or a menu | New menu rows; menu data is nearly full |
| One RAW into several looks at once (as EPM2Mod's [ART BKT](https://github.com/cfu288/EPM2Mod/blob/main/docs/guide/art-bkt.md)) | Needs the develop started from code; not traced. Could be added to the dialog later |
| On the computer: the looks as `.cube` or XMP (`looklab cube`, `looklab xmp`) | No camera code. Not the camera's own rendering or grain |

**What is known.**

- The dialog (test 44 dump 19, both OSD16 buffers): a title bar, Execute and Cancel stacked at bottom right, a footer.
  OSD8 and OSD256 are empty, and the OSD16 area left of the two buttons is clear.
- Stock LEFT, and the dial turned left, go back to the playback OK menu (the author, Dec 18). RIGHT and a right turn: not
  reported.
- Keys reach the plugin on every screen, and a key can be kept from the camera (test 22).
- A develop takes the plugin's look, grain included (test 36). Which pass mode it runs is not traced.
- Fn's handler and live view builds do not run on the dialog (test 44).

**Open: telling the dialog from other screens.** This decides the work. Test 48: A also matches the erase confirm, so B
is next. A title colour check (7, not 3) would part those two only; other playback confirms have no dumps. If B stalls,
a fallback, untested: match only when the dialog was reached from the playback OK menu.

- **A. Screen pixels** (first try). Points on the title bar, the two buttons, the empty area above them and the footer,
  in the front OSD16 buffer. No letters, so the camera's language does not matter. The two button colours swap with the
  selection, so both are accepted. A first try of such points, on dumps 1 to 19, matched only dump 19 (Execute selected).
  The dumps have no erase confirm or other two-button dialog; those could look the same.
- **B. The dialog's state table**, found in Ghidra as `fn_release` was. Exact, and would show whether the stock dialog
  has LEFT or RIGHT handlers. More work. Take it if A matches another dialog.

**The GUI's screen tables (Dec 19, static).** Read from the firmware; the camera did not bear out their use for this dialog.

- The GUI's screens are the descriptor table at 0x6F4A5F5C (24 bytes: states, template, state table, p3, p4, flag;
  1 to 44). A state is 13 words: {next state, handler} for up, down, left, right, OK and back, then a constant
  (0xFFFF: none). Screens are opened by the table at 0x6F4EEDFC (24 bytes: screen, id, value, ...), 48 entries.
- Screen 34 (three states, p3 0x6F4A37CC, opened by id 0x8A5 from 0x6F3B6CB2, a node of the playback OK menu's flow)
  was taken to be this dialog. **Not confirmed**: its table makes RIGHT the same as OK, but on the camera (test 48)
  RIGHT on RAW Data Edit's dialog leaves it up and LEFT goes back.
- **The GUI's screen stack** (depth at 0x6038F5B4, p3 of level n at 0x6045843C + 4n) **does not hold playback's
  screens** (camera test 52: depth 0 on this dialog). The screen numbers above are from the tables alone; whether this
  dialog is screen 34 at all is not known. The stack did hold the shooting menus (Custom Menu's p3).
- No live view build ran during a develop (test 48's log: the count is the same from before it to its last pass),
  so dropping the pick at a live view build does not take it from the develop. Mode 9 has not appeared in any log.

**Built (Dec 19, `oly-film`), not on the camera.** As the design below, with these differences: the key hook applies
the pick itself; the lines are painted as the look tag is, over nothing else, and need nothing put back; strength and
grain read `100% GRAIN LOW` (STANDARD is `STD` there).

**Telling the dialog (after test 52).** From the screen buffer shown (register 0x9BE00038): the title bar, the two
buttons, clear above them, the footer (test 48's pixel test) and the letters "RAW" in the title's colour 7. The erase
confirm differs only in its title (colour 3, other text). The title is centred, so the letters are looked for along
their row; "RAW Data Edit" in other languages should match (only Japanese seen). Checked on the dumps of tests 44
and 48. Test 54 checks it on the camera.

**UI** (layout A, the author leans to it, Dec 18; not final; mockups in `flashtest/ep2/rawdialog-ui/mockup.png`, not in any repository).

                         RAW Data Edit

         <PORTRA 400>                 [ Execute ]
       100%  GRAIN LOW                [ Cancel  ]

     Back: MENU                              OK

- Two lines left of the buttons, centred on x 101: the look level with Execute, strength and grain level with Cancel.
  The panel's font and outline (`osdtext.c`); the longest name with its brackets (16 characters, x 4 to 198) fits.
- Up as soon as the dialog is, so the feature can be found. `< >` says LEFT and RIGHT change it.
- LEFT and RIGHT step CURRENT, OFF and the eight menu slots, in the menu's order, wrapping. It opens on CURRENT, or on
  the last pick until live view returns.
- CURRENT is the stock behaviour (asked by the author, Dec 19): the develop uses the current shooting settings, look
  included; the plugin overrides nothing. The first line says `<CURRENT>`, the second names the current look, or OFF.
- OFF develops with no film look, whatever the shooting look is. It and CURRENT leave the camera's other settings alone.
- OFF shows the first line only. Strength and grain are shown, not changed here (the panel changes them); at 0% the
  second line says so.
- UP, DOWN, OK and MENU stay the camera's, and so does the dial: its two directions log the same event (test 48). A
  left turn still goes back.
- Opening on the look the photo was shot with is for later: [18](18-look-in-exif.md).
- The photo behind changes to the pick: flashed (below).
- The text goes when the dialog does, with nothing left on the progress screen or the OK menu.

**Preview (asked by the author, Dec 19; built Dec 23; passed from the card, test 90, flashed with test 91).** While LEFT and RIGHT step the
pick, the photo on the dialog changes to that look (`plugin/filmlook/preview.c`; `filmlook.rawpreview=off` leaves it out).

- **A real develop, not a recolouring.** The JPEG on screen has the look it was shot with, so changing its colours would put one
  look over the other, and could not undo Tri-X. So the ORF is developed at screen size, with the plugin's own hooks giving
  the look, by the route the camera has for its Image Overlay preview ([ep2-port.md](../../ep2-port.md), Preview on RAW Data Edit).
- The first LEFT or RIGHT reads the ORF once, into a free raw frame. Each pick is then one develop into 3 blocks of the JPEG
  heap and one convert into the picture frame on screen, at the place where the camera's own last pass put the photo.
- A dialog that opens on CURRENT keeps the photo as it is and reads nothing. Stepped back to, CURRENT shows a develop with the
  settings as they are, which is what Execute makes, not the JPEG.
- The photo as it was is kept, and put back when the dialog goes without a new picture. Execute itself does not go through any of this.
- OK during a load or develop is kept from the camera until that step is over and the raw frame and the blocks are given back, so OK can
  take a second or two to act. The camera's own code never loads or develops two at a time (its replies are per caller and file
  reads go through one server, so it might be safe; not tried), and Execute needs the memory.
- With the debug log on, nothing is written to the card while the dialog is up and for 15 s after OK (2 s after MENU); the dialog then shows the preview's step or why there is none.
- A photo the camera shows turned (upright, or upside down) is developed at 960 x 720 and turned by the camera's own function before it goes on
  screen; which way, the plugin has seen in the camera's own turn pass (flashed with test 93, Dec 23).
- Only the name changes, as before, for a photo that is not 4:3, without a free raw frame or heap room, or
  when a step fails. The log says which.
- Not shown: the grain, and fine detail (the preview is small). Art filters and picture mode 0x43 (as mode 9) may differ from Execute:
  the overlay's develop turns them off or changes them.
- On the camera: about 1 s for the first look, 0.3 s for each next one. MENU draws the photo again by itself.

**Design.**

- The hint is up as soon as the dialog is. That needs a task that looks at the screen.
- Test and draw on the buffer on screen only (VSC+0x38): the other can be stale (test 48).
- LEFT and RIGHT are claimed only while the dialog is up. UP, DOWN, OK and MENU stay the camera's. The list includes
  CURRENT (no override, the default) and OFF. Strength and grain stay as set; the panel changes them.
- The pick is held in the plugin's memory and used by the still build. Setting 266 is not written, and the next live view
  build drops the pick. So a look picked in playback does not stay for shooting (the author, Dec 15), also when the camera
  is switched off in playback.
- The name is drawn through `osdname.c`, which must skip the rules that take text off on menus and dialogs (`osd_menu`,
  the mode box).
- The text goes in the OSD16 layer, left of the buttons, clear of every point the pixel test reads. `osdname.c` needs
  these two places.
- The `queue_send` hook and the task now start only with the panel (`panel_start`); here they must start with
  `filmlook.panel=off` too.
- With the mode dial on ART or SCN the plugin applies no look: no hint and no claimed keys.

**Steps.**

1. **Stock keys** (done, Dec 18): LEFT goes back. The author chose to take LEFT anyway; MENU is the way back.
2. **Probe, log only** (camera test 48, `plugin/rawprobe`, `flashtest/ep2/48-rawprobe`, from the card; ran Dec 19):
   **failed**, the erase confirm matches too ([04](04-camera-tests.md)). Next: the dialog's state table (B below), in
   Ghidra. What it was: Each button press and dial turn logs what the pixel test (`osdtext_raw_dialog`) says of both OSD16
   buffers; Fn saves the screen. Pass: only the dialog matches, with either button selected, and no live view build runs
   on it. It also logs the pass modes of a develop, and each change of the test on the
   buffer on screen: no match may show on the progress screen, and UP and DOWN must not make it flicker. On dumps 1 to 19 of test 44 the test matches only dump 19.
3. **Look pick and hint**, from the card, with the simulator tests first (match and no match on the dumps, claimed keys,
   the pick dropped at live view). Camera: develop one RAW in CURRENT, two looks and OFF, the next live view shows the old look,
   the dialog's own redraw (UP, DOWN) leaves the hint. Compare one develop with its in-camera JPEG.
4. **Flash** and repeat the camera test.

## Who has done it

Found by web and GitHub searches on Dec 13, 2026, then README and doc pages. Not exhaustive; nothing was downloaded
or run; "camera-tested" is each author's claim. **No in-camera editor for the E-P2 was found.**

| Project | Camera | In-camera editing | Licence |
|---|---|---|---|
| [fovea](https://github.com/leanderkuehnel0/fovea) (local copy, code read) | E-PL3 | Fn panel: look, strength, warmth, grain; arrows | MIT |
| [caduceus-ep7](https://github.com/cakelesscoder/caduceus-ep7) | E-P7 | Full editor on the stock colour wheel: film, saturation, hue, light, effects; saves to the card | Apache-2.0 |
| [caduceus-om3](https://github.com/androidfanman/caduceus-om3) | OM-3 | On-camera colour editing (description only read) | Apache-2.0 |
| [om10mi-mods](https://github.com/Meghnus/om10mi-mods) | E-M10 | 12-sector per-look editor | Apache-2.0 |
| [oly_fw_analysis](https://github.com/fishcu/oly_fw_analysis) | PEN-F | HSL editor on the stock wheel | Apache-2.0, with exceptions |
| [EPM2Mod](https://github.com/cfu288/EPM2Mod) | E-PM2 | [Designed, paused](https://github.com/cfu288/EPM2Mod/blob/main/experiments/2026-11-18-look-editor/NOTES.md). Looks load from the card | MIT |
| [pen-ep-mods](https://github.com/Ilia/pen-ep-mods) | E-P1, E-P2, E-P3 | None. E-P1 loads looks from card files | MIT |
| [ep1-film-mod](https://github.com/MrJoshMurray/ep1-film-mod) | E-P1 | None found | MIT |
| [epl2-mod](https://github.com/citymacro/epl2-mod) | E-PL2 | None: focus peaking only (README) | not checked |
| [recipe-lab-sony-pmca](https://github.com/voxivoid/recipe-lab-sony-pmca) | Sony | Recipe editor on the camera, stock settings only, as a camera app | GPL-3.0 |

The newer-body editors sit on a stock 12-colour wheel screen that the E-P2 does not have, so their code is unlikely to
transfer. fovea's panel is the one to port.
