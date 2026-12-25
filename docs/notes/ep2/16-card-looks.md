# Your own looks from a file on the card

Dec 15, 2026. **Built the same day (`ep2-film` `057723a`); passed camera test 39** ([04-camera-tests](04-camera-tests.md)).

**Decided (user, Dec 15):** the 25 looks stay flashed as the defaults, and a file on the card can replace them.
Changing your looks then needs no reflash. This needs new plugin code, so one flash and camera test first.

## How it works

- At power-on the plugin copies the 25 flashed looks to RAM, then applies the card file over them.
- Each entry names **one built-in look to replace** and gives the new look. Looks not named stay as flashed. A file
  with all 25 entries replaces everything.
- Delete the file, or format the card in the camera, and the next power-on has the flashed 25 again.
- The count stays 26 (OFF and 25). OFF cannot be replaced.
- The new look takes the old one's place in the menu. A look that replaces Velvia shows up in every slot that held
  Velvia (slot 2 by default).
- The file is read once. The card only needs to be in at power-on; after a change, switch the camera off and on.

## The file

`C:\FILMFX.LKS`, in the card root, plain text:

```
looks=1
# replace, id, label, menu name, matrix (Q12, row by row), sharpness, contrast, saturation
Gold200|MyFilm|My Film|MY FILM|3700,600,-204,150,3800,146,-300,500,3896|127,0,0
```

- First line `looks=1` (the format version). Any other version: the whole file is ignored.
- Only the fields the plugin uses on the E-P2. 127 keeps the camera's own setting. Tag, white balance shift, grain,
  noise filter, halation, Color Chrome and maps are left out: the plugin does not read them.
- **Three optional fields follow**, each there only when a later one is (added after test 39):
  `|warmth R,B|Highlight,Shadow|toning`, for example `|38,40|-35,5|-10,0,20,30,-5,0`. Warmth is per mille (-300..300, test 41),
  Highlight and Shadow are tenths of a step (-40..40), toning is shadow then highlight R, G, B per mille (-100..100); the last two
  passed camera test 64 (Dec 20). An older plugin refuses a line with fields it does not know.
- **A file of its own, not lines in FILMFX.CFG:** FILMFX.CFG must be under 4,096 bytes, and past that the camera
  ignores all of it. 25 looks would come near or past that.
- **The name matters:** the camera's file loader only finds a name whose characters 5 to 8 read as a number above
  0 (`fep2_loadable` in `cameras/ep2/arch/file.c`). `FILMFX.xxx` passes; `LOOKS.TXT` or `FILMLOOK.CFG` would never load.

## Plugin

1. **New `plugin/filmlook/lookfile.c`:** parses the text into the RAM tables. No firmware calls, so it also builds
   and runs on the computer, as `osdtext.c` does.
2. **RAM tables:** matrix, tones, labels, ids and menu names are what `main.c` and `panel.c` read. They are filled
   from `film_looks.h` first. About 1.5 KB of the 248 KB room.
3. **Boot order:** the looks file, then FILMFX.CFG, then the hooks. So slot lines in FILMFX.CFG can name the new ids,
   and no table changes while pictures are being built.
4. **Card rules as for FILMFX.CFG:** read only, behind `oly_card_io_allowed`, skipped on a USB boot. The plugin
   still writes nothing (test 25).
5. The counts of applied and refused entries go to the log (`filmlook.debuglog=on`).

**Checks, per entry: applied whole, or the flashed look stays.**

- `replace` is a built-in id other than OFF.
- The new id is unique, without spaces or `=`.
- Label at most 14 characters, menu name at most 7, using only what the camera's on-screen font has: A–Z, 0–9,
  space, `- . < > % /`.
- Nine matrix values, each row summing to 4096.
- Tones -2..2 or 127.

The camera keeps its own guard: a composed matrix at or past 0x200 leaves the picture stock. The computer tool
refuses such a look first (with the camera's usual matrix, and the range the 25 looks have been tried at).

A refused entry is silent on the camera: the menu shows the old name. That is how to tell.

## Computer side

```
uv run ep2look card Gold200=out/fits/MyFilm.json Velvia=mine/Velvia.json
```

writes `out/FILMFX.LKS` (in `ep2-film`; `out/card/` is cleared by each build), with the same checks. A look file
comes from `ep2look fit`, or is a copy of one in `looks/`, edited by hand. Its file name is the new id, which may
not be another look's.

A FILMFX.CFG slot line that names a replaced id (`filmlook.slot4=Gold200` in the example) is then unknown, and the
slot takes its default position, which holds the new look if that position was the replaced one. The tool should
say so.

## Tests

- **All 25 defaults written to a file change nothing** against `film_looks.h`. This is the main one.
- What `ep2look card` writes, the C parser reads back to the same values.
- A wrong version and each kind of bad entry leave the defaults. A file of 8,192 bytes or more is ignored.
- The file name passes the loader's name rule.

## Camera test 39

- No file on the card: as test 38.
- A fitted look replacing a built-in one: its name shows in the menu rows and the Fn panel, and a slot line naming
  the new id works.
- Its JPEG against the model (RAW+JPEG, then RAW Data Edit). `ep2look check` must be given the card file too, to
  recognise the shots.
- A broken file: the camera starts with the flashed looks.

After it passes, update `KNOWN` in `ep2fw/__main__.py`.

## Later

- **More than 25 looks** (extra places for your own, beside the flashed ones): the count and the slot defaults are
  fixed when the plugin is built, so it needs spare room built in. Not in the first version.
- Editing on the camera ([15-in-camera-editor](15-in-camera-editor.md)) could write this file, but that means card
  writes, which test 25 warns against.
