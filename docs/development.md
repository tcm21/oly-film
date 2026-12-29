# Development: toolchain, layout, tests and plugins

For working on the code. Installing the looks on a camera: [README.md](../README.md). Rules for changes and for coding agents: [AGENTS.md](../AGENTS.md).

## Toolchain

The plugins are built with an `mn10300-elf` cross compiler: GCC 16.2.0 and binutils 2.47, and for the simulator tests the simulator of GDB 17.2 (`mn10300-elf-run`).
No ready-made package is known, so it is built from source once. [fovea](https://github.com/leanderkuehnel0/fovea), the project this one is built on, has the script. On Linux, or in WSL on
Windows, with a C and C++ compiler, make, curl, xz, git and uv installed:

```
sudo mkdir -p /opt/mn10300-elf && sudo chown "$USER" /opt/mn10300-elf
git clone https://github.com/leanderkuehnel0/fovea.git
cd fovea
FOVEA_TOOLCHAIN=/opt/mn10300-elf sh toolchain/build.sh ~/mn10300/download ~/mn10300/build
```

By fovea's notes it takes about 15 minutes on 12 cores and 3.5 GB of disk. The build folder can be deleted afterwards. Use the same versions: another GCC may give other
code, and then a build no longer matches the one tested on the camera.

Lookup order: `$EP2_TOOLCHAIN` (the install prefix, holding `bin/mn10300-elf-gcc`), then `PATH`, then `/opt/mn10300-elf`.
On Windows without a native toolchain, the plugin is built inside WSL: the default distro, or `$EP2_WSL_DISTRO`. That distro needs `python3` 3.11 or newer and the toolchain,
best at `/opt/mn10300-elf`. The image step always runs on the host.

## Build output

`uv run olyfw build` writes to `out/` for the E-P2 and to `out/xz1/` for the XZ-1 (`uv run olyfw --camera xz1 build`; `--camera` goes before `build`), with the same files in each:

- `out/card/DCOLYMP/`: the firmware to flash
- `out/card/FILMFX.CFG`: the settings file
- `out/plugin/FILMFX.BIN`: the plugin alone. Copied to the card root as `FILMDEV.BIN`, it replaces the flashed plugin, for development.

`uv run olyfw check` walks the built menu tables (E-P2) and lists every changed byte range.

## Layout

- `cameras/<id>/`: one folder per camera. `camera.toml` holds the model code, the stock image's name, size and
  sha256, the run base of the main code, the plugin's address and room, and the hashes that passed on the camera
  (`[known.plugin]`, `[known.image]`). `loader/` has the FLASH loader edits, `arch/` the plugin runtime. The E-P2's
  menu rows are put into the image by `olyfw/menurow.py`; the XZ-1's are made by its plugin (`plugin/xzlook/menu.c`).
- `olyfw/`: the image builder (`uv run olyfw --camera ep2 build ...`; `ep2fw` is the old name of the command).
  `looklab/`: the looks, `.cube` / XMP export and the editor (old name `ep2look`). `plugin/`, `sdk/`: the plugins
  and their runtime (each plugin: [Plugins](#plugins)).
- `looks/`: the looks, one JSON file each, and their order (see [looks.md](looks.md)). `cardlooks/`: look files for the card only, not flashed.
- `card/`: `FILMFX.CFG` with eight looks for the E-P2's list, and `everyday/` (another eight).
- `tests/`: the pytest suite (see [Test](#test)). `docs/`: [E-P2 port notes](ep2-port.md) (addresses and evidence), the [menu row map](menurow.md), and the notes.
- `lumixfw/`: the Panasonic GF1 work, kept apart from the Olympus code: see [the GF1 notes](notes/gf1/README.md).
- `docs/notes/`: the project notes: status of each camera, the camera-test log, how each feature works, what failed and what is open (start with [docs/notes/README.md](notes/README.md)).
- Not in this repository: the stock firmware images (Olympus's files, never committed; put them under `../firmware/<camera>-<version>/`, see [README.md](../README.md#step-1-get-the-tools-and-the-stock-firmware)), and the author's own research folders (Ghidra project, test cards, analysis scripts). Notes that mention `flashtest/`, `research/` or `tools/` mean those.

New camera: add `cameras/<id>/camera.toml`, then the loader edits and `arch/`. `uv run olyfw --camera <id> build ...`
(`--camera` before `build`) puts the loader and the plugin into the image; only the E-P2 also gets menu rows there.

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
| `test_screens.py`, `ep2_screens.py`, `sim/screens/` | The E-P2's pictures in `docs/images/`, drawn by the camera's own code in the simulator: a screen drawn there is the one read from the camera, and the menu pictures are up to date. After a change of the rows, the list or their texts, make them again: `uv run python tests/ep2_screens.py` (in WSL; its text says what `--live` needs) |
| `test_xz1_screens.py`, `xz1_screens.py`, `sim/xzscreens/` | The XZ-1's pictures in `docs/images/`, drawn the same way: up to date. After a change of the rows, the list or their texts: `uv run python tests/xz1_screens.py` (in WSL) |
| `test_kept.py` | The E-P2's kept looks and grain, in the simulator with the camera's own code that saves and loads its settings |
| `test_xzlook.py`, `test_xzgrain.py`, `test_xzmenu.py`, `test_xzsaved.py` | The XZ-1's looks, grain texture, menu rows and kept choices, in the simulator |
| `test_docs.py` | The Markdown pages: links and headings, every page in an index, the status table against the camera-tested hashes, and paths and commands that exist |
| `gf1/` | The Panasonic GF1: update file, recovery file, USB backup, curves and colour tables, code changes, looks on the dial. `gf1_screens.py` makes its picture in `docs/images/`: after a change of that screen, `looks/gf1.toml` or the looks in it, `uv run python tests/gf1/gf1_screens.py` (in WSL) |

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
