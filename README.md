# oly-film

Film looks built into the camera: Portra 400, Velvia 50, Tri-X 400, Kodak Gold and 21 more, in live view and in the JPEGs, for two old Olympus cameras. You pick a look in the camera's own menu, one for each picture mode.
It works by changing the camera's firmware.

![The same scene with the look off and four looks, each made by the camera](docs/images/looks-same-scene.jpg)

*One RAW, developed five times in an E-P2: no look, Portra 400, Velvia 50, Tri-X 400 and Kodak Gold.*

## Which cameras

| Camera | Firmware | State |
|---|---|---|
| Olympus PEN E-P2 | 1.3 | Works |
| Olympus XZ-1 | 1.5 | Works |
| Panasonic Lumix GF1 | 1.22 | Works, as an experiment with [its own tools and steps](#panasonic-lumix-gf1) |

No other camera or firmware version. An image for one model must never go on another.

## Warning: use at your own risk

**This changes your camera's firmware, and that can make the camera unusable for good ("bricked").** A power loss during the update, a bug in this code or a mistake in the steps can do it.

- Each version has been tested on one camera of each model: the author's.
- There is no known way back from an update that stops halfway.
- It may void the warranty.

The code and notes come as they are, without any warranty (see [LICENSE](LICENSE)). **The author takes no responsibility for any damage to your camera, memory cards, photos or anything else, including a bricked camera.**
Try it only on a camera you can afford to lose. More: [risks](docs/notes/common/20-risks.md).

This is an independent project, not made, approved or supported by Olympus, OM Digital Solutions or Panasonic. Their firmware is not included and must not be redistributed.

## Install on an E-P2 or XZ-1

There is no ready-made firmware to download, because it would contain Olympus's own. You build it on your computer from the stock firmware file. That takes some
experience with a command line, and the compiler has to be built once.

These names differ between the two cameras. Do not mix them up:

| | E-P2 | XZ-1 |
|---|---|---|
| Stock firmware file | `OLY_E_070_1302_0000_0000.BIN` | `OLY_E_071_1502_0000_0000.BIN` |
| Name on the card | `DCOLYMP/E0709999.BIN` | `DCOLYMP/E0719999.BIN` |
| Built files | `out/card/` | `out/xz1/card/` |

### Step 1: get the tools and the stock firmware

1. Install [uv](https://docs.astral.sh/uv/). It gets Python and the rest by itself.
2. Get the code: `git clone https://github.com/tcm21/oly-film.git`, then `cd oly-film`. All commands below run in that folder.
3. Build the `mn10300-elf` compiler, once: [how to](docs/development.md#toolchain). On Windows it goes into WSL, and the other commands run in Windows as usual.
4. Get the stock firmware file of your camera. [Where the author's came from](docs/notes/ep2/01-firmware-and-cpu.md). Put it beside the `oly-film` folder, in `firmware/ep2-1.3/` or `firmware/xz1-1.5/`.
5. Compare its sha256 (Windows: `Get-FileHash FILE`, Linux: `sha256sum FILE`):

   | Camera | sha256 |
   |---|---|
   | E-P2 | `c2b0adb18a84a8e45d1c8b646d1b59b0a59479bd6202477a89ab7effc6c51df7` |
   | XZ-1 | `7fff51c3f192de48c9ff7790037e2af2638cd836a4ca9a09f164dad95d7c4278` |

### Step 2: make a recovery card first

Take a second SD card, formatted as FAT32. Copy the **stock** file to it under the camera's name from the table above, for example `DCOLYMP/E0709999.BIN` for the E-P2. Label the card and keep it.
It is your way back: see [Going back to the stock firmware](#going-back-to-the-stock-firmware).

### Step 3: build

E-P2:

```
uv run olyfw build --stock ../firmware/ep2-1.3/OLY_E_070_1302_0000_0000.BIN
uv run olyfw check out/card/DCOLYMP/E0709999.BIN --stock ../firmware/ep2-1.3/OLY_E_070_1302_0000_0000.BIN
```

XZ-1:

```
uv run olyfw --camera xz1 build --stock ../firmware/xz1-1.5/OLY_E_071_1502_0000_0000.BIN
uv run olyfw --camera xz1 check out/xz1/card/DCOLYMP/E0719999.BIN --stock ../firmware/xz1-1.5/OLY_E_071_1502_0000_0000.BIN
```

The last two lines of `build` are about the plugin and the image. **Go on only if both say `identical to the ... build`:** then your file is, byte for byte, the one that passed on the author's camera.
If one says `differs from`, nobody has tried that file on a camera. Do not flash it.

### Step 4: flash

1. Charge the battery fully. Take the lens off the E-P2.
2. Copy the `DCOLYMP` folder from the built files to the root of a FAT32 card. It must be the only update file on the card.
3. With the camera off, put the card in. Hold **OK** and switch on.
4. When the lamp lights, release OK. **Do not touch the camera while it updates.** The screen may show nothing.
5. The update is done as follows:
   - **E-P2:** the lamp stays lit while it writes. It is done when the lamp starts to blink rapidly.
   - **XZ-1:** the lamp (AF assist) flashes rapidly while it writes. It is done when the flashing stops.
6. Switch off and on again.
7. Delete `DCOLYMP` from the card, so that it is not flashed again by accident.

More on the update: [card flash procedure](docs/notes/common/03-card-flash-procedure.md).

### Going back to the stock firmware

Do step 4 with the recovery card. The update from the card starts before any of this project's code runs. On the E-P2 this has also brought back a camera that hung at power-on.
On the XZ-1 the stock file was flashed without trouble, but it has not been tried on a camera that no longer starts.

## Use it

### On the E-P2

- **Pick a look:** Shooting Menu 1 > Picture Mode, then the right arrow on Vivid, Natural, Muted or Portrait. The rows FILM LOOK and FILM GRAIN at the end are for that mode only.
- **Faster:** set Fn FUNCTION to OFF, and the Fn button opens a small panel over live view. Up and down pick the look or the grain, left and right change it, OK closes.
- **RAW files already taken:** in RAW Data Edit, left and right pick the look to develop with.

| | |
|---|---|
| ![The page of Natural with the rows FILM LOOK and FILM GRAIN](docs/images/ep2-menu-rows.png) | ![The FILM LOOK list](docs/images/ep2-look-list.png) |
| *FILM LOOK and FILM GRAIN, under the camera's own rows. Here Portra and LOW are picked for Natural.* | *The list of looks.* |
| ![The shooting screen with PORTRA at the bottom left](docs/images/ep2-look-tag.png) | ![The panel over live view: Portra 400 and grain LOW](docs/images/ep2-look-panel.png) |
| *The look in use stays at the bottom left of the screen.* | *The panel on the Fn button.* |

*Made on a computer, not photographed: the menus are drawn by the camera's own code in a simulator. In the lower two, the camera's icons were read from an E-P2 and the scene is a drawing.*

At first Vivid has Velvia, Muted has Portra 400, Portrait has Kodak Gold and Natural has none. The camera keeps your choices when it is off. Other picture modes, ART and SCN stay as Olympus made them.
Grain is only in the JPEG, not in live view. Everything in detail: [docs/e-p2.md](docs/e-p2.md).

### On the XZ-1

Camera Menu > Picture Mode, then the right arrow on Vivid, Natural, Muted or Portrait. **Film Look** and **Grain** are the last two rows, and the camera keeps the choices. The looks are in movies too.

| | | |
|---|---|---|
| ![The page of Vivid with the rows Film Look and Grain](docs/images/xz1-menu-rows.png) | ![The Film Look list](docs/images/xz1-film-look-list.png) | ![The page of Natural with Film Look off and Grain grey](docs/images/xz1-grain-grey.png) |
| *Film Look and Grain, under the camera's own rows.* | *The list of looks.* | *Without a look there is no grain.* |

*Made on a computer too: the camera's own code draws these menus in a simulator. They were checked against photos of the camera's screen.*

Grain is in full-size photos up to ISO 800. More: [docs/notes/xz1/](docs/notes/xz1/README.md).

### Change the list of looks

Nothing has to be on the card. To choose which looks the list offers, put a text file `FILMFX.CFG` in the card's root and switch the camera off and on. The build writes an example beside `DCOLYMP`.

- **E-P2:** up to eight looks, `filmlook.slot1=Portra400` to `filmlook.slot8=...`. Without the file, all 25. [All options](docs/e-p2.md#options-in-filmfxcfg).
- **XZ-1:** up to 11 looks, `xzlook.menu1=Portra400` to `xzlook.menu11=...`. A line that is not there keeps its usual look; `Off` leaves that place out.

The names are the file names in [looks/](looks/), without `.json`.

## Make your own looks

The look editor runs in your browser, on your own computer, with sliders named as in Lightroom. It shows an E-P2 photo as the camera would make it:

```
uv run looklab edit path/to/PHOTO.JPG --stock ../firmware/ep2-1.3/OLY_E_070_1302_0000_0000.BIN
```

![The look editor: the camera's stock JPEG, the same photo with Kodak Gold as the camera would make it, and the sliders](docs/images/editor-look.jpg)

The E-P2 takes your looks from the card, without another flash. The looks can also be exported as Lightroom profiles and `.cube` files, or made from them: [docs/looks.md](docs/looks.md).

## Panasonic Lumix GF1

An experiment with separate tools; the steps above do not apply. Each film mode gets a look, picked with the rear dial on the FILM MODE screen, also in movies. It adds manual exposure in movies, a minimum shutter speed for ISO AUTO, ISO AUTO up to 3200, and manual power for the built-in flash (full to 1/32, with the rear dial in the quick menu).

![The FILM MODE screen over live view, four times: Portra 400 in Nature, Velvia 50 in Vibrant, Tri-X 400 in Dynamic B&W, and Nature one row down](docs/images/gf1-film-mode-screen.png)

*Left and right pick the film mode, the rear dial (yellow sign) the look in it. Made on a computer, not photographed: the menu is drawn by the camera's own code in a simulator. The scene is a drawing, and all colours are approximate.*

How to back up the camera, build and install: [docs/notes/gf1/19-how-to.md](docs/notes/gf1/19-how-to.md).

## How it differs from similar mods

Other people have made film looks for old Olympus cameras too. The main difference is where the looks are:

| | Cameras | Where the looks are | Olympus's art filters |
|---|---|---|---|
| **oly-film** | E-P2, XZ-1 (and the GF1 experiment) | In the picture modes: Vivid, Natural, Muted and Portrait each keep a look and a grain level of their own | Stay as they were |
| [pen-ep-mods](https://github.com/Ilia/pen-ep-mods) | E-P1, **E-P2**, E-P3 | In the art filters: six looks in ART 1 to 6, on the E-P1 and E-P2 also in the Picture Mode list in P, A, S and M | The ones used are replaced |
| [EPM2Mod](https://github.com/cfu288/EPM2Mod) | E-PM2 | In the art filters, up to 12 looks, also in the Picture Mode list in P, A, S and M | The ones you choose are replaced |
| [fovea](https://github.com/leanderkuehnel0/fovea) | E-PL3 (E-M10 Mark II without looks) | On a settings page of its own and a panel on the Fn button | Stay as they were |

- **fovea** is what this project is built on. It is a plugin that stays on the memory card; here the looks are in the flashed firmware, so no card file is needed. It also has halation and a Color Chrome effect, which this one does not.
- **pen-ep-mods** also runs on the E-P2, so there you have a choice. It has focus peaking, zebra, more aspect ratios and a fix for a broken stabiliser, none of which are here. Only one of the two can be on the camera at a time.
- **Here** there are 25 looks, a grain level you set for each picture mode, the look for a RAW picked in RAW Data Edit (E-P2), and [an editor](#make-your-own-looks) for your own looks.

From their own pages on Dec 29, 2026; they change quickly. More mods, also for newer Olympus cameras, are on [EPM2Mod's list](https://github.com/cfu288/EPM2Mod/blob/main/docs/reference/landscape.md).

## More

| Page | For |
|---|---|
| [docs/e-p2.md](docs/e-p2.md) | Every E-P2 feature and option |
| [docs/looks.md](docs/looks.md) | Look files, the editor, Lightroom, `.cube`, and what each camera applies |
| [docs/development.md](docs/development.md) | The compiler, the code's layout, tests, plugins |
| [docs/notes/README.md](docs/notes/README.md) | The author's working notes: status, camera tests, how it was found, open work |

## Credits

Built on [fovea](https://github.com/leanderkuehnel0/fovea) (MIT, Josef Gajdusek). The menu rows follow [pen-ep-mods](https://github.com/Ilia/pen-ep-mods) (MIT, Ilia Mogilevsky).
What was taken from where: [NOTICE.md](NOTICE.md). Licence: [MIT](LICENSE).
