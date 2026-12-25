# GF1: picking looks in the camera, with their names on the screen

Dec 25, 2026. The author's wishes: put looks in the film mode slots without a flash each time, show a look's name in place of Panasonic's, and pick the look in the camera, as on the XZ-1.
**The dial, the names and the screen work on the camera (images 0x3D to 0x3F, GF1 tests 20 to 22, Dec 25). Reading the card is written and tested in the simulator only.** Read from the 1.22 firmware (Ghidra). Each claim is marked *read* (in the code), *seen* (on the camera) or *open*.

## Answer

| | How | Limits |
|---|---|---|
| Picking a look | On the FILM MODE button's screen, over live view: left and right pick the film mode, as before, the rear dial picks the look in it. The camera keeps the choice in its own settings | One more flash (two with card reading) |
| Names | All text on the screen comes from one function; new code gives it the look's name for the film mode texts | Text only. The film mode **icon** on the shooting screen is a picture of its own and still shows Panasonic's (GF1 test 20) |
| The card | `FILMFX.CFG` says which looks the dial offers; `FILMFX.LKG` brings looks of your own. Without them the dial offers every look and the choices stay (the author, Dec 25) | Read only at switch-on |

**All 25 looks are in the image**, converted (796 bytes each, 20 KB of the 171 KB free). A converted look does not depend on its film mode, only on colour or black and white (*read* in `gf1.make` and `gf1colour.make`: the base is always Standard).

## On the card: as on the E-P2 and XZ-1

**`FILMFX.CFG`**, the file of the other two cameras, with lines like the XZ-1's `xzlook.menu1`:

```
Film looks: copy to the card root as FILMFX.CFG
gf1look.menu1=Portra400
gf1look.menu2=Velvia
gf1look.menu3=TealOrange
gf1look.menu4=TriX
gf1look.name=on
```

- The dial goes through them by number (1 to 40, gaps do not matter), Panasonic's first. A colour film mode offers the colour looks, a black and white one the others.
- **It does not say which film mode has which look.** That is done in the camera alone, so the two cannot disagree.
- No card, no file, one of 4,096 bytes or more, or no good line: every look of the image.
- A look in use that is not in the list, or no longer in the image: Panasonic's, until something is picked. The choice stays kept, so it is back with the list that has it.
- Same rules as `sdk/lib/cfg.c`: `name=value` without spaces, exact capitals, look ids as in `looks/`, read at switch-on, never written. **One file can serve all three cameras:** each skips names it does not know (*read*).
- `gf1look.name=off` brings Panasonic's names back. The name shown is the look's `label`.

**`FILMFX.LKG`**, only for looks of your own: what `FILMFX.LKS` is on the E-P2. Made by the same command, `uv run looklab card --camera gf1 Gold200=out/fits/MyFilm.json`; each entry replaces one flashed look.

- **Why not the same file:** `.LKS` holds a look's matrix, and the E-P2 works out the picture from it. The GF1 needs finished curves and colour tables from a fit (`gf1colour`) that the camera cannot do, about 100 times the numbers a line. With another name, both can be on one card.
- Text, first line `looks=1`, then `replace|id|label|` and the look in hex, with a sum for each entry. An entry is applied whole or not at all, as on the E-P2.
- A converted look: five curves (350 bytes), ten gain and cross term tables (160), ten 24-byte tables (240; black and white looks have the curves only), red and blue gain, red and blue black level, colour or black and white, id, label.
- Computed from Panasonic's curves: never in git, like the other GF1 output.

Neither name can match `GF1__???.BIN` (the update) or `GF1.AHX` (recovery).

## In the camera

### Room

- **Code: file 0x4E62D4 to 0x50FFFF** (run address 0x404E62D4), 171 KB of 0xFF in the part that runs from flash. Blank in Panasonic's file and in the author's backup (*seen*); the updater writes it like the rest (*read*).
- **Data: RAM 0x7BD912F4 to 0x7BD9B8FF**, 42 KB: the padding at the end of the block copied to RAM at boot (file 0x6A12F4). No address in the firmware points into it (*read*; an address worked out at run time would not show). That it stays
  untouched while the camera is in use is *open*: phase 1 tests it. It holds the look of each film mode and the dial's list (from 0x7BD91300) and the looks of a `FILMFX.LKG` (from 0x7BD91400, 32 KB at most); flashed looks are used from flash (file 0x4E8000), where they are.
  The code goes round the cache there (0xBBD91300), as the boot copy does, since the camera has two processor cores. If the memory is overwritten, a film mode is Panasonic's again, not garbage.

### Reading the card

- **Where: once, in the startup task 0x4000189A, right after the battery test**, by changing the `call` at 0x4000199C. The settings and film tables are in RAM by then (`FUN_40001a83`), the recovery keys have been read
  (`FUN_40001af7`, 0x40001992). That the camera task has not used them yet is likely, not proved, as in [12-warmth.md](12-warmth.md). So a fault in the new code should leave the recovery keys working.
- **How: as recovery does it**, a few instructions earlier in the same task (`FUN_400c89f0`): hold the other tasks, `FUN_400f1010(0,0,0)`, `FUN_400f19a1`, then open `FUN_7bc46f9e(name, "r")`, size `FUN_7bc47090`,
  read `FUN_7bc4704f(buffer, file, bytes)`, close `FUN_7bc47033`, into the same buffer 0x740114B8, at most 0x1E00 bytes at a time. This read a 25 MB file on the author's camera (*seen*, Dec 23). First the card pin (`FUN_40101c37`), so an empty
  camera loses no time; at the end `FUN_40102660(0)`, which the firmware itself calls before it mounts a card again. Every way out, errors too, closes the file, gives back semaphore 5 and lets the held tasks go on. Never write to the card.
- Recovery blinks the lamps for a while before it touches the card, and tries the mount up to 11 times. Whether the first try works without that wait is *open*: three tries, then the looks of the image.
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
- **More changed places**, 5 or 6 bytes each; Panasonic's code around them stays (`gains.S` and `levels.S` are not used in such an image):

  | Place | What it does now |
  |---|---|
  | 0x7BC7A03D, end of `FUN_7bc79f4e` | Red and blue gain times the look's |
  | 0x7BCA892E, `FUN_7bca8912` | The look's red and blue black level, in photos |
  | 0x7BC56DD7, `FUN_7bc56c78` | Exposure shift: a film mode with a look counts as Standard |
  | 0x7BC7C954, `FUN_7bc7c50f` | Nostalgic's warmth: the same. Its two bytes stay as they are, as `FUN_400c7131` may write that memory to the flash |
  | 0x4000199C, the startup task | Reads the card. Not in a trial image |
  | 0x4007DB98, `FUN_4007db98` | Names |
  | 0x40062CEC, `FUN_40062a94` | The look beside the film mode (right since image 0x3F) |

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

### The dial

- **Where:** the screen of the FILM MODE button shows the film mode's name over the live picture, so the look is seen while choosing. On its film mode row left and right pick the film mode; **the rear dial goes through Panasonic's own and the looks that fit**, round and round. The name follows each click.
- **Nothing is lost:** on that row Panasonic's dial does just what left and right do (*simulator*, all 12 entries). On the other rows, for MULTI FILM and My Film 1 and 2, and in shooting modes where no look is used, the dial is Panasonic's.
- **How:** the screen's keys go through a jump table (`FUN_4004af74`, `FUN_4004afdc`, table 0x4036B2B4). The dial's two entries, 0x4036B338 and 0x4036B340 (key codes 0x0F and 0x10, sent by `FUN_40026cb5` from the dial's count), point to our code; no instruction changes.
  The film mode is at 0x7412E820, the row at 0x7412F88A (0: film mode), the shooting mode at 0x7412E7F4.
- **Live view follows:** the code calls `FUN_4001d5e9`, as each setting does. The camera side then builds its settings again (`FUN_7bc48ee8`, `FUN_7bc86081`), which asks for our tables. Nothing on that way compares with the old value (*read*); from the click to the new tables it runs in the simulator.
  How quick it looks, and which way round the dial feels right: on the camera.
- The main menu and the quick menu would work too, but cost more and show less. The quick menu's rows are tables: 24 bytes each at RAM 0x74125520 (file 0x4D61C0); FILM MODE is at 0x74125628. Not followed further.

### The screen

- **Image 0x3D puts the look's name in the box between the arrows.** The author found that confusing (GF1 test 20): the arrows change the film mode, the dial the look, and nothing says which film mode it is.
- **GF1 test 21 (Dec 25, image 0x3E): the box is right, the panel beside it is missing.** Our code looked for the shooting mode at the wrong place in the drawing task's copy (it is the first byte of the block at the pointer 0x74134528), and the test had put it there. Fixed (simulator); the tests now go the camera's way, from the menu's
  variables through `FUN_40019331` and its copies, and fail with 0x3E's code. The picks outlived the update.
- **On the camera since image 0x3F (GF1 test 22, Dec 25; the author's photo is as the simulator drew it, a longer name leaves nothing behind, and the sign goes on the contrast row):** the box has the film mode's own name again, with its arrows. The look stands at the right edge of the same line, **with the camera's own sign for the rear dial (character 0x1615) in the arrows' yellow before it**, "Original" for Panasonic's own. On the other rows, where
  the dial changes that row, the sign is gone and the name stays. If the two names do not fit on a line, the look goes to the next. In Japanese, the author's language, they always fit. MULTI FILM, My Film, scene modes and My Color: no look there, and nothing drawn.
- How: a jump at the end of `FUN_40062a94` (0x40062CEC), then the camera's own functions for a panel (`FUN_4008dada`), a text's width (`FUN_4007ddd2`) and a text (`FUN_7bc4840b`), with text numbers of ours (0x2000 and up) that `FUN_4007db98` answers. The film mode texts give Panasonic's names while screens 0x1005 to 0x1009 are drawn.
- **Seen before a flash:** the camera's own drawing code runs in the simulator and its screen memory (384 bytes a line at 0xB464D000) becomes a picture (`screen.py`, `new.py` in the dumps folder). For the old screen it matches the author's photo. The tests draw it in all 23 languages: our panel covers only empty pixels, all others are Panasonic's.
- **The quick menu and the shooting screen** (photos of test 20): the quick menu shows the look at the bottom; its list of film modes and the icon (STD, DYN) are pictures and stay Panasonic's.

### Kept over power-off

- In the camera's own settings, as on the XZ-1: 8 KB at RAM 0x74001CB4, written to two places in the flash. There is no sum over them, only fixed words at 21 places (`FUN_400c7064`). The film mode itself is in there (0x74001D24), and setting it only writes that byte (*read*).
- **Free: 0x74003BA4 to 0x74003CAB, 264 bytes** (file 0x7F1EF0 and 0x7F3EF0). Zero in both copies of all four dumps of the author's camera and in Panasonic's file; no address in the firmware points there (*read*); the last user before it is the saved card details, to 0x74003BA1. An update keeps them (0x1F8 bytes from
  0x7F1E00), so the choices outlive a new image. We use 44: a mark, a number made from the look's id for each film mode, and a sum. By id, so another list or image does not turn a choice into another look.
- **Read at the first use, not at switch-on**, so this needs no code in the start-up. Until something is picked, or if the sum is wrong, the film modes have the image's first looks: the slots of `looks/gf1.toml`.
- *Seen* (GF1 test 20): a pick is there again after switching off and on.

## Steps

**Phase 0, on the computer: done (Dec 25).**

- **Camera code:** `lumixfw/card/` (`card.c`, `stubs.S`, `link.ld`), 3.5 KB. Its bytes are in `lumixfw/card/code.txt`; `uv run python -m lumixfw.cardlooks` makes them again (toolchain), a test compares.
- **Computer side:** `lumixfw/cardlooks.py`. `gf1fw` takes the change whole, with its exact bytes, and no film mode tables or older code changes beside it. `[card] looks` in `looks/gf1.toml`: `""` (as image 0x3C), `"trial"` (dial and names, phase 1; the setting now) or `"on"` (and the card, phase 2).
  `[card] menu` is the dial's list for `FILMFX.CFG`, which `looklab gf1card` and the button "Save and write FILMFX.CFG" of `gf1pick` write. A look of your own there takes over a flashed look that is not in the list. `standard-bw` under `[slots]` for Standard B&W.
- **Tests** (`tests/gf1/test_gf1_card.py`, Panasonic's functions in the simulator, a pretend card):
  - The author's six looks give the same picture as the way of image 0x3C: curve, colours, gains, black levels, exposure, warmth; nine film modes in P, A, S, M and movies, five contrasts in P. A look in every slot stays out of iA, scene modes and My Color. A film mode without a look is Panasonic's to the byte.
  - The dial: through all looks and round, both ways, colour and black and white; everywhere else the same as Panasonic's, key by key. From the click to the tables. The choices come back after a start, also with other first looks and the looks in another order; spoilt ones do not count.
  - Card: missing, not readable, no file, too long, other cameras' lines, wrong lines; the list's order; looks of your own whole or not at all with 15 kinds of fault. The held tasks and the semaphore are given back each time.
  - Every other text in all 23 languages is unchanged.
- **The two cores:** the menu hands its settings to the camera side through ordinary memory, with a lock and without emptying a cache (`FUN_7bc46b41`, `FUN_7bc468bb`; both caches are write-back), so the kept choices can be read the same way (*read*).
- **Not covered by it:** the real card driver and its timing, what else uses the RAM, the look of the names on the screen.
- **The film mode icon** of the shooting screen is a picture and does not follow the name (GF1 test 20).

**Phase 1, trial image A (`looks = "trial"`): dial, names and kept choices, no card reading.** Nothing of it runs at switch-on. **Built Dec 25: image 0x3D**, sha256 `021156d8...157ee7`, `out/gf1/slots-0x3D/`; `flashtest/gf1/20-dial-picker-0x3D/`.

- **GF1 test 20 (Dec 25): the pictures are right.** The dial picks looks, and the author saw nothing weird in how the camera works. By the RAW files the nine film modes had their first looks, and after one click in Nature Reggie Portra, also in a burst and, by eye, in a movie: colour 0.7 to 1.9 of 255 from what
  the look's tables give, as in Panasonic's own film modes (1.2 to 1.4). iA, a scene mode and C1 (Standard saved in it) are Panasonic's.
- **The pick is kept after switching off and on** (the author, Dec 25).
- The icon on the shooting screen stays Panasonic's (photos). *Still open:* the battery taken out, longer use of the RAM padding.

What the test asks:

- One chart scene in each slot against image 0x3C, a movie, live view. The dial in every film mode: does live view follow, does the name, is the direction right. Photograph every screen that names a film mode, in English and Japanese.
- Pick looks, switch off and on: still there? Also after taking the battery out, and after a pick with no other change.
- Use the camera for a while (burst, movies, playback, sleep) and look at the names again: if something overwrote the RAM padding, Panasonic's names and looks are back until the next start.
- This image is enough to use the looks. Phase 2 only adds the list and looks of your own.

**Phase 2, image B (`looks = "on"`): the loader.**

- No card; card without the files; a good `FILMFX.CFG`, then a changed one; a good and a bad `FILMFX.LKG`; a card swap while on; sleep and wake; a full card; a card just formatted in the camera; SD and SDHC; write-protected.
- **Time from switch-on to the first photo**, with and without the files, against 0x3C. The time the card needs is *open*; `FILMFX.CFG` alone is one read of under 4 KB.
- That photos still save normally afterwards, above all the first one: the firmware may go on with its saved card details (above).
- The recovery keys again, with no `.AHX` on the card (lamps blink), before anything else on this image.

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
| 0x4004B965 | Sets the film mode (from left, right) |
| 0x4001D5E9, 0x40019213 | Send the settings to the camera side; draw the screen again |

Dumps: `research/gf1/ghidra-mn103/out/names/` (`c.py` shows the C, `calls.py` finds callers, `txt.py` has the texts; `filmscreen.py`, run from this repository in WSL, is the simulator check of the dial).
