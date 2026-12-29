# Rules for coding agents

Film looks for Olympus cameras, plus a separate Panasonic Lumix GF1 experiment. Read `docs/notes/README.md` first: it is the index, with the status of each camera, camera test results and open work. `README.md` is for first-time users (install, flash, use); `docs/development.md` has the toolchain, layout, tests and plugins.

All paths here are from the root of this repository, and commands run there. `../` is what sits beside it and is not in git (stock images, research folders).

## Layout

- `cameras/<id>/` (`ep2`, `xz1`): `camera.toml` (model code, stock hash, run base, plugin address, camera-tested hashes), `loader/`, `arch/`.
- `olyfw/`: image builder. `looklab/`: looks and editor. The old commands `ep2fw` and `ep2look` still work. `plugin/`, `sdk/`: the plugins and their runtime. `lumixfw/`: GF1 only.
- `docs/notes/`: plan, camera tests, lessons and next steps, in `common/`, `ep2/`, `xz1/` and `gf1/`.

## Build, check and test

E-P2 is the default camera; others: `uv run olyfw --camera xz1 build ...` (`--camera` before the command).

```
uv run olyfw build --stock ../firmware/ep2-1.3/OLY_E_070_1302_0000_0000.BIN
uv run olyfw check out/card/DCOLYMP/E0709999.BIN --stock ../firmware/ep2-1.3/OLY_E_070_1302_0000_0000.BIN
uv run pytest -rs
```

- MN10300 toolchain (GCC 16.2) lookup order: `EP2_TOOLCHAIN`, `PATH`, `/opt/mn10300-elf`. On Windows the plugin step runs in WSL on its own.
- On Windows the simulator tests skip. To run all tests:
  `wsl -- bash -lc 'UV_PROJECT_ENVIRONMENT=$HOME/.cache/oly-film-venv uv run pytest -rs'`
  In another worktree use another name there: the environment links to one folder, so the tests would run that folder's code.
- The tests are in five parts, picked with `-m`: `looks`, `plugin`, `firmware`, `gf1`, `docs`. While working, run only the parts the change can break:
  - `looklab/`: `-m "looks or gf1 or (plugin and not sim)"`
  - `plugin/`, `sdk/`, `olyfw/`, `cameras/`: `-m "plugin or firmware"` (on Windows, in WSL)
  - `lumixfw/`: `-m gf1` (on Windows also in WSL, for the simulator tests)
  - any `.md` page, or a file added, moved or removed: `-m docs` (seconds; enough before a commit of notes only)
  - `looks/`, or several of these: all tests, without `-m`
- Before a commit that changes code, all tests must pass: run them in one command, without `-m` (the WSL command above; about 2 minutes, 8 processes; `-n 0` turns that off). After a failure, rerun only the part that failed, unless the fix touches the others' code.
- A new test file must be added to `PARTS` in `tests/conftest.py`, or pytest stops.

## Docs

Each fact has one home. Everywhere else, link to it instead of repeating it:

| Fact | Home |
|---|---|
| Hashes and test of the last passed image and plugin | `cameras/<id>/camera.toml`, `lumixfw/known.toml` |
| What is on each camera now | the status table in `docs/notes/README.md` |
| Test results | `docs/notes/ep2/04-camera-tests.md`, the test notes in `docs/notes/xz1/`, `docs/notes/gf1/18-done.md` |
| Open work | `docs/notes/<camera>/05-next-steps.md` |
| How a feature works | its own note in `docs/notes/` |
| Install, flash and daily use, for first-time users | `README.md`: keep it short, without test numbers or internals |
| E-P2 features and `FILMFX.CFG` options | `docs/e-p2.md` |
| Look files, look tools, what each camera applies | `docs/looks.md` |
| Toolchain, layout, tests, plugins | `docs/development.md` |
| GF1 use and tools | `docs/notes/gf1/19-how-to.md` |
| Rules for agents | this file |

- **In every commit:** `git grep` the `.md` pages for the names, commands, options and numbers the change touched, and correct the live pages in the same commit. `tests/test_docs.py` finds broken links, missing paths and a stale status table, but not a wrong sentence.
- **Live pages** are true today. **Records** (test logs, finished plans) have a line starting `> **Record` near the top: do not rewrite them, only add new results and repair links. When a plan is finished, mark it as a record and move what is still true to a live page.
- A new page goes into the index, `docs/notes/README.md`.

## Lumix GF1

A Panasonic experiment, kept apart from the Olympus work.

- Code: `lumixfw/` (`gf1fw`, `gf1ahx`, `gf1usb`), not `olyfw/`; `looklab gf1` is in `looklab/gf1.py`. Tests: `tests/gf1/`. Notes: `docs/notes/gf1/` (start with `05-next-steps.md`).
- Never commit its images or dumps, or anything computed from the cameras' curves (`out/gf1/`).
- Do not build an image meant for a camera, or flash one, without the owner's explicit go-ahead.
- The Olympus camera tests and `[known.*]` hashes do not cover the GF1. Its last passed image is in `lumixfw/known.toml`: update it after each passed GF1 test. After a change in `lumixfw/` or `looklab/`, `uv run looklab gf1build --check` says whether the code still makes that image. It writes no file, so it needs no go-ahead.
- Start GF1 commit messages with `gf1:`.

## Camera tests

- `build` says whether the plugin and image match the last camera-tested hashes (`[known.*]` in `cameras/<id>/camera.toml`). Update `camera.toml` after each passed camera test.
- A byte-identical rebuild of a camera-tested image needs no new camera test.
- A new plugin or image reaches the camera in two steps (`docs/notes/ep2/07-lessons.md`): first the plugin alone from the card as `FILMDEV.BIN` (the flashed loader runs it), and only if that passes, the flash. Do not write a flash-only test card. Every flash test folder has `fallback/DCOLYMP/E0709999.BIN` (the image on the camera now) and the hashes in its README.

## Look attribute table

If the run changed which look attributes a camera applies (plugin, `lumixfw/`, `looklab/gf1*.py`, `looklab/card.py` or the fields in `looklab/looks.py`), update the table "What each camera applies" in `docs/looks.md`, its counts included, in the same commit. "Yes" means the code applies it; check the code, not the notes.

## Limits

- Never push, and never post anything outward without asking.
- Never commit Olympus or Panasonic images or built `.BIN` / `.elf` files.
- Nothing specific to one computer in this repository: no user names, home folders, absolute project paths or drive letters of a card reader.
- Keep the credits in `NOTICE.md` (fovea, MIT, Josef Gajdusek; pen-ep-mods, MIT, Ilia Mogilevsky) and the two licence files beside it.
