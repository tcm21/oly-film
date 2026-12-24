# XZ-1 camera test 12: Film Look and Grain in the menu

Prepared Dec 24, 2026, **not run yet.** From the card only (`FILMDEV.BIN`), nothing is flashed. Steps: `flashtest/xz1/12-menu-rows/README.txt`.

Plugin `FILMDEV.BIN`: 18892 bytes, sha256 `6212686c8080856a931d5f7f313c3a5f714b46c4cf40e1e59db50fa07f5eabf6`.

## What is new (`plugin/xzlook/menu.c`)

- **Two rows on the pages of Vivid, Natural, Muted (Flat) and Portrait** (Camera Menu, Picture Mode, right arrow): Film Look and Grain, asked for by the author. Monotone keeps its five rows: the plugin never touches it.
- **Each mode has its own look and its own grain.** `FILMFX.CFG` gives the start values (`xzlook.grain` for all four modes). **A choice is lost at power-off**; keeping it is the next step.
- **Film Look offers Off and 11 looks**, `xzlook.menu1` to `xzlook.menu11` in `FILMFX.CFG`: Portra 400, Reggie Portra, Gold 200, Ektar 100, Kodachrome, Velvia, Classic Neg, Cinestill, Teal Orange, Tri-X, Acros R.
  A page whose look from the file is another one gets it as a twelfth. More is not possible in one pop-up: the camera copies the values into arrays of 15 without a check.
- The value is set at each step of the cursor, so live view should follow; MENU brings the old one back.
- Grain does something only with a look: Natural shows Off and High, and has none.
- `xzlook.menu=off` leaves the menu alone.

How it hangs in the camera's menu: [11-menu-map.md](11-menu-map.md), "Our rows".

## Checked on the PC

- **In the simulator, with the camera's own menu code around it** (cut from the stock image, `tests/test_xzmenu.py`): it fills the pages (six rows, right values, none grey), opens the pop-ups, moves the cursor, brings the old
  value back, and puts the names on the labels at places 2 to 7 of 8. Stand-ins only for the message store, the settings object, sound, and what moves and paints a label.
- The looks and grain by mode (`tests/test_xzlook.py`). Ten faults put in on purpose were all found.
- If a table is not as expected, nothing is changed.
- **Not covered:** how it looks on the screen (length of the names, the scroll bar), and what the camera does around it: keys, ART and movie, switching the language.
