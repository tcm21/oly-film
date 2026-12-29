# Notices

This repository contains code derived from, and data taken from, the projects below. Each is used
under the MIT License.

## fovea

<https://github.com/leanderkuehnel0/fovea>, MIT License, Copyright (c) 2026 Josef Gajdusek. The full
licence text is in `NOTICE-fovea-LICENSE.txt` and covers these files, taken from fovea's `ep2-port`
branch (commit 94e91bd) and changed only where noted:

- `sdk/`: `include/oly.h` (was `fovea.h`), `cfg.h`, `log.h`; `lib/card.c`, `cfg.c`, `log.c`,
  `slots.c`, `start.c`, `string.c`; `cameras/ep2/arch/*` (was `sdk/arch/ep2`; `cflags` is fovea's `toolchain/cflags`);
  code for other cameras, the second core, and features this repository does not use has been cut; `cfg.c`, `log.c` and `log.h` have since been
  rewritten much smaller
- `plugin/filmlook/main.c` (the look table's include path only) and `plugin.toml`;
  `plugin/filmlook/film_looks.h` was fovea's `sdk/projects/main/main_film_looks.h`
- `looks/*.json` hold that header's values, which fovea's `sdk/projects/main/tools/film_looks.py`
  made (with `tools/looks/*.json`, fitted maps); `looklab/header.py` writes the header in its layout
- `looklab/camera.py`: the camera model follows fovea's `sdk/projects/main/tools/lr_fit.py`, with
  the E-P2's curves and values
- `looklab/fit.py`: the least-squares matrix fit with rows held at 1 follows fovea's
  `sdk/projects/main/tools/lr_fit.py` and `film_looks.py`
- `looklab/gf1.py`: the Highlight and Shadow formula and the order of a look's curves and maps follow fovea's
  `sdk/projects/main/main_curve_px.c` and `main_curve.c`
- `plugin/filmlook/tonecurve.c` and `highlight_shadow` in `looklab/camera.py`: fovea's Highlight and Shadow formula
  (`main_curve_px.c`)
- `plugin/filmlook/toning.c`: fovea's split toning formula (`main_rgb_px.h`)
- `looklab/xmp.py`: the layout of a profile's `RGBTable` follows
  [pf3-converter](https://github.com/ImDeokyong/pf3-converter) (`xmp_bridge.py`, MIT, ImDeokyong) and
  [CUBE-to-XMP](https://github.com/OwenWhw/CUBE-to-XMP) (`lut_core.py`, MIT, OwenWhw); no code is copied
- `cameras/ep2/loader/loader.S`, `loader.ld`, `flash.toml` (header comment and `original_sha256` lines added)
- `olyfw/isa.py`: written new after the idea of fovea's `toolchain/isacheck/`
- `olyfw/align.py` and `olyfw/irqoff.py`: written new after the ideas of checks A3 and T1 in
  [preflash-mn103](https://github.com/nsud-dev/preflash-mn103) (Apache-2.0, nsud-dev); not from fovea, no code is copied
- `olyfw/fwapi.py`, `olyfw/container.py` and `olyfw/plugin.py` (cut down from `fwapi.py`,
  `firmware.py`, `plugin.py`, `payload.py` and `sdk.py`)
- `docs/ep2-port.md` (fovea's `sdk/arch/ep2/README.md`)
- `tests/`: cut down to what this repository has, from fovea's `tests/conftest.py`, `test_ep2_sim.py`,
  `test_ep2_flashboot.py` (with `test_fovea_loader.py`'s helpers), `test_fwapi.py`, `test_firmware.py`,
  `test_payload.py`, `test_plugin_build.py`, `sim/ep2/` (here `sim/runtime/`) and `loader_sim_ep2/` (here `sim/loader/`)

On Dec 20, 2026 the `fovea_` / `FOVEA_` identifiers in these files were renamed to `oly_` / `OLY_`, and `fovea.h`,
`fovea_target.h` and the generated `fovea_fw.h` to `oly.h`, `oly_target.h` and `oly_fw.h`. The card files `FOVEA.*` / `FOVEADEV.BIN` became `FILMFX.*` / `FILMDEV.BIN`, and the printed `[fovea]` became
`[olyfw]`.

## pen-ep-mods

<https://github.com/Ilia/pen-ep-mods>, MIT License, Copyright (c) 2026 Ilia Mogilevsky. The full licence text is in
`NOTICE-pen-ep-mods-LICENSE.txt`. `olyfw/menurow.py` is the E-P2 form of their E-P1
PEAKING menu row (`research_notes/E-P1 focus peaking/stubs/stageB_menu_row.py`).

## Olympus firmware

No Olympus firmware is included. The builder reads the stock E-P2 1.3 image from a path you supply.
`flash.toml` and `firmware.toml` record addresses, and short instruction sequences
needed to hook functions, but no firmware image.
