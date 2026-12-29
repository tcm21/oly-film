# XZ-1: the menu and the buttons (static, Dec 24, 2026)

Read on the PC from firmware 1.5; what our rows use of it has run on the camera (test 12, passed: [12](12-menu-rows-test.md)); the rest is from the code only. `tools/xz1/menu_map.py` prints the pages, settings, values and names from the image. Names of functions are ours.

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
- A main page is read into arrays of 30 rows and drawn 8 at a time; a sub-page has 8 places. Which ones its rows take is in the table at **0x6F3E58F8**, `{u16 page, u16 place[8]}`: Vivid has places 3 to 6,
  Monotone 2 to 6, WB all 8.

## The names

- `FUN_6f0b7d97(n)` gives the address of text n: table (`0x60629A40`, the language in use) + 4 n. A text is plain UTF-16 with a zero at the end, so a new name can have any length that fits the screen.
- Item and value ids become text numbers in `{u16 id, u16 text}` tables: rows 0x6F42B64E (`FUN_6f0e664b`), their values 0x6F42B6FA (`FUN_6f0e6670`), pop-ups 0x6F42B8CA (`FUN_6f0e6695`). The sub-pages have
  their own from 0x6F42C910 (`FUN_6f0ee799`).
- A label takes a text number (`FUN_6f0cbed8`) or a string of its own, which it copies (`FUN_6f0cc5e4`).

## The pop-up

8 lines on the screen, more by eights. **At most 15 values:** `FUN_6f12f823` copies the ids to 0x6062B17A and flags to 0x6062B198 without a check (an earlier version of this note said 39). The longest list seen in a kind 5
item has 9 values (Slide Interval). The value is set at each step of the cursor (`FUN_6f130015`); `FUN_6f12c783` keeps the value id from before and `FUN_6f12c7bf` sets it again when MENU leaves the list (if +0xC is 0).

## How a screen is drawn (static, and in the simulator, Dec 29)

`tests/xz1_screens.py` starts the camera's GUI code in the simulator, as `FUN_6f0a640e` does, and lets it make and paint a menu page: it makes the README's pictures. How to start it is in `tests/sim/xzscreens/screens.c`.
The same screens in Japanese agree with photos of the camera (the same texts and states, the rows in place to within a few pixels, which is how exact the photos are; they are over-exposed, so they do not confirm how bright the greys are); there is no screen read from the camera's memory to compare with.

- **The page** is dialog 0x19. The window manager (pointer at 0x606274E0) makes it with `FUN_6f0b96f6`; the dialog in use is at the manager's +0x19C. It takes what it shows from the message store: 0x22 is the page's item id and the
  cursor (u8 at +4), 0x24 the page that `FUN_6f13058b` filled.
- **An open list:** the OK key's code (0x6F113853) sets +0xB1 of message 0x24, and `FUN_6f12f823` fills the list from the item id at 0x6062B164. The dot marks the value the list was opened with, not the cursor's: the menu's table +8 (`FUN_6f12fec1`, D0 0 up, 1 down) moves the cursor and sets the value at each step.
- **Every drawing ends in 0x6F055E01**, with a request of 0x80 bytes: +0 what (0 fill, 1 picture, 3 copy), +4 the frame buffer, +0xE and +0x10 x and y, +0x14 the picture, the buffer to copy from, or the colour,
  +0x1E and +0x20 x and y there, +0x22 and +0x24 width and height (0: the whole picture), +0x28 flags (4: the picture's 4 colours are the four u16 at +0x2C).
- **The menu's layer** has a byte a pixel, 640 x 480; the screen shows that a little flatter (3:2). Its palette is at 0x60994A19: 256 times red, green, blue, opacity (0 to 15).
- **Pictures** start with 4 bytes: 10 bits height - 1, 2 not used, 10 bits width - 1, 2 not used, the format. 7: a byte a pixel. 1: runs of 4 bits, low half of a byte first (2 bits colour, 2 bits length - 1).
  9, the letters: runs of 8 bits (2 bits colour, 6 bits length - 1). Colour 0 is not drawn.
- **Fonts, texts and pictures** are in block 1 of the image, which is the flash from 0x410E0020. The language is setting 0x3F4: 0 Japanese, 1 English.

## The buttons

- The queue is the E-P2's, id 6 (s16 at **0x6ECF7C64**), with the same 12-byte message `{u16 0, u32 event, u32 parameter}` through `queue_send`. Seen in the code that posts "animation finished"; **that the button events
  take it too is inferred from the E-P2** and needs the camera or more reading.
- The menu code gets named events: `OLY_PUSH_UP_KEY` 0x28 and `OLY_RELEASE_UP_KEY` 0x29, then down, left, right, OK 0x30, MENU 0x32, PLAY 0x34, MOVIE 0x36. The names are in the table at 0x6F3B7DF0.
- A menu row needs none of this. It matters only for a shortcut outside the menu.

## Grey rows (static, and in the simulator)

- `FUN_6f13058b` fills a page: ids, values, and a mark for each row (message store 0x24: count at +0xA0, marks from +0xA1). A row is grey if the settings object's "may be changed" (`FUN_6f15a46a`, in its table 0x6F43866C at +0x14)
  does not answer 1 for the setting in the page's list (not the item's), or `FUN_6f12cacb` says no. Settings 0x80 and 0xFFFFFFF1 are never grey.
- The cursor passes over grey rows (`FUN_6f13087c`). The OK key does not look at the mark.
- Ours: Grain's setting in the page's list is 0x7FF2, which is no setting, while the look is Off. `mn_may`, in that table slot (RAM), answers 0 for it and asks the camera's function for all others.

## Our rows (`plugin/xzlook/menu.c`, camera test 12 passed)

Film Look and Grain below Gradation on the pages of Vivid, Natural, Muted and Portrait, six rows a page at places 2 to 7.

- **Items** (0x1300 to 0x1303 the looks, 0x1310 to 0x1313 the grain) are in the plugin's memory, at an address that is a whole number of items past the table: `FUN_6f12c6a2`, hooked, returns that index, and every caller
  takes table + 40 * index.
- **Names:** `FUN_6f0ee799`, hooked, returns an index for our ids. That index is 16 bits and does not reach the plugin, so the 20 entries it leads to are written over the two items that cannot be found (above). Their text
  numbers start at 0x2000, and `FUN_6f0cbed8`, hooked, shows our string for them.
- **The pages** get a list of ours (+0x14 of their items) and new places in the layout table.
- All tables are compared with what is expected first; if one differs, nothing is changed.

Open:

- More than 13 values in one list: not possible in one pop-up. Two lists, or a kind 10 screen as for the language, if the 11 looks are too few.

## Where the choice is kept (camera test 13, part A, passed: [13](13-kept-choices-test.md))

- The camera's settings are values with a 16-bit tag (`{u16 tag, u16 count, values}`, tag & 3 = the size of one, 0 = 4) in blocks in RAM. `FUN_6ec9ebe2` sets them up at the start; the index by tag is at 0x606482A4.
  A setting's number becomes a tag by the table at 0x6EEBC710 (0xD6 Picture Mode: tag 0x9481).
- **The block with the Picture Mode** is 0x10000 bytes at 0x6068BAE0 (described at `*0x6069BAF4`), its copy in flash is seen at 0xAFFDA000, its defaults are at 0x6ECD9460: 632 tags, **used up to +0xCA82**.
- **Saving** (`FUN_6ec9dc4c`, through `FUN_6ec9f58c`; `FUN_6edde8e1` asks for it): compares the whole block from +8 with the copy, and if anything differs counts up, sums and writes all of it. **Loading** (`FUN_6ec9dbb2`): takes the whole
  block if version and sum are right; else the defaults are put in place and the rest is left as it is.
- So the tail is saved with the settings. Ours: 16 bytes at +0xFF00 (`plugin/xzlook/saved.c`).
- **Not taken: unused settings.** The E-P2's three (tags 0x9A21, 0x9B11, 0x8C31) are here as settings 319, 334 and 95, but the last two tags are read by the image code, and that a setting has no user cannot be shown from constants alone.
