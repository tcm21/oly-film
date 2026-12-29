# The E-P2: every feature in detail

What the film looks do on the PEN E-P2 (firmware 1.3), with the camera test that passed each part. Installing and daily use: [README.md](../README.md).
What is on the camera now: [the status table](notes/README.md#status); each test's result: [04-camera-tests.md](notes/ep2/04-camera-tests.md).

## Options in FILMFX.CFG

The file goes in the card's root and is read at power-on. Every line is optional. [card/FILMFX.CFG](../card/FILMFX.CFG) is an example.

| Line | Without it | What it does |
|---|---|---|
| `filmlook.slot1=` to `filmlook.slot8=` | all 25 looks | The looks the list offers, by file name in `looks/` without `.json` |
| `filmlook.panel=off` | on | No look panel: Fn steps through the looks |
| `filmlook.name=off` | on | With the panel off: no look name on an Fn step |
| `filmlook.tag=off` | on | No look name at the bottom left of the shooting screen |
| `filmlook.exif=off` | on | No look name in the photo's caption field |
| `filmlook.graintexture=off` | on | Grain from the sensor's noise only, without the camera's own texture |
| `filmlook.graincap=off` | on | HIGH grain stays HIGH from ISO 3200 |
| `filmlook.tonecurve=off` | on | No Highlight and Shadow |
| `filmlook.toning=off` | on | No split toning |
| `filmlook.rawpreview=off` | on | RAW Data Edit shows the pick's name only, not its picture |
| `filmlook.wbr=`, `filmlook.wbb=` | 0 | More red or blue for every look, -300 to 300 per mille |
| `filmlook.debuglog=on` | off | Writes `FILMFX.LOG`, for camera tests |

## Features

- **A look and grain for each picture mode** (Vivid, Natural, Muted and Portrait), flashed with camera test 96 ([how it works](notes/ep2/21-looks-by-picture-mode.md)).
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
  the looks of the list) and FILM GRAIN (OFF, LOW, STANDARD, HIGH), each for that mode only. The plugin adds them while the camera runs. Shooting Menu 1
  itself is the camera's own.
- **Warmth** (camera test 40 passed from the card): a look's `"warmth": [R, B]` (per mille, -300 to 300) scales the camera's red and
  blue white balance gains while the look is on; `[38, 40]` is what G-M G-2 does. `filmlook.wbr` and
  `filmlook.wbb` in FILMFX.CFG add to it. A card look carries it as an optional field (`...|127,0,0|38,40`). The 12 flashed looks that had a recipe `wb_shift` have ten times it as `warmth` (Portra 400 `[20, -40]` and Kodak Gold `[30, -50]` were chosen on the camera in test 42, the other ten judged fine on it on Dec 21); the rest have none, and `wb_shift` is only the recipe's stored value. passed from the card (test 41); flashed, the warmth of every look matches the model (test 43, Dec 18). See [ep2-port.md](ep2-port.md), Hook points.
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

## Photos of the camera

The menu, the list of looks, the look tag and the panel as they are now are in [README.md](../README.md#on-the-e-p2). Those pictures are made by `tests/ep2_screens.py`; these are photos.

![The look tag at the bottom left of the shooting screen](images/camera-look-tag.jpg)

*The look tag, here Kodak Gold.*

RAW Data Edit, from before camera test 96: the second line also had the look's strength (100%), which is gone.

| | |
|---|---|
| ![RAW Data Edit with a look picked](images/camera-raw-data-edit-pick.jpg) | ![RAW Data Edit on CURRENT](images/camera-raw-data-edit-current.jpg) |
| *LEFT and RIGHT pick a look (here Vision3 250D) for developing the RAW.* | *CURRENT develops with the settings as they are (here Kodak Gold).* |
