# GF1: looks from the card, and their names on the screen (plan)

Dec 25, 2026. Question from the author: put looks in the film mode slots from config files on the SD card, without a flash each time, and show a look's name in place of Panasonic's.
**A plan: nothing is built.** Read from the 1.22 firmware (Ghidra). Each claim is marked *read* (in the code), *seen* (on the camera) or *open*.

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

- Same rules as `sdk/lib/cfg.c`: `name=value` without spaces, exact capitals, look ids as in `looks/`, `Off` for Panasonic's original, under 4,096 bytes, read at switch-on, never written. A line that is missing or wrong leaves that film mode at
  the image's default (`looks/gf1.toml`).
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

No card, or no files: the image's defaults. Neither name can match `GF1__???.BIN` (the update) or `GF1.AHX` (recovery).

## In the camera

### Room

- **Code: file 0x4E62D4 to 0x50FFFF** (run address 0x404E62D4), 171 KB of 0xFF in the part that runs from flash. Blank in Panasonic's file and in the author's backup (*seen*); the updater writes it like the rest (*read*).
- **Data: RAM 0x7BD912F4 to 0x7BD9B8FF**, 42 KB: the padding at the end of the block copied to RAM at boot (file 0x6A12F4). No address in the firmware points into it (*read*; an address worked out at run time would not show). That it stays
  untouched while the camera is in use is *open*: phase 1 tests it. It holds the choice for each film mode, and the looks of a `FILMFX.LKG` that a film mode uses (7 KB at most); flashed looks are used from flash, where they are.

### Reading the card

- **Where: once, in the startup task 0x4000189A, right after the battery test**, by changing the `call` at 0x4000199C. The settings and film tables are in RAM by then (`FUN_40001a83`), the recovery keys have been read
  (`FUN_40001af7`, 0x40001992). That the camera task has not used them yet is likely, not proved, as in [12-warmth.md](12-warmth.md). So a fault in the new code should leave the recovery keys working.
- **How: as recovery does it**, a few instructions earlier in the same task (`FUN_400c89f0`): hold the other tasks, `FUN_400f1010(0,0,0)`, `FUN_400f19a1`, then open `FUN_7bc46f9e(name, "r")`, size `FUN_7bc47090`,
  read `FUN_7bc4704f(buffer, file, bytes)`, close `FUN_7bc47033`, into the same buffer 0x740114B8, at most 0x1E00 bytes at a time. This read a 25 MB file on the author's camera (*seen*, Dec 23). First the card pin (`FUN_40101c37`), so an empty
  camera loses no time; at the end `FUN_40102660(0)`, which the firmware itself calls before it mounts a card again. Every way out, errors too, closes the file, gives back semaphore 5 and lets the held tasks go on. Never write to the card.
- Recovery blinks the lamps for a while before it touches the card, and tries the mount up to 11 times. Whether the first try works without that wait is *open*: a few tries with a fixed limit, then the defaults in the image.
- The change needs 5 bytes in place, too short to reach the new code. A jump in the 0xFF padding at 0x40000CDE (802 bytes, *read*) bridges it.
- **Not in the normal card mount (`FUN_4018274d`):** `FUN_401828fb` skips it when the card details saved in the settings are still valid (`FUN_40184047`), so it may not run at a normal switch-on. It would also run beside the camera task, with live view on.
- Changing the card while the camera is on changes nothing. That is on purpose: no table moves while a picture is made.

### Using the looks

- `FUN_7bc86360` picks the tables, and has one caller (0x7BC8623A). That call goes to new code: run `FUN_7bc86360`, then, if the slot holds a look, point the settings block at it: +0x08 (curve, by contrast level), +0x14, +0x18
  (gains and cross terms) and +0x24, +0x28 (the 24-byte tables). Black and white: the curve only.
- **Pointers, not a copy over Panasonic's tables.** Dynamic's curves and the colour tables of Dynamic, Vibrant and Nostalgic are read from flash (0x4A3640 to 0x4A3C4D) and cannot be written there. Three things get better at once:
  the image keeps all of Panasonic's tables, so `Off` works for any slot; scene modes that borrow a table can get Panasonic's back (next point); and **Standard B&W becomes a slot of its own** (today it shares Standard's).
- **Only where the film mode is the photographer's choice.** The same call also serves scene modes and My Color (*read*): My Color (shooting mode 0x44) and bit 0x40 of 0x74276CB2 take other tables inside `FUN_7bc86360`, and scene modes come
  through it with a film mode of their own. The film mode byte alone would put looks there. So the new code also asks for the shooting mode: P, A, S and M (0x0B, 0x10, 0x11, 0x12), and movies and C1/C2 as today. Which numbers movies and the custom
  sets have here is *open* (phase 0). Gains, black levels and the exposure shift must ask the same, or a look is half applied.
- Not covered: cameras where the setting word 0x74001FAE is 0x102 use a second colour set for Standard (README). There the new code must replace the pointers all the same; the author's camera has 0x100.
- `FUN_7bc98a46` copies the curve from the pointer each time, with no "same as before" shortcut (*read*). Loading before live view starts means nothing has to be refreshed.
- The rest of a look, today fixed when the image is built, has to follow the slot:

  | Part | Today | Then |
  |---|---|---|
  | Warmth, toning gains | Table inside `gains.S` | `gains.S` reads the slot |
  | Black levels | Table inside `levels.S` | `levels.S` reads the slot |
  | Exposure shift of Vibrant, Smooth, Smooth B&W | `beq` taken out of `FUN_7bc56c78` | The three tests also ask whether the slot holds a look |
  | Nostalgic's two white balance bytes | Set to 100, 100 | Set in RAM (0x740093AC) at every start: 100, 100 for a look, 108, 90 for `Off` |

  Black and white tint and manual movies stay as they are, in the image.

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

## Steps

**Phase 0, on the computer.** No image for the camera.

1. Read what is still open: the exact register lists of the changed calls; whether both processor cores see the loaded data. The kernel serves two; the firmware loads its own tables the same way just before (`FUN_400c6f5c`),
   but if in doubt write and read through the uncached address (0xBBD9xxxx). Also the film mode icon: where its picture comes from.
   And the shooting mode numbers of movies and the custom sets, and the film mode byte in each scene mode.
2. `gf1build` puts all looks in the image, with `looks/gf1.toml` as the defaults. `gf1pick` gets a "Write FILMFX.CFG" button, as in the look editor, which keeps the lines of the other cameras. `looklab card --camera gf1` writes `FILMFX.LKG`.
3. The camera code in `lumixfw/`: loader, text parser, table pick, names. `gf1fw` takes it with its exact bytes only, as for `gains.S`.
4. Tests in the simulator (`tests/gf1/fwsim.py`):
   - No card file: curve, colour, gains, levels and exposure for every film mode, contrast and light equal image 0x3C's, apart from Standard B&W and the scene modes that borrow tables.
   - A look in every slot, in each shooting mode: only P, A, S, M, movies and the custom sets change, and there every part of the look does.
   - `Off` equals Panasonic's image, in every slot.
   - A `FILMFX.CFG` with lines for all three cameras; `sdk/lib/cfg.c` skips the GF1's lines, and the GF1 theirs.
   - Files that are missing, cut off, too long, of another version, with a wrong sum, an unknown look or a wrong kind of look; text with CR LF, tabs, no last line end.
   - `FUN_4007db98` gives the same as Panasonic's for every other text in every language.

**Phase 1, trial image A: looks and names from the image, no card reading.** The default choice for each film mode sits in the RAM padding, the looks and names in flash. It tests the table pick, the names and the RAM.

- Check against image 0x3C: one chart scene in each slot, a movie, live view. Photograph every screen that names a film mode, in English and Japanese. Use the camera for a while (burst, movies, playback, sleep), then compare a checksum of the
  padding: read it over USB, if that works without a restart, or have the new code go back to Panasonic's tables and names when the sum is wrong, which shows at once.

**Phase 2, image B: the loader.**

- No card; card without the files; a good `FILMFX.CFG`, then a changed one; a bad line; a good and a bad `FILMFX.LKG`; a card swap while on; sleep and wake; a full card; a card just formatted in the camera; SD and SDHC; write-protected.
- **Time from switch-on to the first photo**, with and without the files, against 0x3C. The time the card needs is *open*; `FILMFX.CFG` alone is one read of under 4 KB.
- That photos still save normally afterwards, above all the first one: the firmware may go on with its saved card details (above).
- The recovery keys again, with no `.AHX` on the card (lamps blink), before anything else on this image.

**Phase 3, only if wanted.** The icon on the shooting screen, if phase 0 finds its picture; or the look's name drawn there.

Each image needs the author's go-ahead, a full battery and a fresh recovery file on hand.

## Risks

- **A hang at switch-on.** The new code runs at every start. It comes after the recovery keys, and holds off whenever a check fails, but this is the first GF1 change that runs before the camera is up. Phase 1 has no such code, so the riskiest
  part is flashed last and alone.
- **The card driver twice.** Recovery's mount followed by a normal start is what happens when the keys are held without an `.AHX` file (*seen* Dec 23: the lamps blinked), but photos saved after such a start were not looked at.
- **The RAM padding** may be used by something that works its address out. Phase 1 tests it. Otherwise a few bytes, or 7 KB with looks of your own, must be found elsewhere.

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

Dumps: `research/gf1/ghidra-mn103/out/names/` (`c.py` shows the C, `calls.py` finds callers).
