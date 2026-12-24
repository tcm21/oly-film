# XZ-1: the menu and the buttons (static, Dec 24, 2026)

Read on the PC from firmware 1.5; **nothing here has run on the camera.** `tools/xz1/menu_map.py` prints the pages, settings, values and names from the image. Names of functions are ours.

**In short:** the XZ-1's menu is not the E-P2's (no screen descriptors, no 52-byte states). One table holds every row, with a pointer to the function that reads its value and one to the function that
stores it. The table is data in RAM, so a plugin can add a row while the camera runs: no change to the menu data in the image, as the E-P2 needed.

## The table

`0x6F43281C`, 219 items of 40 bytes, ended by id 0. It lies in the section `USTART1` copies to RAM (0x6F03B000 to 0x6F4B5E0C).

| Offset | What |
|---|---|
| +0 | item id. `FUN_6f12c6a2` finds an item by walking the table; the first with the id counts |
| +4 | the camera setting it stands for (0xD6 Picture Mode), used for greying; 0xFFFFFFF1 = none |
| +8 | kind: 2 page, 5 pop-up list, 12 sub-page, 4, 6 and 8 actions, 7, 9, 10, 11 and 13 own screens |
| +0x14 | the list: `{u32 value id, u32 value}` ended by 0x1000 or 0; for kind 2 `{u32 item, u32 setting, u32 flag}`, for kind 12 `{u32 item, u32 setting}`, ended by 0 |
| +0x18 | get: A0 = u16 to fill with the value id shown now |
| +0x1C | set: A0 = pointer to the u32 value chosen |

- **OK on a value:** `FUN_6f12c7bf` looks the value id up in the item's list (50 entries at most) and calls the item's set.
- **The settings:** the menu's functions use an object (`FUN_6f15a164`; its table +8 get, +4 set, +0x14 "may be changed"). Below it: `camera_info_get` 0x6EDDE447 and its set, **0x6EDDE499**.
- Two items repeat an id that comes earlier, so nothing finds them: 0x6F434964 (0x61) and 0x6F434A2C (0x23). They could hold new rows.

## The pages

- Camera Menu (0x0F): Reset, **Picture Mode (0x18)**, WB, image quality, flash, bracketing, Digital Zoom, Image Stabilizer, converter, AF Illuminat., Rec View, Info Off, Panorama, Pic Orientation.
- Movie Menu (0x10), Playback Menu (0x11), Setup Menu (0x12 and 0x13).
- **Picture Mode has a sub-page for each mode:** Vivid 0x2A, Natural 0x2B, Muted 0x2C (value 2; "Flat" in our notes), Portrait 0x2D, Monotone 0x2E. Four rows each: Contrast, Sharpness, Saturation, Gradation;
  Monotone has five. `0x60629BBC` holds the mode whose sub-page is open (`FUN_6f12d002` sets it).
- A page is read into arrays of 30 rows and drawn 8 at a time.

## The names

- `FUN_6f0b7d97(n)` gives the address of text n: table (`0x60629A40`, the language in use) + 4 n. A text is plain UTF-16 with a zero at the end, so a new name can have any length that fits the screen.
- Item and value ids become text numbers in `{u16 id, u16 text}` tables: rows 0x6F42B64E (`FUN_6f0e664b`), their values 0x6F42B6FA (`FUN_6f0e6670`), pop-ups 0x6F42B8CA (`FUN_6f0e6695`). The sub-pages have
  their own from 0x6F42C910 (`FUN_6f0ee799`).

## The pop-up

8 lines on the screen, 39 values in its array; the code has a branch for more than 8, by eights. The longest list seen in a kind 5 item has 9 values (Slide Interval). More than 8 on the pages we want is untested.

## The buttons

- The queue is the E-P2's, id 6 (s16 at **0x6ECF7C64**), with the same 12-byte message `{u16 0, u32 event, u32 parameter}` through `queue_send`. Seen in the code that posts "animation finished"; **that the button events
  take it too is inferred from the E-P2** and needs the camera or more reading.
- The menu code gets named events: `OLY_PUSH_UP_KEY` 0x28 and `OLY_RELEASE_UP_KEY` 0x29, then down, left, right, OK 0x30, MENU 0x32, PLAY 0x34, MOVIE 0x36. The names are in the table at 0x6F3B7DF0.
- A menu row needs none of this. It matters only for a shortcut outside the menu.

## Proposed: a Film Look row in each Picture Mode sub-page

The plugin already picks the look by picture mode, so the row goes where Contrast and Sharpness are: five rows, as Monotone has. One new item (kind 5, setting none) can serve all the sub-pages, as its functions
know the open mode from 0x60629BBC. The plugin puts its own lists in its memory, points the sub-pages at them, and hooks the name functions for its new ids.

Open:

- **Where the choice is kept.** The E-P2 has unused settings. Here 384 settings have storage and no user was found, but the search only sees ids given as constants, so this does not show that any is free. The other way
  is the plugin's own `FILMFX.CFG` on the card (its file code has been tested), which ties the choice to the card.
- Whether the sub-page's drawing code takes a fifth row in the colour modes and a pop-up of more than 8 values; which hook of its names is the best one.
- Whether the menu keeps copies of the lists, so when the plugin may change them.
- A look chosen in the menu has to reach live view at once.
