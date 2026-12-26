# Looks in the Picture Mode menu

Dec 26, 2026. Asked by the author: the looks in the Picture Mode menu as on the XZ-1, the Fn panel changing only the current
picture mode's look, and no strength setting. **Built (Dec 26); passed from the card
(test 95) and flashed (test 96).** The firmware facts below are read from the 1.3 image, unless a test is named.

**In short:** feasible, by the XZ-1's way ([its menu](../xz1/11-menu-map.md)). The E-P2 has a page for each picture mode too, made of
the same tables as Shooting Menu 1, which the project already edits. One function runs such a page from opening to closing, and the
settings block has the same free tail that keeps the XZ-1's choices.

## What the camera will do

- **MENU > Shooting Menu 1 > Picture Mode > right arrow** on Vivid, Natural, Muted or Portrait: two more rows below Contrast, Sharpness and
  Saturation, **Film Look** (OFF and the looks of the list) and **Film Grain** (OFF, LOW, STANDARD, HIGH). Each mode has its own.
- The three rows in Shooting Menu 1 go away.
- **Fn panel:** two lines, look and grain. They change the current picture mode only.
- **Strength is gone:** a look is always at 100%.
- i-Enhance, Monotone and Custom stay as Olympus made them: no look, no grain, no tag, and Fn does not open the panel. ART and SCN as today.

## Decisions

The first two are the author's (Dec 26). The others were taken here so that work can start; the author may change them.

| Question | Choice | Why |
|---|---|---|
| Grain in the Fn panel | Stays, for the current mode | The author |
| Looks in the list | The up to eight that `FILMFX.CFG` names; without the file, all 25 | The author: as in the [GF1's plan](../gf1/16-card-looks.md). See "The list" below |
| First values | Vivid Velvia, Natural OFF, Muted Portra 400, Portrait Gold 200; grain OFF | The XZ-1's pattern. They count only until something is picked in the camera; one that is not in the list is OFF |
| Base of a look | Natural, gradation Normal, whatever mode picked it | As on the XZ-1: the looks were made for Natural. High Key and Low Key give way to the look, Auto stays. A look without its own contrast, sharpness or saturation gets 0, not the mode's |
| Kept over power-off | A record of ours in the settings block's tail | As on the XZ-1, but by the look's id, and without its rule that an edited file wins |

### The list

- **`FILMFX.CFG` names up to eight looks**, with the lines it has today: `filmlook.slot1=Portra400` to `filmlook.slot8=AcrosR`. Read at switch-on. A card file of today goes on working, and so do
  looks of your own (`FILMFX.LKS`) and the look editor's "Write FILMFX.CFG".
- **No card, no file, or no good slot line in it: every look of the image**, 25 and OFF, in the order of `looks/index.json`. A look from `FILMFX.LKS` stands in the place of the one it replaces.
- With slot lines, only the looks they name. New against today, where a slot without a line got its default look: the defaults of the eight slots go away.
- **The file does not say which mode has which look.** That is picked in the camera alone, so the two cannot disagree.
- One list for all four modes, in the menu, the Fn panel and RAW Data Edit.
- **A choice is kept by the look's id, not by its slot,** so another list or order never turns it into another look. If the list no longer has the look, the mode shows OFF and has none;
  the choice stays kept and is back with a list that has it, until something else is picked.

## What was found (static)

### The pages

Right arrow in the Picture Mode list runs 0x6F3E5CB7, which opens a page by the table at 0x6F4EEDFC (24 bytes a record: screen, setting, value).

| Mode | In the menu | Setting 175 | Work block +0x25 | Screen | Rows now | Last word of its states |
|---|---|---|---|---|---|---|
| Vivid | 0 | 1 | 0 | 11 | 183, 184, 185 | 0x6F |
| Natural | 1 | 2 | 1 | 12 | 186, 187, 188 | 0x70 |
| Muted | 2 | 3 | 2 | 13 | 189, 190, 191 | 0x72 |
| Portrait | 5 | 4 | 3 | 15 | 283, 284, 285 | 0x76 |
| Monotone | 3 | 5 | 4 | 14 | 192 to 195 | 0x71 |
| i-Enhance | 7 | 7 | 1 | 16 | 433 to 436 | 0x77 |
| Custom | 6 | 6 | 1 | 17 to 22, by its base mode | 313 and others | 0x78 to 0x7D |

- **Setting 175 is stored with other numbers than the menu uses.** The menu's are the codes at 0x6F4D44E8, the stored ones the rows at 0x6F4D2F2C. The table of pages has the menu's; `camera_info_get`
  and the image code have the stored ones, which the map 0x6F3105B0 turns into the work block's, 6 and up into 1. Found when the camera's own menu code ran in the simulator.
- `camera_info_set` takes setting 175 as a pointer to such a row, for it stands for 175 and 59 together.
- Each of the four pages has 7 states and 3 rows. Pages with 6 rows exist (screens 21 and 22), so 5 should fit.
- **What draws a row is in a list apart** (found after camera test 94, where the two rows took the cursor but were not drawn). `FUN_6f394ee6` draws a page: five rows at fixed places, each looked up by its setting in a list
  `{u16 setting, u16 element}` up to `{2000, 0}`. The code has each list's address (Vivid 0x6F48F47A, Natural 0x6F48F48A, Muted 0x6F48F49A, Portrait 0x6F48F4D2); a row not in it is drawn as nothing.
  The lists lie back to back, so the plugin turns the ends of six of them into its two rows, and the look-up runs on into the next list for the other one. Data only.
- **Row to copy:** EFFECT on screen 16 (states 4 and 8). Contrast and the like use other list handlers (0x6F3BA448, 0x6F3BA494), for numbers.
- All these tables are in 0x6F371000 to 0x6F4EF77C, which is in RAM when the plugin starts. So **the plugin can add the rows itself**, and a card run
  can test them without a flash.

### One pair of settings for four pages

Eight rows would need eight unused settings; there are three (266, 281, 89). So 266 (look) and 89 (grain) become **edit registers**: they
hold the values of the page that is open, or of the current mode when none is.

- **`FUN_6f40b95e` runs a page from opening to closing** (setting in D0, 175 for these). A hook around it loads the page's values before,
  and puts the current mode's back after. Its first 5 bytes (`43 0c 08 4a 04`) are three whole instructions with nothing relative to the address.
- **The page's mode is not the current mode.** It is the highlighted one, whose value the menu holds as pending.
- **The trap:** the menu works on copies of all settings, so the hook has to change them all, or OK gives one mode another's look:
  - the setting itself, by the camera's own write (`FUN_6f3bcfcd`), which also keeps a second value of each setting under tag 0x8B54;
  - the menu's copy at 0x60455498, 4 bytes a setting, and that of the second value at 0x60455CA8 (`FUN_6f3c3a7c`, `FUN_6f3c3afa`: filled when a list first opens).
    OK on a page (0x6F40BF09) writes the first one back for every row. Another way out (result 1, `FUN_6f3bdf92`) refills the copies from the settings.
- **A choice** always ends in `camera_info_set` (0x6F3BDC1D), from OK in a list and from OK on the page. A hook there (first 5 bytes `f1 e6 83 1f 8c`, four whole instructions) gives a
  write of 266 or 89 to the open page's mode, or to the current mode if no page is open. The registers are never compared or polled for choices: after a change of
  picture mode they still hold the old mode's look.
- OK on a page writes one more number after the rows, the group's (2000), which is no setting. So a page does not change the picture mode. A write of 175 through the same hook reloads the registers.
- OK on a page writes every row back, changed or not. A write of the value the register already has is therefore not a choice: else OK would replace a kept look that is not in the list with OFF.
- The builds never read 266 or 89, nor do the tag, the RAW dialog and the panel: all take the look and grain from the plugin's table.
- **Grey rows:** 266 and 89 have the lock conditions 4, 10, 11, 13 and 14. The stock rows of these pages have the same and 9, 16 and 18 (not decoded), so ours are never grey where those are not.

### Room for a list of 26

The list is made by the plugin at switch-on, in its own memory, since its length depends on the card. The tables that point to it are all in RAM: the value list (0x6F4D578C), the value shown in the row
(0x6F48EAB8), the pop-up (element 590 in the table at 0x6F487FF0) and the text table, which the plugin writes today.

| Needs | For 25 looks and OFF | There is |
|---|---|---|
| Values in one list | 26 | The menu keeps a mark for 30 (`FUN_6f38a44a`), and drops any further one safely |
| Elements for the value in the row | 26, and 4 for the grain | 62 that point at the empty list. Code that computes ids in 3980 to 4030 is not ruled out |
| Texts | 25 names and 2 labels | 21 in use today, 11 of them for strength. So 6 more: 560 to 565 (A7 to B2), paper sizes of direct printing that no element draws and no code names. A use through a table is not ruled out: then printing's list would show a look's name |
| Pages of five in the pop-up | 6 | 3 passed test 12. The longest list in the firmware has 20 values (element 194) |

- The names' records go into the plugin's memory too, as the runs in the image are too short for 25 of them. The text table gets their uncached addresses (0xAF...), as its own have.
- A pop-up of 26 values, six pages, draws right (test 95).

### Where the choices are kept

The same block as on the XZ-1, with the same rules.

- In RAM at 0x603D5FF8, 0x10000 bytes, its copy in flash at 0xAFFDA000, its defaults at 0x6F2E1910: 560 tags, **used up to +0x6A26**. Picture Mode (tag 0x9481) and 266, 281 and 89 are in it.
- `FUN_6f1bfb36` saves: it compares the whole block with the copy and, if anything differs, sums and writes all of it. So a record at +0xFF00 (0x603E5EF8) is saved with it.
- Three words in the image have values inside the tail (0x603DDD0E, 0x603E085C, 0x603E1CBC). They may be chance bytes, which was not
  traced. None is in the last 256 bytes before the record or behind it (a test looks).
- Loading takes the whole block back (`FUN_6f1bfa9c`). Saving, losing the RAM and loading again pass in the simulator with the camera's own code (`tests/test_kept.py`).
- **If it fails:** 281 is free now, and 266, 281 and 89 together have exactly the 24 bits that four modes need (4 for the look, 2 for the grain). That keeps slots, not ids, and the
  registers need another place, so this is the second choice.

## Steps

1. **Done. The record** (`plugin/filmlook/kept.c`), after `plugin/xzlook/saved.c`: a mark, for each mode a number made from the look's id and the grain, and a sum. The XZ-1's keeps look numbers and the file's own choices, so the E-P2
   gets its own file and layout.
2. **Done. Look and grain by mode** in `plugin/filmlook/main.c`. The hook on `camera_info_set` came with it, so today's two rows in Shooting Menu 1 show and set the current mode's look and grain. Their list had
   eight places until step 4.
   - A table of four modes in place of `fl_menu` and `fl_grain`, filled from the record, or from the first values if there is none. The list comes from `filmlook.slot1` to `.slot8`, or is all looks; the slots' defaults become "none".
   - **The mode of a pass:** the builds and `fl_nr` have the work block. `fl_toning` has only ctrl, so the build leaves its look for the upload of the same pass, as `xl_built` does.
     `fl_grain_level` runs before the still is built: it takes setting 175. It must not follow ctrl+0x3C as the XZ-1 does: seven callers leave rubbish there, and that froze the camera in test 79.
   - No look while setting 175 is Monotone, Custom or i-Enhance, since those may look like Natural in the work block.
   - With a look the builder sees Natural and gradation Normal, and the bytes go back after it, as `xl_build` does. The 6-colour stage reads the same byte, inside the still builder we hook
     (`FUN_6f1ff91f`, `FUN_6f1ff97f`), so it follows. The live view builder (`FUN_6f1fe82f`) calls the same functions. What the camera compares with to skip a table is written inside the builder too
     (`FUN_6f1feed5`), from the bytes it was given, so nothing of a look stays when it goes OFF.
3. **Done. Strength out**, in the same change: `fl_strength`, `fl_blend`, the scaling of tone, warmth, curve and toning, the tag's condition, the panel line (so the panel has its two lines and follows the mode), the RAW dialog and the EXIF text (`Portra 400 Grain Low`).
   Setting 281 is left alone, so the fallback image still finds it.
4. **Done. The page rows** (`plugin/filmlook/pages.c`): longer copies of the four pages in the plugin's memory, the list of looks of any length with its pop-up, elements and names, and the hook on `FUN_6f40b95e`. These pages draw their rows in a style of their own (another value field, other places and
   colours than Shooting Menu 1), so both rows are made after GRADATION on Custom's page (elements 1903, 1908, 1909) and their pop-ups after PICTURE MODE's there (1890). Every stock
   word that matters is compared first, and nothing is changed if one differs; then the image's list of eight stays.
5. **Done. The panel** (`panel.c`), and the fix for an invisible one: if the task that draws it does not start (never seen on the camera), the panel is left out. Fn then steps the current mode's look, and the camera keeps OK
   and the arrows, so RAW Data Edit has no pick then either. A start with that task refused is in the simulator test.
6. **Done with step 2. RAW Data Edit** (`fl_raw_text`; `preview.c` needed no change): CURRENT is the look and grain of the picture mode set now. A picked look takes that mode's grain, and none in a mode without looks.
7. **Done. The image** (`olyfw/menurow.py`, `olyfw/check.py`): only the labels, lists, pop-ups and names of 266 and 89 stay. The menu's screens are stock in it, so Shooting Menu 1 is the camera's own again and the rows are there only while the
   plugin runs. The plugin knows the image by the value counts of 266 and 89. The image before it (test 93) has the same, so the plugin runs from the card on it too: its three rows are then still in Shooting Menu 1. The
   simulator test runs on that image too.
8. **Done. Docs**, in the same commit: `README.md` (features, pictures, the attribute table if it names strength), [15](15-in-camera-editor.md), [17](17-look-tag.md), [18](18-look-in-exif.md), and `git grep -i strength`.
   Strength in the look editor's matrix and in the grain texture is something else and stays.
9. **Later, if wanted:** Film Grain grey while the look is OFF, as on the XZ-1 (the lock rules at 0x6F411DD8); more than eight slot lines.

## Tests

**Simulator** (`tests/test_pages.py`, passes), with the camera's own menu and settings code around the rows: every page fills with five rows; a choice lands in its own mode; **opening another mode's page and leaving it
by OK, by MENU or by a half-press changes no other mode**; a new picture mode brings its own look; a picked value goes back on MENU; lists of 1, 8 and 25 looks, walked to the end and round; for eight, the pop-up is the image's in every place and number; the same on the image on the camera now (test 93); with another list or order each mode keeps its look, a look not in the list is OFF, survives OK on its page and comes back with the old list; a table that differs is left alone. The camera's own function draws all five rows of each page, and the pages of Monotone and i-Enhance as before. Not covered: how it looks on the screen, the grey rows (their rules are stand-ins), and what else the camera does around a page.

**Camera, first from the card** (test 94 stopped at check 2; test 95, `flashtest/ep2/95-five-rows`, is a shorter list without the log and passed: not in it are 1's log, 3, 5 and the change of file in 6; `FILMDEV.BIN` on today's image; its three rows in Shooting Menu 1 are still there then, Strength does nothing, and the other two show the current mode):

1. The log's work block number for all seven picture modes, live view and still, and in iAUTO, a movie and a RAW develop: does the tag name the look the picture has? It checks the table above.
2. The rows on the four pages; five rows on the screen, alike in style; names whole. On today's image FILM STRENGTH's row is still there and, with nine looks or more, shows look names, since the list takes over its texts;
   the two other old rows are drawn in the pages' style. Neither is a fault.
3. One look in all four modes, same scene: Vivid, Muted and Portrait match Natural. Natural with the look matches the plugin of test 93.
4. A different look and grain in each mode, a photo of each, then the same after power off and on. One run where only our choice changed before power-off.
5. A look on, then OFF, in Vivid: as a photo without the plugin. RESET, and a Myset recall: which looks are left, and do the rows say so?
6. Without `FILMFX.CFG`: all 25 looks on six pages, each name right and whole, the cursor and the arrows on the last page, and the last look in a photo. Then another file: its looks in the menu, the panel and RAW Data Edit; a mode whose look is gone shows OFF, and has it again with the first file.
7. Fn in each mode: only the current one changes; nothing opens in i-Enhance, Monotone and Custom.
8. RAW Data Edit with CURRENT and with a pick; EXIF text; tag; a half-press right after a change (test 25's freeze).

**The flash** (test 96, `flashtest/ep2/96-looks-by-mode-flash`) passed, with check 3 (one look in Natural by the old plugin and in Vivid by the new one: the same picture) and the change of file in 6.
Not done on the camera: RESET, Myset, and the log's numbers in 1.

## Risks

- **The menu's copy of the settings** has more readers than were traced. The simulator test of leaving a page by OK and MENU is there for this.
- **Going back to an older image** is safe: it reads 266, 281 and 89 as before (266 and 89 hold the current mode's last values, and a 266 above 8 counts as OFF there) and ignores the record.
- **RESET** (`FUN_6f3c3e7e`) writes every setting's default straight into RAM, past `camera_info_set`. The plugin puts the current mode's choice back into 266 and 89 within 0.1 s, so the looks outlive a RESET.
  A Myset recall was not traced; the same check covers it, unless it goes through `camera_info_set`: then an old 266 or 89 in it counts as a choice.
- **Two sources for the mode:** the builds go by the work block, the tag, the panel, the RAW dialog and the grain texture by setting 175. In iAUTO, a movie or a develop they could differ.
- RAW Data Edit should take the picture mode set now, not the shot's: `docs/ep2-port.md` has its record filled from the camera's settings. Read from the code only; camera check 8 above shows it.
