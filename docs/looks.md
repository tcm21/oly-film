# Looks: files, editor, Lightroom and `.cube`

How to change a look, make your own, and move looks between the camera, Lightroom and `.cube` files. Installing the looks on a camera: [README.md](../README.md).

Commands run from the repository's root. `--stock` is the E-P2's stock firmware image, which holds the camera's tone curves. None of this needs the cross
compiler, and none of it writes to a camera: files for the camera go on the card by hand.

| You want to | Section |
|---|---|
| Edit a look with sliders on your own photo | [The look editor](#the-look-editor) |
| Put your own look on the E-P2 without a flash | [Your own looks from the card](#your-own-looks-from-the-card) |
| Edit a look in Lightroom | [Editing a look in Lightroom](#editing-a-look-in-lightroom) |
| Use the looks in Lightroom or a video editor | [Lightroom profiles](#lightroom-profiles), [.cube files](#cube-files) |
| Turn a `.cube` or profile into a look | [Fitting](#fitting-a-look-to-a-cube-or-profile) |
| Know what each camera takes from a look | [What each camera applies](#what-each-camera-applies) |

## Look files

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

![The look editor: the camera's stock JPEG, the same photo with Kodak Gold as the camera would make it, and the sliders](images/editor-look.jpg)

*The editor with Kodak Gold loaded: the camera's stock JPEG on the left, the look as the camera would make it on the right.*

![The editor's lower sidebar: Save for the camera, Lightroom export and the eight slots](images/editor-save-and-slots.jpg)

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
