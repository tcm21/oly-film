> **Record**, not kept up to date. The addresses still hold; paths and commands are of their day.
>
> Moved from the E-P2 project's old notes (`menurow/README.md`, kept in `docs/notes/ep2/menurow/`) on Dec 13, 2026, unchanged. Relative links and script names in it refer to that tree (the menu scripts are now `olyfw/menurow.py` and `olyfw/check.py`).

# A FILM LOOK row in the Custom Menu: E-P2 map (Dec 13, static)

**Since Dec 14 the rows are in Shooting Menu 1** (`olyfw/menurow.py`, camera test 37 passed); Custom Menu A is
stock. The map below is of the Custom Menu row that passed tests 11 to 14. What changed:

- **Screens:** 1 to 4 of the descriptor table (0x6F4A5F74, 24 bytes a screen), the variants of the top menu. Three rows
  go at the end of each one's first group, with 6 more states a screen (44, 50, 34, 42 become 50, 56, 40, 48).
- **Settings:** 266 the look (row 589), 281 the strength (row 683), 89 the grain (row 263). All three rows existed in
  the firmware with a blank label and two values; no code is known to use them.
- **Values:** strength 100% to 10% and OFF (value 0 is 100%); grain OFF, LOW, STANDARD, HIGH.
- **Defaults:** two identical tables of `{u16 value, u16 0}` a setting at 0x6F490CCC and 0x6F4CE560. 266 and 281 are
  0; 89 was 1 (RESET gave grain LOW, test 37), patched to 0 in both. That RESET reads these is **not camera-tested**.
- **Locks:** a setting's row is greyed when one of its conditions holds. The rules are 270 records
  `{u32 setting, u32 conditions, u32 count}` at 0x6F411DD8; a condition is one byte that indexes the function pointers
  at 0x6F411744; the loop at 0x6F3852E0 stops at the first that returns nonzero. Read from the code: 10 is setting
  169 = 1 with 410 = 1 (ART), 13 is 169 = 1, 410 = 0, mode (35) not 14 (SCN), 11 is the movie art modes (35 in 78-83,
  87, 88), 14 is mode 14; 4 reads UI state and is not decoded. 266, 281 and 89 keep their stock [4, 10, 11, 13, 14],
  so the rows are greyed in ART and SCN, and filmlook does nothing there (`fl_mode_locked`).
- **Names:** direct printing's strings, texts 291 to 293, 295 to 310 and 312 to 313.
- **Elements:** 24 free ids (1236-1241, 538, 539, 3980-3995). Code that computes ids in 3980-4030 is not ruled out.
- filmlook knows the rows by screen 1's 50 states and setting 266's value count. It reads 266, 281, 89, 169 and 35.

pen-ep-mods added a PEAKING row to the E-P1's Custom Menu A by re-enabling a dormant setting (their
`research_notes/E-P1 focus peaking/menu.md`). Every structure that edit touches has a matching one on the E-P2 1.3.
`map.py` asserts the stock bytes of the sites below on the E-P2 image (all pass).

**Passed on the camera (Dec 13, test 11):** the image with OFF / PORTRA / VELVIA / TRI-X (commit history has that
`build.py`).

**Passed on the camera (Dec 13, test 14):** `build.py` now writes `flashtest/ep2/13-fnstep`: the same menu data with the plugin that
steps the row from the Fn button.

**Passed on the camera (Dec 13, test 13; see [camera tests](notes/ep2/04-camera-tests.md)):** `build.py` now makes a firmware with everything flashed: the row with OFF and eight
slots (two pages), the filmlook plugin inside the image at its run address 0x6F4F0000 (copied to RAM at boot by the
FLASH loader, fovea `cameras/ep2/arch/loader/flash.toml`), so the card needs no `FILMFX.BIN`. The eight name records are 22
bytes each, back to back, and the plugin rewrites them with the slots' looks (`FILMFX.CFG`). `check.py` checks that
image. Card steps: `flashtest/ep2/README.md`, test 13. The bullets below describe test 12's 15-entry list; the pop-up, name
run and value elements work the same way with 9 entries.

**Passed on the camera (Dec 13, test 12):** `build.py` then made the row with OFF and 14 looks on three pop-up pages, and
`check.py` walks every page.
- **Pop-up:** the paged form of element 807 (AF AREA, 11 entries, five a page): frame 62, two sets of cursor records,
  page size 5 in every record, page arrows 52. The list state keeps MF ASSIST's handlers, which are the same as those
  of the paged list of setting 14 on screen 2 (only the state numbers differ). 15 entries is above the 11 of AF
  AREA, the largest list of this kind found attached to a menu row (element 194 has 20, but no row was found that
  attaches it).
- **Names:** texts 295-309, direct printing's print style and paper size names. A name takes 2n+6 bytes and several
  Japanese strings are too short alone, so the 15 records are packed into the run those strings occupy and each table
  entry is repointed (English 412 B, Japanese 350 B, 258 used). 295-304 are drawn by no element and 305-309 only
  through the alias entries 247-251, so printing's lists would show these names.
- **Value elements:** 593, 1236-1241, 538, 539, 3980-3984. Code that computes ids in 3980-4030 has not been ruled out.
- **Not in the list** (11 of fovea's 25 looks): Reggie Portra, Ultramax, Reggie Superia, Rose Matte, Coral Haze,
  Nineties, Cold Static, Teal Orange, Bleach, Aerochrome, Ortho.

filmlook reads setting 266 with the settings get at 0x6F373A3A when the Custom Menu has 132 states. Card steps:
`flashtest/ep2/README.md`, test 12.

## Sites

| Part | E-P1 1.4 | E-P2 1.3 |
|---|---|---|
| Custom Menu screen descriptor (states, template, state table, p3, p4) | 0x6F477924, 129 states | 0x6F4A5FD4, **130** states, 0x6F49C4B4, 0x6F49A6B4, 0x6F49C5A8, 0x6F49C4E4 |
| State map (template +0x28) | 0x6F46E678 | 0x6F49C11C |
| Group A record {header, items, n, flags} | 0x6F46E898, 7 rows | 0x6F49C340, 7 rows (items 36 258 259 119 269 55 419) |
| MF ASSIST row state / its list state | 15 / 78 | 15 / 78 (p3 has 15<<16\|419) |
| Dormant setting | 264 (prm 0x9A21) | **266** (prm 0x9A21); in no group of any of the 7 screens |
| Value list record | 0x6F4A5070 | 0x6F4D578C, values [0,1] at 0x6F4D0226 |
| Op-52 (current value -> element) entry | 0x6F4612A0 | 0x6F48EAB8, list 0x6F48DCD0 |
| Element pointer table | 0x6F45AA0C | 0x6F487FF0, 4846 entries |
| Row / pop-up / current-value / value elements | 587 / 588 / 589 / 590, 591 | 589 / 590 / 591 / 592 (OFF), 593 (ON) |
| Pop-up layout template (3 entries) | element 603 | element 605 |
| Free element ids | 536, 537, 1239-1244, ... | 62: 538, 539, 1236-1241, 3980-4030, 4112, 4114, 4123 |
| GUI id -> text index | g - 56 (87 <= g < 730) | g - **58** (89 <= g < 749), 0x6F555FB3 |
| English text table / label and value strings pen reuses | 451, 422 | block 1 0x2CAC3C (16 B entries, RAM 0xAFBF4660 + offset); 465 "EYEPIECE SHUTTER", 436 "DIAL MENU" |
| Japanese text table, same text numbers | (not patched by pen) | block 1 0x299CE4 - 16*277 (RAM 0xAFCA1E60 + offset); 465 "アイピースシャッター", 436 "ダイヤル MENU", 513 "MFアシスト" |

## The edit, on the E-P2 (as their stage B)

1. New data in free space 0x6F338430-0x6F33C400 (16 KB, all 0xFF, no pointer into it): state table with two more
   states (132 x 52 = 6,864 B), state map, group A items and flags (8), p3, p4, the value list, the op-52 list, the
   value elements and the pop-up.
2. Point the descriptor, template, group A record, value list record, op-52 entry and element table at them.
3. Row element 589: label GUI 749 (blank) -> the label string.

No code in the menu. The plugin reads the setting with the get by id (0x6F373A3A, `call ...,[d2,d3],12`, id 266) and
picks the look. The new data ends below 0x6F33A520. It is inside the from-boot copy (up to 0x6F371000) and outside the
zeroed ranges. No word in block 0 points into 0x6F338420-0x6F338430; the side chat's note calls 0x6F338429, where the
0xFF run starts right after a function's `retf`, referenced, and no such pointer was found.

## Open

- **Setting 266 looks dormant.** No `mov 266` in d0 or d1 is followed by a call to the settings get (0x6F373A3A) or
  set (0x6F373A81), as with the E-P1's 264; the same scan finds the users of MF ASSIST's 419. **265 is read** (a get at
  0x6F3EF085), so it is not a spare. A read by a computed id is not ruled out, and saving at power-off is assumed.
- The get by id works from the plugin task, 3 s after its start (test 11).
- **Size of the list.** Elements are not the limit (62 ids point at the empty list; 27 values need 25 new value elements plus
  the pop-up). Code that computes ids in 3980-4030 has not been ruled out.
  The pop-up shows 5 entries a page; their longest was 12 (in Picture Mode). 27 is untested.
- **Names.** Each entry needs a string id. Ids cannot be added at or past 749, so existing strings are reused.
  Element 3896 draws 465 and element 2971 draws 436, the same single-element pattern as the E-P1's 451 and 422,
  which they judged unused (inferred). 70 English strings of 8 or more characters are drawn by no element; code may
  still use some.
- **Language.** Japanese menu text is UTF-16 too, under the same text numbers, so an English-only patch is what
  shows nothing in Japanese menus (test 6). A block 1 patch must cover each language shown; the plugin could instead
  rewrite the loaded table's entries in RAM, as their SD look loader does. A record is {length, style, UTF-16}, several
  in a row for mixed scripts (Latin style 1, kana 0x22). Not tried on the camera.
- Screens 6 and 7 are reduced Custom Menus (58 and 127 states); the row would be absent there. When they are used is
  not known.
- Recovery: the edits are block 0 data read when the menu opens; the card updater runs before that. Not checked beyond
  what [04-camera-tests](notes/ep2/04-camera-tests.md) showed for code.
