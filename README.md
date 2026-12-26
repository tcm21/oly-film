# oly-film

Film looks for Olympus cameras, flashed into the camera's firmware, and an experiment on a Panasonic. Status of each camera: [docs/notes/README.md](docs/notes/README.md).

| Camera | State |
|---|---|
| Olympus PEN E-P2, firmware 1.3 | Done: most of this page |
| Olympus XZ-1, firmware 1.5 | Works: looks picked by the picture mode, grain, menu rows ([below](#the-xz-1)) |
| Panasonic Lumix GF1, firmware 1.22 | Works, as an experiment: looks in its film modes ([below](#panasonic-lumix-gf1)) |

## Warning: use at your own risk

This project changes a camera's firmware. A bad flash, a power loss during a flash, a bug in this code or a mistake
in following the notes can leave the camera unusable ("bricked"), and it may void the camera's warranty. The code
and notes are provided as they are, without any warranty (see `LICENSE`). **The author takes no responsibility for any
damage to your camera, memory cards, photos or anything else, including a bricked camera.** Back up what you need,
read the notes first (start with [docs/notes/README.md](docs/notes/README.md) and the card flash procedure in
[docs/notes/common/03-card-flash-procedure.md](docs/notes/common/03-card-flash-procedure.md)), and flash only if you accept
that risk. The code has run only on the PEN E-P2 with firmware 1.3 and on the XZ-1 with firmware 1.5, and patched images run on one Lumix GF1 with firmware 1.22.

This is an independent project, not made, approved or supported by Olympus, OM Digital Solutions or Panasonic.
Their firmware images are not included and must not be redistributed.

## Layout

- `cameras/<id>/`: one folder per camera. `camera.toml` holds the model code, the stock image's name, size and
  sha256, the run base of the main code, the plugin's address and room, and the hashes that passed on the camera
  (`[known.plugin]`, `[known.image]`). `loader/` has the FLASH loader edits, `arch/` the plugin runtime. The E-P2's
  menu rows are put into the image by `olyfw/menurow.py`; the XZ-1's are made by its plugin (`plugin/xzlook/menu.c`).
- `olyfw/`: the image builder (`uv run olyfw --camera ep2 build ...`; `ep2fw` is the old name of the command).
  `looklab/`: the looks, `.cube` / XMP export and the editor (old name `ep2look`). `plugin/`, `sdk/`: the plugins
  and their runtime (each plugin: [Plugins](#plugins)).
- `looks/`: the looks, one JSON file each, and their order (see [Looks](#looks)). `cardlooks/`: look files for the card only, not flashed.
- `card/`: `FILMFX.CFG` with eight looks for the E-P2's list, and `everyday/` (another eight).
- `tests/`: the pytest suite (see [Test](#test)). `docs/`: [E-P2 port notes](docs/ep2-port.md) (addresses and evidence), the [menu row map](docs/menurow.md), and the notes below.
- `lumixfw/`: the Panasonic GF1 work, kept apart from the Olympus code: see the next section.
- `docs/notes/`: the project notes: status of each camera, the camera-test log, how each feature works, what failed and what is open (start with [docs/notes/README.md](docs/notes/README.md)).
- Not in this repository: the stock firmware images (Olympus's files, never committed; put them under `../firmware/<camera>-<version>/`, see the build section), and the author's own research folders (Ghidra project, test cards, analysis scripts). Notes that mention `flashtest/`, `research/` or `tools/` mean those.

New camera: add `cameras/<id>/camera.toml`, then the loader edits and `arch/`. `uv run olyfw --camera <id> build ...`
(`--camera` before `build`) puts the loader and the plugin into the image; only the E-P2 also gets menu rows there.

## Panasonic Lumix GF1

An experiment, not an Olympus camera: the E-P2 and XZ-1 camera tests and hashes do not cover it. Code in `lumixfw/`, tests in `tests/gf1/`, analysis scripts in `../tools/gf1/`, notes in [docs/notes/gf1/](docs/notes/gf1/README.md).

Works on one camera ([status](docs/notes/README.md#status)):

- **A look in each film mode.** Six colour film modes, and three black and white ones for the tone of a black and white look. All 25 looks are in the image, as film mode curves and colour tables; on the FILM MODE button's screen the rear dial picks the look, without a flash, and the camera keeps it. `looks/gf1.toml` gives the first choice. No loader and no plugin as on the Olympus cameras.
  With `looks = ""` under `[card]` there, only the slots' looks are built in (Standard B&W then goes with Standard), and a change of look is a flash.
  Portra 400 on a colour chart is about 3 of 255 from the look on average, in daylight and in lamp light; strong reds, blues and cyans miss most.
- **A look's warmth and toning,** by small changes of code (`gains.S`, `levels.S`). See [What each camera applies](#what-each-camera-applies).
- **Grain without a flash:** NOISE REDUCTION -2 at ISO 1600 to 3200 leaves most of the sensor's own noise, nearly all in brightness (GF1 test 13, [docs/notes/gf1/11-grain.md](docs/notes/gf1/11-grain.md)). Its size cannot be chosen. There is no grain at low ISO.
- **Backup and recovery:** the whole flash read over USB, and written back from the card with keys held at power-on. This does not help after a flash that stopped halfway.
- **The looks in movies too:** Portra 400 in Motion JPEG HD is 2 of 255 from the model (GF1 test 9). Live view gets the same curves and colour tables, and clips and photos agree within 1 to 3 of 255 (GF1 test 19); it has more noise, and the photo is slightly warmer. Not tried: AVCHD movies.
- **Manual exposure in movies,** with the dial on C1: aperture, shutter (1/30 to 1/4000) and ISO as set, and changed with the rear dial while recording. C1 is then a movie position: the shutter button starts a movie there.
- **Open gate, tried and dropped (Dec 25), left as an experimental option, off:** Motion JPEG VGA can record the 4:3 frame at 1216 x 912. The last rows are black and need a crop, and the camera cannot play these clips, so it gains little over HD. Both are set under `[movie]` in `looks/gf1.toml` (`manual`, `open_gate`; [docs/notes/gf1/15-video.md](docs/notes/gf1/15-video.md)).

![The FILM MODE screen four times: Portra 400 in Nature, Velvia 50 in Vibrant, Tri-X 400 in Dynamic B&W, and Nature one row down](docs/images/gf1-film-mode-screen.png)

*The FILM MODE button's screen: left and right pick the film mode, the rear dial (yellow sign) the look in it. Bottom right: one row down the dial changes the contrast, so the sign is gone.
Drawn in the simulator by the code of the image on the camera, in English; colours are approximate, live view and the title line are missing, and the -2 values are only the simulator's. A Japanese camera shows its menus in Japanese.*

How to use it, from the repository's root:

1. Back up the camera first: `uv run --group usb gf1usb read --stock <GF1__122.bin>`, and make a recovery file from the backup with `uv run gf1ahx make` ([docs/notes/gf1/10-recovery.md](docs/notes/gf1/10-recovery.md)).
2. Pick the looks in `looks/gf1.toml`, by hand or with `uv run looklab gf1pick [GF1 JPEG ...]`: a page on this computer that shows them on photos taken in Standard, contrast 0. Looks saved in the look editor can be used too.
3. `uv run looklab gf1build` (or the page's button) makes `out/gf1/slots/GF1__122.bin`. It counts the build number up each time, since the camera takes only an image with another number than its own.
   `uv run looklab gf1build --check` writes nothing: it says whether the slots file still gives the last image that passed on the camera (`lumixfw/known.toml`).
4. Copy the file to the card, put the card back in and check the copy with `uv run gf1fw check`. Then install it from the camera's update question in playback, with a full battery.
   Panasonic's own file goes back on the same way.

The tools (in detail: [docs/notes/gf1/19-how-to.md](docs/notes/gf1/19-how-to.md)):

- `looklab/gf1slots.py`, `gf1.py`, `gf1colour.py`: the slots, a look's tone as curves, its colour as colour tables. They stay in `looklab/` because they use the looks and the E-P2 camera model. `uv run looklab gf1` converts a single look to a text file.
  Do not commit such files: they are computed from the cameras' own curves.
- `lumixfw/patch.py` (`uv run gf1fw`): patches and checks the update file, a separate format. It changes the film modes' tables and a few known pieces of code, nothing else.
- `lumixfw/cardlooks.py` and `lumixfw/card/`: every look in the image, picked with the rear dial on the FILM MODE button's screen, and the film modes show the looks' names; `FILMFX.CFG` on the card says which looks the dial offers. **The dial, the names and the look beside the film mode work on the camera (GF1 tests 20 to 22, Dec 25); reading the card is tested in the simulator only** ([docs/notes/gf1/16-card-looks.md](docs/notes/gf1/16-card-looks.md)). `uv run looklab gf1card` writes the file.
- `lumixfw/minshutter.py` and `lumixfw/shutter/`: a minimum shutter speed for ISO AUTO, in Panasonic's own menu row MIN. SHTR SPEED (`min_shutter` in `looks/gf1.toml`). Works on the camera (GF1 test 23, Dec 26) ([docs/notes/gf1/20-min-shutter.md](docs/notes/gf1/20-min-shutter.md)).
- `lumixfw/isomax.py` and `lumixfw/isomax/`: ISO LIMIT SET at OFF lets ISO AUTO go up to 3200, not 400 (`off_is_max` in `looks/gf1.toml`). Works on the camera (GF1 test 24, Dec 26) (same page).
- `lumixfw/usbread.py` (`uv run --group usb gf1usb`): read-only backup of the flash over USB.
- `lumixfw/ahx.py` (`uv run gf1ahx`): recovery file from a backup or the stock file.

## The E-P2

Film looks for the Olympus PEN E-P2 on firmware 1.3. Everything is flashed into the camera's
firmware, so nothing needs to be on the SD card. A FILMFX.CFG on the card picks the looks and sets a few options (such as `filmlook.name`),
and a FILMFX.LKS replaces looks with your own (camera test 39).

![The same scene with the look off and four looks, each made by the camera](docs/images/looks-same-scene.jpg)

*One scene, shot once as RAW+JPEG with FILM LOOK off, then developed in the camera with RAW Data Edit: stock, Portra 400, Velvia 50, Tri-X 400 and Kodak Gold.*

- **On the camera now is an older plugin** (test 93): one look, strength and grain for all picture modes, set by three rows in Shooting Menu 1.
  The looks by picture mode below, without a strength and with their rows on the Picture Mode pages, are in the code and passed from the
  card (camera test 95), not flashed yet ([how it works](docs/notes/ep2/21-looks-by-picture-mode.md)).
- **Plugin** (`plugin/filmlook/`): hooks the camera's tone curve and colour matrix and applies one of
  25 film looks to live view and JPEGs. With Fn FUNCTION set to OFF, the Fn button opens the look panel.
  It does nothing in the menus, at any level, or on the super control panel (tests 23, 27, 28). In ART and SCN, where
  the menu greys the film rows, there is no look and no grain, and Fn does nothing (test 38).
- **A look for each picture mode:** Vivid, Natural, Muted and Portrait each have their own look and grain, picked in the camera
  and kept over power-off (`kept.c`). First: Velvia, OFF, Portra 400 and Gold 200, grain OFF. Monotone, i-Enhance and Custom stay
  as Olympus made them. A look is the same whichever mode picked it: the camera builds it on Natural, gradation Normal.
- **The list of looks:** the up to eight that `filmlook.slot1` to `filmlook.slot8` in FILMFX.CFG name, or all 25 without such a line or
  without the file. A mode whose look is not in the list has none, and has it again with a list that does.
- **Highlight and Shadow** (camera test 53 passed from the card, test 56 flashed): a look's `"curve"` moves the camera's tone curve,
  in live view and JPEGs. Highlight + lifts the upper tones, Shadow + darkens the lower ones;
  black and white stay. Looks with one: CineStill 800T, Vision3 250D, Reggie Portra, Reggie Superia.
  `filmlook.tonecurve=off` in FILMFX.CFG leaves the camera's curve. A look from the card can have one too (camera test 64).
- **Split toning** (camera test 58 passed from the card, test 62 flashed): a look's `"toning"` tints the shadows or highlights, in live view
  and JPEGs. Looks with one: Ektachrome, Kodachrome, Velvia. `filmlook.toning=off` in FILMFX.CFG
  turns it off. A look from the card can have it too (camera test 64), and the editor shows and saves it (Color Grading, test 89).
- **Look panel** (`panel.c`): two lines over live view: the look and the grain (OFF,
  LOW, STANDARD, HIGH) of the picture mode set now. It does not open in a mode without looks. UP and DOWN pick a line, LEFT and RIGHT change it, OK or Fn closes. While it is open the
  camera does not get the arrows or OK. `filmlook.panel=off` brings back a step through the looks per press. Passed
  flashed with per-slot values (test 28); the settings version passed camera test 38.
- **Look tag** (Dec 18; passed on the camera flashed, camera test 47): the look's short name stays at the bottom left of the
  shooting screens, left of the shutter speed. None with the look at OFF, in ART and SCN, in a picture mode without looks, under the look
  panel, or on screens that are not shooting screens (`docs/notes/ep2/17-look-tag.md` has the rules). `filmlook.tag=off` in
  FILMFX.CFG removes it.
- **Grain** (camera test 35 from the card, test 36 flashed): for JPEG stills the camera's noise filter keeps less of its brightness filtering,
  so the grain is the sensor's own noise, with colour noise still removed. More of it at higher ISO, little at ISO 200;
  live view and the review picture show none. LOW, STANDARD and HIGH are 1/3, 2/3 and all of the filtering given up. From ISO 3200 HIGH is held at
  STANDARD, where the camera compresses hard (`filmlook.graincap=off` lifts that, meant for Super Fine). It goes with a
  look: with FILM LOOK at OFF there is no grain.
- **Grain texture** (`grain.c`; flashed Dec 22, camera test 88): with a look, LOW, STANDARD and HIGH mix the
  camera's own grain (Grainy Film's texture) into full-size JPEGs, at 1/8, 1/4 and 1/2 strength, at ISO up to 2304. About 1.2 s more a photo.
  RAW + JPEG has it too. Everything else (ISO above that, other sizes, no memory free, as in the first photos of a sequence) gets the grain above. RAW Data Edit gives the texture. `filmlook.graintexture=off` turns it off.
  In Large Fine the camera compresses HIGH hard; Super Fine does not have that. HIGH makes bright areas (200 to 240 of 255) about 5 brighter (test 86).
- **Look name on screen** (with `filmlook.panel=off`): an Fn step shows the look's name over live view for 1.5 seconds (`filmlook.name=off` in
  FILMFX.CFG turns it off). Passed on the camera (test 20), with a very rare flicker;
  in playback it can stay up to 1.5 seconds.
- **Menu rows** (`pages.c`): Shooting Menu 1 > Picture Mode > right arrow on Vivid, Natural, Muted or Portrait has two more rows, FILM LOOK (OFF and
  the looks of the list) and FILM GRAIN (OFF, LOW, STANDARD, HIGH), each for that mode only. The plugin adds them while the camera runs. The
  older image on the camera has three rows in Shooting Menu 1 itself (camera test 37); there FILM LOOK and FILM GRAIN go with the picture mode set
  now, and FILM STRENGTH does nothing with this plugin.
- **Warmth** (camera test 40 passed from the card): a look's `"warmth": [R, B]` (per mille, -300 to 300) scales the camera's red and
  blue white balance gains while the look is on; `[38, 40]` is what G-M G-2 does. `filmlook.wbr` and
  `filmlook.wbb` in FILMFX.CFG add to it. A card look carries it as an optional field (`...|127,0,0|38,40`). The 12 flashed looks that had a recipe `wb_shift` have ten times it as `warmth` (Portra 400 `[20, -40]` and Kodak Gold `[30, -50]` were chosen on the camera in test 42, the other ten judged fine on it on Dec 21); the rest have none, and `wb_shift` is only the recipe's stored value. passed from the card (test 41); flashed, the warmth of every look matches the model (test 43, Dec 18). See `docs/ep2-port.md`, Hook points.
- **Look name in the photo** (camera test 49 passed from the card, test 50 flashed): each photo's ImageDescription, the caption field,
  gets the look and grain it was made with (`Portra 400 Grain Low`; grain is Off, Low, Med or High), also
  on a RAW Data Edit. With the look OFF, and in ART and SCN, it keeps the camera's `OLYMPUS DIGITAL CAMERA`.
  `filmlook.exif=off` in FILMFX.CFG leaves the field to the camera.
- **Look pick on RAW Data Edit** (camera test 55 passed from the card, test 56 flashed): on its Execute / Cancel dialog LEFT and RIGHT
  step CURRENT (the default: the look of the picture mode set now), Off and the looks of the list, named left of the buttons with the
  grain. The pick is for developing: no mode's look is changed, and live view drops the pick. The
  dialog is recognised from the screen: its layout and "RAW" in its title (`docs/notes/ep2/15-in-camera-editor.md`). The plugin
  keeps LEFT and RIGHT from the camera there (stock LEFT goes back).
- **The pick on the photo** (`preview.c`; flashed Dec 23, camera tests 91 and 93): the photo behind that dialog changes to the picked
  look, developed from the RAW at screen size, without the grain. Non-4:3 photos keep the name only.
  `filmlook.rawpreview=off` turns it off.
- **No card writes**: the plugin only reads the card, so it cannot write while the camera saves a photo, which likely broke
  one in test 25. FILMFX.CFG is read at every boot and stays. Builds up to camera test 62 used the name `FOVEA` for these card files
  (`.CFG`, `.LKS`, `FOVEADEV.BIN`): those are not read any more, so rename them.
  `filmlook.debuglog=on` writes FILMFX.LOG for camera tests, once no photo was made for 15 s.
- **FLASH loader**: at boot it copies the plugin from the firmware image to RAM and starts it.

The camera's own Art Filters are left as Olympus made them.

On the camera (rear screen, photographed):

| | |
|---|---|
| ![Shooting Menu 1 with the three film rows](docs/images/camera-menu-rows.jpg) | ![The FILM LOOK pick list](docs/images/camera-film-look-popup.jpg) |
| *The three menu rows of the older plugin: FILM LOOK, FILM STRENGTH and FILM GRAIN.* | *The FILM LOOK list: OFF and the look slots.* |
| ![The look tag at the bottom left of the shooting screen](docs/images/camera-look-tag.jpg) | ![The look panel over live view](docs/images/camera-look-panel.jpg) |
| *The look tag (GOLD) at the bottom left of the shooting screen.* | *The look panel on Fn, of the older plugin: the look, its strength and the grain.* |
| ![RAW Data Edit with a look picked](docs/images/camera-raw-data-edit-pick.jpg) | ![RAW Data Edit on CURRENT](docs/images/camera-raw-data-edit-current.jpg) |
| *RAW Data Edit: LEFT and RIGHT pick a look (here Vision3 250D) for developing the RAW.* | *CURRENT develops with the settings as they are (here Kodak Gold).* |
| ![The film rows greyed out in SCN](docs/images/camera-scn-greyed.jpg) | |
| *In SCN (and ART) the film rows are greyed out and no look is applied.* | |

Status: the current camera image and its test are in [docs/notes/README.md](docs/notes/README.md); each test's result is in
[docs/notes/ep2/04-camera-tests.md](docs/notes/ep2/04-camera-tests.md). The `[known.*]` hashes in `cameras/ep2/camera.toml` are
the last ones that passed on the camera.

## The XZ-1

The same looks on the XZ-1's own plugin (`plugin/xzlook/`), flashed. The picture mode picks the look: Vivid, Natural, Muted and Portrait each have their own, in photos, live view and movies.
Each of these modes has two more rows on its page (Camera Menu, Picture Mode, right arrow): **Film Look** and **Grain**. The camera keeps the choices over power-off. `FILMFX.CFG` on the card can set them too, and says which 11 looks the list offers.
The grain is the camera's own texture, in full-size photos with a look up to ISO 800. Monotone, art filters and scene modes stay the camera's own. More in [docs/notes/xz1/](docs/notes/xz1/README.md).

On the camera (rear screen, photographed, then straightened and the reflections taken out; this camera's menus are in Japanese):

| | | |
|---|---|---|
| ![The page of Vivid with the rows Film Look and Grain](docs/images/xz1-menu-rows.jpg) | ![The Film Look list](docs/images/xz1-film-look-list.jpg) | ![The page of Natural with Film Look off and Grain grey](docs/images/xz1-grain-grey.jpg) |
| *The page of Vivid, with Film Look and Grain under the camera's four rows.* | *The Film Look list: Off, then the looks.* | *With Film Look at Off, Grain is grey: there is no grain without a look.* |

## Build

You need [uv](https://docs.astral.sh/uv/) (or Python 3.12 or newer), the `mn10300-elf` cross toolchain
(GCC 16.2 and binutils, as used for test 14) and the stock E-P2 1.3 image
`OLY_E_070_1302_0000_0000.BIN` (sha256 `c2b0adb1…c6c51df7`). Neither the stock image nor any image
built from it belongs in this repository.

```
uv run olyfw build --stock path/to/OLY_E_070_1302_0000_0000.BIN
```

Works on Linux and Windows. It writes:

- `out/card/DCOLYMP/E0709999.BIN`: the firmware to flash
- `out/card/FILMFX.CFG`: the slot settings
- `out/plugin/FILMFX.BIN`: the plugin alone. Copied to the card root as `FILMDEV.BIN`, it replaces the
  flashed plugin, for development.

Then it prints each result's sha256 and says whether it is identical to the last camera-tested
build. `uv run olyfw check out/card/DCOLYMP/E0709999.BIN --stock <stock>` walks the built menu
tables and lists every changed byte range.

Toolchain lookup: `$EP2_TOOLCHAIN` (the install prefix, holding `bin/mn10300-elf-gcc`), then `PATH`,
then `/opt/mn10300-elf`. On Windows without a native toolchain, the plugin is built inside WSL:
the default distro, or `$EP2_WSL_DISTRO`. That distro needs `python3` 3.11 or newer and the toolchain.
The image step always runs on the host.

## Looks

Each look is one JSON file in `looks/`: the values the camera gets (colour matrix, picture mode
fields, Highlight and Shadow, toning) and the ones only stored for later (white balance shift, grain,
halation and so on). `looks/index.json` gives their order, which is their number in the camera. `looklab/looks.py`
describes the fields. After changing a look, write the plugin's table from the files:

```
uv run looklab header
```

The plugin uses the matrix, the label, the menu name, the warmth, Highlight and Shadow, the toning and the picture
fields but the noise filter.
A change to `looks/` needs a rebuild, a flash and a camera test. The card file below does not.

### What each camera applies

Of the 16 attributes of a look file that affect the picture, the code applies these. Update this table in the same commit as any
change to what a camera applies.

| Attribute (look file key) | E-P2 | XZ-1 | GF1 |
|---|---|---|---|
| Colour matrix (`matrix`) | Yes | Yes | Approximate |
| Contrast (`picture`) | Yes | Yes | Yes |
| Saturation (`picture`) | Yes | Yes | Yes |
| Sharpness (`picture`) | Yes | Yes | No |
| Noise filter (`picture`) | No | No | No |
| Highlight (`curve`) | Yes | Yes | Yes |
| Shadow (`curve`) | Yes | Yes | Yes |
| Warmth (`warmth`) | Yes | Yes | Yes |
| Shadow toning (`toning`) | Yes | Yes | Partly: with the warmth, one tint for both, roughly; apart in photos with `shadows = true` |
| Highlight toning (`toning`) | Yes | Yes | Partly: the same |
| R, G, B and Y maps (`maps`) | No | No | Partly: merged into one brightness curve |
| Grain level (`grain`) | No: set on the camera | No: set on the camera | No |
| Grain size (`grain`) | No | No | No |
| Halation (`halation`) | No | No | No |
| Color Chrome effect (`color_chrome`) | No | No | No |
| Color Chrome FX Blue (`color_chrome`) | No | No | No |
| **Applied** | **9** | **9** | **9** |
| Looks from a card file (`FILMFX.LKS`) | Yes, the same 9 | No | Not yet: `FILMFX.LKG`, the same 9, tested in the simulator only |

- The Olympus cameras add grain at the level set in the menu (on the XZ-1 also in `FILMFX.CFG`), not the look's own. The GF1 adds none; its NOISE REDUCTION setting decides how much of the sensor's noise stays.
- The GF1's black and white film modes take the tone only, not the matrix or saturation. One tint for all of them can be set by hand (`bw` in `looks/gf1.toml`).
- The GF1's warmth and toning need a change of code (`lumixfw/gains.S`). They work on a camera (GF1 test 7, Dec 24); the black and white tint is measured on Panasonic's own setting (Dec 25), not yet built into an image. A second one (`lumixfw/levels.S`) tints the shadows of photos apart from the highlights (GF1 test 8, Dec 25: right on the camera). It changes the RAW files too, so it needs `shadows = true` in `looks/gf1.toml` (on in the file kept here).
- On the GF1, auto exposure has a shift of its own in Vibrant (+1/3 stop), Smooth (-1/3) and Smooth B&W (+2/3). A build takes it out of a slot that holds a look (GF1 test 11, Dec 25: right on the camera).
- `wb_shift` is not counted: it only records the recipe's value.

## Your own looks from the card

```
uv run looklab card Gold200=out/fits/MyFilm.json [REPLACE=LOOKFILE ...]
```

writes `out/FILMFX.LKS`; copy it to the card root. Each entry replaces one flashed look (not OFF) with the
look file named, whose file name is the new look's id (at most 14 letters, digits and `_`, and not the id
of another look). The new look takes the old one's place in every menu slot that held it. A FILMFX.CFG line
may name the new id; one naming the replaced id is no longer known and is left out.

- The label (14) and menu name (7) may use A-Z, 0-9, space and `- . < > % /`.
- After the picture fields come three optional fields, each there only when a later one is: warmth
  (`|38,40`), Highlight and Shadow in tenths of a step (`|-35,5`, -40..40) and toning, shadow then highlight R, G, B
  per mille (`|-10,0,20,30,-5,0`, -100..100). A look without them writes the lines it wrote before. The plugin of camera test 64 (passed Dec 20) reads Highlight, Shadow and toning from the card. The
  plugin of test 63 and before refuses a line of 8 or more fields, and drops that look.
- A matrix that reaches further than the flashed looks' is refused, and so is one the camera composes to the same
  matrix as another look's: photos could not be told apart.
- The camera reads the file at power-on, so switch off and on after a change. Delete it to get the
  flashed looks back.
- A wrong entry is dropped without a word: the menu still shows the old name.
- To compare photos taken with card looks: `looklab check PHOTOS --stock ... --card out/FILMFX.LKS`.

This needs the plugin of camera test 39 or later.

## Camera model

`looklab/camera.py` predicts, from a stock JPEG, the JPEG the camera gives with a look on: the
gamma curve, the look's toning, the contrast curve on brightness, the
look's Highlight and Shadow, the composed colour matrix
and the Cb / Cr gains, with the saturation step as a further gain (-2 to +2, measured Dec 21: x0.81, 0.90, 1.00, 1.09, 1.21).
The curves are read from the stock image. It is the base for `.cube` export and fitting. To check
it, shoot RAW+JPEG with FILM LOOK OFF, develop each RAW again in RAW Data Edit with looks on, copy
the JPEGs into one folder and run:

```
uv run looklab check path/to/photos --stock path/to/OLY_E_070_1302_0000_0000.BIN
```

## .cube files

```
uv run looklab cube --stock path/to/OLY_E_070_1302_0000_0000.BIN [--size 33] [LOOK ...]
```

writes `out/cubes/<look>.cube`, for all 25 looks unless some are named. A cube goes from the
camera's stock JPEG (P / Natural, sRGB) to the JPEG with the look. It is
what the camera does with the look, by the camera model, not the recipe the look came from:
Color Chrome, white balance shift and fitted maps are not applied by the
plugin, so they are not in the cube. Comment lines in each file say what that look leaves out.
Do not commit cubes: they are computed from the firmware's tone curves.

## Lightroom profiles

```
uv run looklab xmp --stock path/to/OLY_E_070_1302_0000_0000.BIN [LOOK | FILE.json ...]
```

writes `out/xmp/E-P2 <look>.xmp`, for all 25 looks unless some are named; a look file (from `fit`, or your
own) works too. Each is a profile holding the same table as the cube, at 32 points a side. In Lightroom
Classic: File > Import Develop Profiles and Presets, then Profile (the Browse grid) > group "E-P2 film".
The Amount slider fades it, and every other slider still works on top.

- On the camera's own stock JPEGs it shows the look as the camera applies it: Kodak Gold matched the camera's own Gold JPEG with error 0.18 (Oklab x100, block means), against 1.3 or more for the other looks.
- On RAW files it is an approximation: the table expects the E-P2's JPEG, and gets Lightroom's rendering.
  `--base "Camera Natural"` names Lightroom's copy of the camera's own picture mode as the profile to develop
  with first. Measured on one shot, it is no nearer than Lightroom's own pick (error 1.5 against 1.3), so it is off by default.
- The table itself cannot be edited in Lightroom. Bringing edits back to the camera is not built.
- Do not commit profiles: they are computed from the firmware's tone curves.

## The look editor

```
uv run looklab edit path/to/PHOTO.JPG --stock path/to/OLY_E_070_1302_0000_0000.BIN [--target FILE]
```

then open the address it prints (this computer only). Sliders named as in Lightroom,
shown on camera JPEGs as the camera would make them: the same model as `check`, which is what the picture is
worth. With Kodak Gold on one stock shot it came within 0.18 (Oklab x100, block means, p90 0.32) of the camera's
own Gold JPEG. Start from any flashed look or one in `out/fits/`; "Save look" writes `out/edits/<id>.json` and
shows the `card` command that puts it on the camera.

![The look editor: the camera's stock JPEG, the same photo with Kodak Gold as the camera would make it, and the sliders](docs/images/editor-look.jpg)

*The editor with Kodak Gold loaded: the camera's stock JPEG on the left, the look as the camera would make it on the right.*

![The editor's lower sidebar: Save for the camera, Lightroom export and the eight slots](docs/images/editor-save-and-slots.jpg)

*Further down the sidebar: saving a look for the camera, `.cube` and Lightroom exports, and the eight slots that "Write FILMFX.CFG" puts on the card.*

The names are Lightroom's, the units are the camera's:

| Sliders | In the look file |
|---|---|
| Temp, Tint | `warmth`: half the difference and half the sum of the red and blue gains, per mille |
| Highlights, Shadows | `curve`, in steps; Shadows + brightens, the opposite sign of the file's `shadow` |
| Saturation, Hue | `matrix`: colour strength less 100%, and a hue turn in degrees |
| B&W Mix | `matrix`: the grey's red, green and blue weights |
| Color Grading, Shadows and Highlights | `toning`: the three per mille offsets as hue, saturation and brightness |
| Camera Contrast, Camera Saturation, Sharpness | `picture`, -2 to +2, or the camera's own |
| Advanced: channel mixer | `matrix`: how much of each channel goes into the others |

"Download .cube" and "Download Lightroom profile (.xmp)"
(sidebar) give the look as on the page, from the stock JPEG, warmth included, with no card limits: the same
files as `looklab cube` and `looklab xmp`.

`--target` adds a third picture, from a `.cube`, profile `.xmp` or exported chart, with its difference from the
look, to steer towards.

- Photos must be E-P2 JPEGs as the camera wrote them, taken with FILM LOOK off.
- Sharpness, the noise filter, and grain are not shown in the preview.

**The eight slots.** The bottom of the sidebar has a picker for the eight FILM LOOK slots: each takes a flashed look
or one of your look files (`out/edits`, `out/fits`). "Write FILMFX.CFG" writes `out/slots/FILMFX.CFG` (the options of
`card/FILMFX.CFG` stay) and, if a slot holds your own look, `out/slots/FILMFX.LKS`, in which each of your looks takes over
a flashed look that no slot uses. Copy both to the card root. A look can sit in one slot only; a file the card
refuses (see "Your own looks from the card") is reported on the page. Passed on the camera (test 89).

## Editing a look in Lightroom

```
uv run looklab chart
uv run looklab fit "path/to/exported chart.jpg" --stock path/to/OLY_E_070_1302_0000_0000.BIN --id MyLook --label "My Look" --tag MINE --menu MINE
```

1. Import `out/chart/E-P2 chart.jpg` into Lightroom. Press Reset, with no import preset and no Auto.
2. Apply a profile to start from (such as "E-P2 Kodak Gold") if wanted, then edit.
3. Export: full size, sRGB, JPEG quality 100, output sharpening off, no watermark.
4. `fit` the export. Then `card` puts the look on the camera (see "Your own looks from the card").

Check the path once: exporting the unedited chart should fit to about no change.

A look is one colour change for every pixel. Tone Curve, Color Mixer, Color Grading, Calibration,
Exposure, Contrast, White Balance, Vibrance and Saturation are that kind. Vignette, masks, grain,
Dehaze, Clarity, Texture, Highlights, Shadows, Whites and Blacks depend on the place or the picture;
the chart holds repeated colours and is refused when they come out differently.

The camera has only a matrix, warmth, Highlight and Shadow, toning, contrast and saturation, so much of an edit can be lost. In `fit`'s
output, compare "mean" (what is left over) with "untouched" (the size of your whole edit).

## Fitting a look to a .cube or profile

```
uv run looklab fit film.cube|film.xmp --stock path/to/OLY_E_070_1302_0000_0000.BIN [--id ID] [--label L --tag T --menu M]
```

finds the colour matrix, warmth, Highlight and Shadow, toning, contrast and saturation whose look comes nearest to the cube, and writes
`out/fits/<id>.json` and, beside it, the cube of that look, to compare with the one you gave. The
cube must take the camera's stock JPEG (sRGB, 0 to 1) to the wanted one; cubes made for log or
video footage do not fit. It reports the Oklab error, and that of the grey axis on its own: the matrix
leaves greys alone, so only the warmth, Highlight and Shadow, and toning can follow warm or cool greys; lifted blacks stay as error. The look is not
added to `looks/`: that changes the plugin and needs a flash and a camera test.

A `.xmp` is read only if it holds a table (`crs:RGBTable`), as profiles do; its colour space is converted.
Slider presets have none and are refused, and sliders beside a table are not read (the command names them).
Adobe's own profiles expect a RAW on their base profile, so fitting one to the camera's JPEG is approximate.

## Test

```
uv run pytest -rs
```

The suite has five parts. Each test file is in exactly one (`PARTS` in `tests/conftest.py`; a new file must be added there):

| Part | Covers | Run |
|---|---|---|
| `looks` | the looks, the camera model, the editor | `uv run pytest -rs -m looks` |
| `plugin` | the plugins and the runtime, in the simulator or built for the host | `uv run pytest -rs -m plugin` (in WSL) |
| `firmware` | the image builder, the loaders, the checks on built code | `uv run pytest -rs -m firmware` (in WSL) |
| `gf1` | the Panasonic GF1 | `uv run pytest -rs -m gf1` |
| `docs` | the Markdown pages against the repository (seconds) | `uv run pytest -rs -m docs` |

While working, run only the parts the change can break:

| Change in | Parts |
|---|---|
| `looklab/` | `-m "looks or gf1 or (plugin and not sim)"` (`plugin` checks its C code against the model) |
| `plugin/`, `sdk/` | `-m "plugin or firmware"` |
| `olyfw/`, `cameras/` | `-m "firmware or plugin"` |
| `lumixfw/` | `-m gf1` (on Windows also in WSL: the simulator tests) |
| any `.md` page, or a file added, moved or removed | `-m docs` |
| `looks/` (the plugin's table is made from it), or several of these | all tests, without `-m` |

Before a commit, and before an image or plugin goes to the camera, all tests must pass. Run them in one command, without `-m`
(about 2 minutes; one after another the parts take longer). It uses 8 processes (`-n 0` for one, for a debugger or a single
test), so do not start parts beside it: they only compete. Fix a part that fails and run that part again, not the ones that passed, unless the fix touches their code.

Two more markers narrow a part: `slow` (fits looks or compares with the camera's photos; `-m "looks and not slow"` is the
quick half) and `sim` (`test_ep2_sim.py` and `test_preview.py`).

The simulator tests need the toolchain with its GDB simulator (`mn10300-elf-run`) natively, so on
Windows they skip. To run everything there, use WSL, with its own virtual environment so that the
Windows `.venv` stays usable (from the repository, needs uv in the distro):

```
wsl -- bash -lc 'UV_PROJECT_ENVIRONMENT=$HOME/.cache/oly-film-venv uv run pytest -rs'
```

The tests on the stock image skip without it: `$EP2_STOCK`, or `OLY_E_070_1302_0000_0000.BIN` in `../firmware/ep2-1.3/`, beside
the repository.

| Path in `tests/` | What it covers |
|---|---|
| `test_ep2_sim.py`, `sim/runtime/` | The runtime (file layer, USB gate, log and cfg basics) and the film-look plugin's hooks, menu row and Fn button, and a hook or task that does not start, in the simulator |
| `test_card_files.py` | The settings files in `card/`: every line is an option the plugin has, with a value it takes |
| `test_flashboot.py`, `sim/loader/` | The FLASH loader: pinned bytes and boot scenarios |
| `test_fwapi.py`, `test_container.py`, `test_payload.py` | Firmware API generator, `.BIN` container, FILMFX.BIN packing |
| `test_isa.py` | Only instructions the camera's CPU has: every plugin and both loaders against the forms Olympus's own code uses (`olyfw/isa.py`). `olyfw plugin` and `build` stop on a foreign one and print a note on an unproven one: after a camera test has run it, name it in `cameras/ep2/arch/target.toml` `[isa]` |
| `test_align.py` | No word or halfword access at a misaligned address, which the camera may trap on and the simulator does not: every plugin and both loaders (`olyfw/align.py`). `olyfw plugin` and `build` stop on a certain one and print a note on an odd offset from an unknown base |
| `test_irqoff.py` | No loop, firmware call or call through a pointer while interrupts are off, but for the ones named in `[irq_off]` of `target.toml` and `plugin.toml` (`olyfw/irqoff.py`). `olyfw plugin` and `build` print a note on any other: keep it short and name it with the reason, or move it out |
| `test_plugin_build.py`, `test_image.py` | The plugin builds; the image built from stock passes `olyfw check` |
| `test_camera.py` | The camera model: the composed matrices match the camera's, photo grouping, and the error on real photos (skips without the photos: `$EP2_PHOTOS` or `flashtest/ep2/cameramodel`, and `flashtest/ep2/cameramodel2`) |
| `test_cube.py` | `.cube` read, write and apply, the export, and exported cubes against the real photos (skips like `test_camera.py`) |
| `test_fit.py` | Fitting: every look comes back from its exported cube; synthetic cubes; the command |
| `test_lookfile.py` | The card file: what `looklab card` writes, the plugin's parser reads; wrong entries leave the flashed look (needs a host gcc) |
| `test_editor.py` | the look editor: sliders and looks, the preview against the model, saving, the server |
| `test_preview.py` | the picked look on RAW Data Edit's photo (`preview.c`), in the simulator |
| `test_chart.py` | the colour chart: written, edited in simulation, read back, refused when edits are local |
| `test_xmp.py` | Lightroom profiles: the encoding, reading back, other colour spaces, export then fit |
| `test_looks.py` | The look files: `film_looks.h` is what they generate, their order, bad files are refused |
| `test_tonecurve.py`, `test_toning.py` | The plugin's Highlight and Shadow, and toning, against the camera model's formulas |
| `test_osdtext.py` | The look's name on the screen: every label fits, and removing it puts back what was under it |
| `test_filmgrain.py` | The E-P2's grain texture (`grain.c`), in the simulator |
| `test_toneprobe.py`, `test_colourprobe.py`, `test_memcheck.py` | The card diagnostics of these names, in the simulator |
| `test_xz1_image.py`, `test_xz1_loader.py` | The XZ-1's runtime, image and loader edits against its stock image |
| `test_pages.py` | The E-P2's rows on the Picture Mode pages, in the simulator with the camera's own menu and settings code |
| `test_kept.py` | The E-P2's kept looks and grain, in the simulator with the camera's own code that saves and loads its settings |
| `test_xzlook.py`, `test_xzgrain.py`, `test_xzmenu.py`, `test_xzsaved.py` | The XZ-1's looks, grain texture, menu rows and kept choices, in the simulator |
| `test_docs.py` | The Markdown pages: links and headings, every page in an index, the status table against the camera-tested hashes, and paths and commands that exist |
| `gf1/` | The Panasonic GF1: update file, recovery file, USB backup, curves and colour tables, code changes, looks on the dial |

## Flash

Use a full battery and take the lens off.

1. Copy `out/card/DCOLYMP/` to a FAT32 card. No other `?070????.BIN` file may be on the card.
2. Hold **OK** and switch on. The LED lights; release OK and leave the camera alone.
3. When the LED blinks rapidly, the update is done. Switch off and on.
4. Delete `DCOLYMP` from the card, then copy `out/card/FILMFX.CFG` to the card root.

Keep a labelled recovery card (the stock 1.3 image as `DCOLYMP/E0709999.BIN`). Delete the update file from shooting cards after flashing. Never run a USB or PC update with `FILMFX.BIN` or `FILMDEV.BIN` on the card. A spare body is the safer place to try a new patch site.

Recovery: flash the stock 1.3 image the same way (as `DCOLYMP/E0709999.BIN`). The card updater runs
before any of this repository's code or menu data.

## Plugins

| Path | What |
|---|---|
| `plugin/filmlook/` | The E-P2's film looks, in its image. `film_looks.h` is the look table, generated |
| `plugin/xzlook/` | The XZ-1's film looks, grain and menu rows, in its image |
| `plugin/xzgrain/` | Diagnostic for the XZ-1: colour stills with the camera's own grain texture, off, LOW, STANDARD and HIGH by turns, in the camera's own colours (XZ-1 camera test 10, passed). Not in the image; `uv run olyfw --camera xz1 plugin --name xzgrain`, then copy `out/xzgrain/FILMFX.BIN` to the card as `FILMDEV.BIN` |
| `plugin/screenprobe/` | Diagnostic: on each Fn release, saves the screen layers to the card (camera test 44, for the look tag). Not in the image; `uv run olyfw plugin --name screenprobe`, then copy `out/screenprobe/FILMFX.BIN` to the card as `FILMDEV.BIN` |
| `plugin/toneprobe/` | Diagnostic for split toning: reads the three channel curve tables back on every pass; Fn writes the gamma curve with red lowered (camera test 57: the tint shows in P mode). Not in the image; `uv run olyfw plugin --name toneprobe`, then copy `out/toneprobe/FILMFX.BIN` to the card as `FILMDEV.BIN` |
| `plugin/rawprobe/` | Diagnostic: logs presses with what the RAW Data Edit dialog test says, still builds and EXIF writer calls; Fn saves the screen (camera test 48: its dialog test also matches the erase confirm). Not in the image; `uv run olyfw plugin --name rawprobe`, then copy `out/rawprobe/FILMFX.BIN` to the card as `FILMDEV.BIN` |
| `plugin/keyprobe/` | Diagnostic: logs what the buttons post. Not in the image; `uv run olyfw plugin --name keyprobe`, then copy `out/keyprobe/FILMFX.BIN` to the card as `FILMDEV.BIN` |
| `plugin/colourprobe/` | Diagnostic for a new camera: logs which colour matrix, curves and sharpening the camera itself uses; `decode.py` makes tables of the log (XZ-1 camera test 4, passed). Not in the image; `uv run olyfw --camera xz1 plugin --name colourprobe` |
| `plugin/memcheck/` | Diagnostic for a new camera: does anything else use the memory a plugin is loaded into (XZ-1 camera test 3, passed). Not in the image; `uv run olyfw --camera xz1 plugin --name memcheck` |
| `plugin/hello/` | The smallest plugin, for the first test of a new camera: writes a few lines to `FILMFX.LOG` (XZ-1 camera test 2, passed). Not in the image; `uv run olyfw --camera xz1 plugin --name hello` |

## Credits

Built on [fovea](https://github.com/leanderkuehnel0/fovea) (MIT, Josef Gajdusek): its SDK, firmware API
generator, container format and loader are the base of `sdk/`, `olyfw/` and `cameras/ep2/` (`arch/`, `loader/`). The menu row
follows [pen-ep-mods](https://github.com/Ilia/pen-ep-mods)' E-P1 PEAKING row. See NOTICE.md.
