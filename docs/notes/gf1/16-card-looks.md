# GF1: looks from the card, and their names on the screen

Dec 25, 2026. Question from the author: put looks in the film mode slots from config files on the SD card, without a flash each time, and show a look's name in place of Panasonic's.
**Written and tested in the simulator (phase 0, Dec 25). No image with it was built for the camera, and nothing of it ran on one.** Read from the 1.22 firmware (Ghidra). Each claim is marked *read* (in the code), *seen* (on the camera) or *open*.

## Answer

Both look possible, with one more flash (two, counting the trial image). After that a slot is changed by editing a text file on the card and switching the camera off and on.

| | How | Limits |
|---|---|---|
| Looks from the card | All looks are in the image, converted. At switch-on the camera reads `FILMFX.CFG`, which says which film mode holds which; where it picks a film mode's tables, new code gives it the look's | Read only at switch-on. A look of your own must be converted on the computer first |
| Names | All text on the screen comes from one function; new code gives it the look's name for the film mode texts | Text only. The film mode **icon** on the shooting screen is probably a picture of its own (open), so it would still show Panasonic's |

## On the card: as on the E-P2 and XZ-1

The author asked for the same names and way of working (Dec 25). The first draft's `GF1LOOKS.TXT` and `GF1LOOKS.BIN` are dropped.

**`FILMFX.CFG`**, the file of the other two cameras, with a line for each film mode as on the XZ-1 (`xzlook.vivid=TealOrange`):

```
GF1 film looks: copy to the card root as FILMFX.CFG
gf1look.standard=Off
gf1look.standardbw=Off
gf1look.dynamic=TealOrange
gf1look.nature=Portra400
gf1look.smooth=Off
gf1look.nostalgic=Bleach
gf1look.vibrant=Velvia
gf1look.dynamicbw=TriX
gf1look.smoothbw=HP5
gf1look.name=on
```

- Same rules as `sdk/lib/cfg.c`: `name=value` without spaces, exact capitals, look ids as in `looks/`, `Off` for Panasonic's original, under 4,096 bytes, read at switch-on, never written.
- **Panasonic's look is what a film mode has unless a good line says otherwise** (the author, Dec 25): no card, no `FILMFX.CFG`, one of 4,096 bytes or more, a missing line, a wrong one.
- **One file can serve all three cameras:** each skips names it does not know (*read*), so `filmlook.`, `xzlook.` and `gf1look.` lines can stand together.
- `gf1look.name=off` brings Panasonic's names back (as `filmlook.name` turns off the E-P2's name display). The name shown is the look's `label`.
- A colour look in a black and white film mode, or the other way round, counts as wrong.

**All 25 looks are in the image**, converted (about 800 bytes each, some 20 KB of the 171 KB free), as on the other cameras. So choosing among them needs only `FILMFX.CFG`, and the camera reads one small file at switch-on.
A converted look does not depend on its film mode, only on colour or black and white (*read* in `gf1.make` and `gf1colour.make`: the base is always Standard).

**`FILMFX.LKG`**, only for looks of your own: what `FILMFX.LKS` is on the E-P2. Made by the same command, `uv run looklab card --camera gf1 Gold200=out/fits/MyFilm.json`; each entry replaces one flashed look, and `FILMFX.CFG` may then name the new id.

- **Why not the same file:** `.LKS` holds a look's matrix, and the E-P2 works out the picture from it. The GF1 needs finished curves and colour tables from a fit (`gf1colour`) that the camera cannot do, about 100 times the numbers a line, and the E-P2 takes
  under 8,192 bytes. With another name, both can be on one card.
- Text, first line `looks=1`, then `replace|id|label|` and the tables in hex, with a sum for each entry. An entry is applied whole or not at all, as on the E-P2.
- A converted look: five curves (350 bytes), ten gain and cross term tables (160), ten 24-byte tables (240; black and white looks have the curves only), red and blue gain, red and blue black level, colour or black and white, id, label.
  The computer checks every value against the ranges `gf1colour` and `gf1fw` already use.
- Computed from Panasonic's curves: never in git, like the other GF1 output.

Neither name can match `GF1__???.BIN` (the update) or `GF1.AHX` (recovery).

## In the camera

### Room

- **Code: file 0x4E62D4 to 0x50FFFF** (run address 0x404E62D4), 171 KB of 0xFF in the part that runs from flash. Blank in Panasonic's file and in the author's backup (*seen*); the updater writes it like the rest (*read*).
- **Data: RAM 0x7BD912F4 to 0x7BD9B8FF**, 42 KB: the padding at the end of the block copied to RAM at boot (file 0x6A12F4). No address in the firmware points into it (*read*; an address worked out at run time would not show). That it stays
  untouched while the camera is in use is *open*: phase 1 tests it. It holds the choice for each film mode (from 0x7BD91300) and the looks of a `FILMFX.LKG` (from 0x7BD91400, 32 KB at most); flashed looks are used from flash (file 0x4E8000), where they are.
  The code goes round the cache there (0xBBD91300), as the boot copy does, since the camera has two processor cores. If the memory is overwritten, a film mode is Panasonic's again, not garbage.

### Reading the card

- **Where: once, in the startup task 0x4000189A, right after the battery test**, by changing the `call` at 0x4000199C. The settings and film tables are in RAM by then (`FUN_40001a83`), the recovery keys have been read
  (`FUN_40001af7`, 0x40001992). That the camera task has not used them yet is likely, not proved, as in [12-warmth.md](12-warmth.md). So a fault in the new code should leave the recovery keys working.
- **How: as recovery does it**, a few instructions earlier in the same task (`FUN_400c89f0`): hold the other tasks, `FUN_400f1010(0,0,0)`, `FUN_400f19a1`, then open `FUN_7bc46f9e(name, "r")`, size `FUN_7bc47090`,
  read `FUN_7bc4704f(buffer, file, bytes)`, close `FUN_7bc47033`, into the same buffer 0x740114B8, at most 0x1E00 bytes at a time. This read a 25 MB file on the author's camera (*seen*, Dec 23). First the card pin (`FUN_40101c37`), so an empty
  camera loses no time; at the end `FUN_40102660(0)`, which the firmware itself calls before it mounts a card again. Every way out, errors too, closes the file, gives back semaphore 5 and lets the held tasks go on. Never write to the card.
- Recovery blinks the lamps for a while before it touches the card, and tries the mount up to 11 times. Whether the first try works without that wait is *open*: three tries, then Panasonic's looks.
- **Not in the normal card mount (`FUN_4018274d`):** `FUN_401828fb` skips it when the card details saved in the settings are still valid (`FUN_40184047`), so it may not run at a normal switch-on. It would also run beside the camera task, with live view on.
- Changing the card while the camera is on changes nothing. That is on purpose: no table moves while a picture is made.

### Using the looks

- `FUN_7bc86360` picks the tables, and has one caller (0x7BC8623A). That call goes to new code: run `FUN_7bc86360`, then, if the slot holds a look, point the settings block at it: +0x08 (curve, by contrast level), +0x14, +0x18
  (gains and cross terms) and +0x24, +0x28 (the 24-byte tables). Black and white: the curve only.
- **Pointers, not a copy over Panasonic's tables.** Dynamic's curves and the colour tables of Dynamic, Vibrant and Nostalgic are read from flash (0x4A3640 to 0x4A3C4D) and cannot be written there. Three things get better at once:
  the image keeps all of Panasonic's tables, so `Off` works for any slot; scene modes that borrow a table can get Panasonic's back (next point); and **Standard B&W becomes a slot of its own** (today it shares Standard's).
- **Only where the film mode is the photographer's choice.** The same call also serves scene modes and My Color (*read*): My Color (shooting mode 0x44) and bit 0x40 of 0x74276CB2 take other tables inside `FUN_7bc86360`, and scene modes come
  through it with a film mode of their own. The film mode byte alone would put looks there. So the new code also asks for the shooting mode: P, A, S and M (0x0B, 0x10, 0x11, 0x12), and movies and C1/C2 as today. Movie position: 0x47 and 0x48 (*read*), and 0x0D
  and 0x45, the numbers they come from in `FUN_4002a036`. C1 and C2 have the mode saved in them. Gains, black levels, the exposure shift and Nostalgic's warmth ask the same, so a look is whole or not there. **New against image 0x3C:** iA, scene modes and My Color never show a look.
- Not covered: cameras where the setting word 0x74001FAE is 0x102 use a second colour set for Standard (README). There the new code must replace the pointers all the same; the author's camera has 0x100.
- `FUN_7bc98a46` copies the curve from the pointer each time, with no "same as before" shortcut (*read*). Loading before live view starts means nothing has to be refreshed.
- **Six more changed places**, 5 or 6 bytes each; Panasonic's code around them stays (`gains.S` and `levels.S` are not used in such an image):

  | Place | What it does now |
  |---|---|
  | 0x7BC7A03D, end of `FUN_7bc79f4e` | Red and blue gain times the look's |
  | 0x7BCA892E, `FUN_7bca8912` | The look's red and blue black level, in photos |
  | 0x7BC56DD7, `FUN_7bc56c78` | Exposure shift: a film mode with a look counts as Standard |
  | 0x7BC7C954, `FUN_7bc7c50f` | Nostalgic's warmth: the same. Its two bytes stay as they are, as `FUN_400c7131` may write that memory to the flash |
  | 0x4000199C, the startup task | Reads the card. Not in a trial image |
  | 0x4007DB98, `FUN_4007db98` | Names |

  Black and white tint and manual movies go in the image as before.

### Names

- All text is fetched one character at a time by `FUN_4007db98(text, position)`, from UTF-16 strings that end in 3, by language (*read*: the only code that uses the language list 0x40372D44). A jump at its start goes to new code: for the
  texts below, if the slot has a name, give that name's character, then 3; everything else as before. It works in every language, for the looks in the image too, without a card.

  | Text | Film mode | Text | Film mode |
  |---|---|---|---|
  | 0x168 | Standard | 0x16C | Standard B&W |
  | 0x169 | Dynamic | 0x16D | Dynamic B&W |
  | 0x16A | Nature | 0x16E | Smooth B&W |
  | 0x16B | Smooth | 0x171 | Nostalgic |
  | | | 0x172 | Vibrant |

- My Film 1 and 2 (0x16F, 0x170) keep their names.
- **Where they show:** the film mode screen measures the name and draws its box to fit (`FUN_40062a94`, text by film mode from the list 0x40370268). Menus that use the same texts change as well. The full list of screens: phase 1.
- **Characters and length:** the font has all of plain ASCII, small letters too. The widest look label now, "Kodachrome 64", is 158 pixels; "NOSTALGIC" is 120, and Panasonic's widest in another language 167. So every label fits as it is;
  the limit is 167 pixels, checked by `gf1build` and `looklab card`, and 14 characters as on the E-P2.
- Black and white names keep Panasonic's small B&W sign (character 0x0F1C) at the end, as long as it fits.
- The photo's maker note still says Panasonic's film mode.

### Picking a look in the camera (traced Dec 25, not written yet)

The author's wish: as on the XZ-1. **Better place than the menu: the screen of the FILM MODE button.** It shows the film mode's name over the live picture, so the look is seen while choosing, which the XZ-1's menu cannot do.

- **Left and right pick the film mode, as now. The rear dial picks the look in it:** Panasonic's, then every look of the right kind (21 colour looks, or 4 black and white). The name on the screen changes with each click.
- **Nothing is lost:** on that row the dial does just what left and right do. *Seen in the simulator*, Panasonic's code: for all 12 entries dial and arrows give the same film mode. On the other rows (contrast and so on) the dial stays as it is.
- **How:** the screen's keys go through a jump table (0x4036B2B4, handler `FUN_4004af74`). The dial has two entries of its own, 0x4036B338 and 0x4036B340 (key codes 0x0F and 0x10, sent by `FUN_40026cb5` from the dial's count). They get our code;
  no instruction changes. The film mode is at 0x7412E820, the row at 0x7412F88A (0 is the film mode row).
- **Live view follows by itself:** after a new choice the code calls `FUN_4001d5e9`, as each setting does. *Simulator:* the same film mode sent three times is passed on three times; the camera side then builds its settings again (`FUN_7bc48ee8`, `FUN_7bc86081`), which asks for our
  tables. Nothing on that way compares with the old value (*read*). `FUN_40019213` asks for the screen, which is drawn whole. How quick it looks, and which way round the dial feels right: on the camera.
- **MULTI FILM and My Film 1 and 2** (entries 9 to 11) keep the dial as it is.

**Kept over power-off:** in the camera's own settings, as on the XZ-1.

- The settings are 8 KB at RAM 0x74001CB4, written to two places in the flash. There is no sum over them, only fixed words at 21 places (`FUN_400c7064`). The film mode itself is in there (0x74001D24).
- **Free: 0x74003BA4 to 0x74003CAB, 264 bytes** (file 0x7F1EF0 and 0x7F3EF0). Zero in both copies of all four dumps of the author's camera and in Panasonic's file; no address in the firmware points there (*read*); the last user before it is the saved card details, to 0x74003BA1. An update keeps
  them (0x1F8 bytes from 0x7F1E00). Wanted: about 24 bytes, with a mark, a sum, the nine choices, and a number that stands for the `FILMFX.CFG` they were made under.
- *Open:* that a change of ours alone is saved at a normal power-off (on the XZ-1 it is).

**`FILMFX.CFG` only says which looks the dial offers** (the author, Dec 25). It no longer puts a look in a film mode; that is done in the camera alone, so the two cannot disagree. This replaces the lines `gf1look.nature=...` above, which the code still has.

```
gf1look.menu1=Portra400
gf1look.menu2=Velvia
gf1look.menu3=TealOrange
gf1look.menu4=TriX
gf1look.name=on
```

- As the XZ-1's `xzlook.menu1` to `xzlook.menu11`. The dial goes through them in this order, Panasonic's first; a colour film mode offers the colour looks, a black and white one the others.
- The choice is kept by the look's id, not its number, so another list or image does not turn it into another look.
- A look in use that is no longer in the list, or no longer in the image: Panasonic's.
- **Reading the card is then not needed to use the looks.** It trims and orders the list, and brings looks of your own (`FILMFX.LKG`). So the start-up code, the riskiest part, can wait, or be left out.
- *To decide with the author:* no card or no file at switch-on. Either every look is offered and the choices stay, or every film mode is Panasonic's, the rule from when the file chose the looks.

**The main menu and the quick menu** would work too, but cost more and show less. The quick menu's rows are tables: 24 bytes each at RAM 0x74125520 (file 0x4D61C0), with the title's text, a list of (value, text) and a setting number; FILM MODE is at 0x74125628. Not followed further.

## Steps

**Phase 0, on the computer: done (Dec 25).**

- **Camera code:** `lumixfw/card/` (`card.c`, `stubs.S`, `link.ld`), 2.8 KB. Its bytes are in `card/code.txt`; `uv run python -m lumixfw.cardlooks` makes them again (toolchain), a test compares.
- **Computer side:** `lumixfw/cardlooks.py`. `gf1fw` takes the change whole, with its exact bytes, and no film mode tables or older code changes beside it. `[card] looks` in `looks/gf1.toml`: `""` (as image 0x3C, the setting now), `"trial"` (phase 1) or `"on"` (phase 2).
  `standard-bw` under `[slots]` for Standard B&W. `looklab gf1card`, and the button "Save and write FILMFX.CFG" of `gf1pick`, write the card files from the slots; a look of your own there takes over a flashed look that no film mode uses. `looklab card --camera gf1 REPLACE=FILE` writes `FILMFX.LKG` alone.
- **Tests** (`tests/gf1/test_gf1_card.py`, Panasonic's functions in the simulator, a pretend card):
  - The author's six looks give the same picture as the way of image 0x3C: curve, colours, gains, black levels, exposure, warmth; nine film modes in P, A, S, M and movies, five contrasts in P. A look in every slot stays out of iA, scene modes and My Color. `Off` is Panasonic's to the byte.
  - Card: missing, not readable, no file, too long, other cameras' lines, wrong lines; looks of your own whole or not at all with 15 kinds of fault. The held tasks and the semaphore are given back each time.
  - Every other text in all 23 languages is unchanged.
- **Not covered by it:** the real card driver and its timing, the two cores and the cache, what else uses the RAM, the look of the names on the screen.
- **The film mode icon** of the shooting screen was not traced: phase 1 shows whether it follows the name.

**Phase 1, trial image A (`looks = "trial"`): looks and names from the image, no card reading.** The choice for each film mode sits in the RAM padding, the looks and names in flash. It tests the table pick, the names and the RAM.

- Check against image 0x3C: one chart scene in each slot, a movie, live view. Photograph every screen that names a film mode, in English and Japanese. Use the camera for a while (burst, movies, playback, sleep), and look at the names again: if something
  overwrote the padding, Panasonic's names and looks are back.

**Phase 2, image B (`looks = "on"`): the loader.**

- No card; card without the files; a good `FILMFX.CFG`, then a changed one; a bad line; a good and a bad `FILMFX.LKG`; a card swap while on; sleep and wake; a full card; a card just formatted in the camera; SD and SDHC; write-protected.
- **Time from switch-on to the first photo**, with and without the files, against 0x3C. The time the card needs is *open*; `FILMFX.CFG` alone is one read of under 4 KB.
- That photos still save normally afterwards, above all the first one: the firmware may go on with its saved card details (above).
- The recovery keys again, with no `.AHX` on the card (lamps blink), before anything else on this image.

**The dial on the film mode screen** (below): proposed for phase 1's image already, as it needs no card and no start-up code; keeping the choice over power-off comes with phase 2.

**Later, only if wanted.** The icon on the shooting screen, if its picture is found; or the look's name drawn there.

Each image needs the author's go-ahead, a full battery and a fresh recovery file on hand.

## Risks

- **A hang at switch-on.** The new code runs at every start. It comes after the recovery keys, and holds off whenever a check fails, but this is the first GF1 change that runs before the camera is up. Phase 1 has no such code, so the riskiest
  part is flashed last and alone.
- **The card driver twice.** Recovery's mount followed by a normal start is what happens when the keys are held without an `.AHX` file (*seen* Dec 23: the lamps blinked), but photos saved after such a start were not looked at.
- **The RAM padding** may be used by something that works its address out. Phase 1 tests it. Otherwise 256 bytes, or up to 32 KB with looks of your own, must be found elsewhere.

## Functions

| Address | What it does |
|---|---|
| 0x7BC46F9E, 0x7BC4704F, 0x7BC47090, 0x7BC47033 | Open (name, mode), read (buffer, file, bytes), size, close |
| 0x400F1010, 0x400F19A1 | Start the card, mount the file system |
| 0x40102660 | Closes all files and unmounts (by its use before every new mount) |
| 0x40101C37 | Whether a card is in |
| 0x4007DB98 | A character of a text; language number at 0x74133778 |
| 0x4007DBBD, 0x4007DDD2 | A character's glyph; a text's width |
| 0x7BC4840B | Draws a text |
| 0x40063663 | Film mode to text number |
| 0x4004AF74 | Keys of the film mode screens (0x1005 to 0x1009); 3 left, 4 right, 5 up, 6 down, 7 MENU/SET, 9 DISPLAY, 0x0F and 0x10 dial |
| 0x4004B965 | Sets the film mode (from left, right, dial) |
| 0x4001D5E9, 0x40019213 | Send the settings to the camera side; draw the screen again |

Dumps: `research/gf1/ghidra-mn103/out/names/` (`c.py` shows the C, `calls.py` finds callers, `txt.py` has the texts; `filmscreen.py`, run from this repository in WSL, is the simulator check of the dial).
