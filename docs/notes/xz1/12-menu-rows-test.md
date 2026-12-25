# XZ-1 camera test 12: Film Look and Grain in the menu

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Run Dec 24, 2026: **passed.** From the card only (`FILMDEV.BIN`), nothing is flashed. Steps: `flashtest/xz1/12-menu-rows/README.txt`.

Plugin `FILMDEV.BIN`: 18892 bytes, sha256 `6212686c8080856a931d5f7f313c3a5f714b46c4cf40e1e59db50fa07f5eabf6`.

## What is new (`plugin/xzlook/menu.c`)

- **Two rows on the pages of Vivid, Natural, Muted (Flat) and Portrait** (Camera Menu, Picture Mode, right arrow): Film Look and Grain, asked for by the author. Monotone keeps its five rows: the plugin never touches it.
- **Each mode has its own look and its own grain.** `FILMFX.CFG` gives the start values (`xzlook.grain` for all four modes). **A choice is lost at power-off**; keeping it is the next step.
- **Film Look offers Off and 11 looks**, `xzlook.menu1` to `xzlook.menu11` in `FILMFX.CFG`: Portra 400, Reggie Portra, Gold 200, Ektar 100, Kodachrome, Velvia, Classic Neg, Cinestill, Teal Orange, Tri-X, Acros R.
  A page whose look from the file is another one gets it as a twelfth. More is not possible in one pop-up: the camera copies the values into arrays of 15 without a check.
- The value is set at each step of the cursor, and live view is built with it, but the page covers the screen (see the result); MENU brings the old one back.
- Grain does something only with a look: Natural shows Off and High, and has none.
- `xzlook.menu=off` leaves the menu alone.

How it hangs in the camera's menu: [11-menu-map.md](11-menu-map.md), "Our rows".

## Checked on the PC

- **In the simulator, with the camera's own menu code around it** (cut from the stock image, `tests/test_xzmenu.py`): it fills the pages (six rows, right values, none grey), opens the pop-ups, moves the cursor, brings the old
  value back, and puts the names on the labels at places 2 to 7 of 8. Stand-ins only for the message store, the settings object, sound, and what moves and paints a label.
- The looks and grain by mode (`tests/test_xzlook.py`). Ten faults put in on purpose were all found.
- If a table is not as expected, nothing is changed.
- **Not covered:** how it looks on the screen (length of the names, the scroll bar), and what the camera does around it: keys, ART and movie, switching the language.

## Result (Dec 24)

**Passed.** `flashtest/xz1/12-menu-rows/result/`: PC240317 to PC240320 with their RAWs, the log, three phone pictures. The author: nothing odd about the camera.

- **On the screen** (Japanese menu, our names in English): six rows on the page of Vivid with Teal Orange and High; the list shows Off and seven looks, then the other four, with the scroll bar right and the dot on the
  chosen one. All names are whole; **"Kodachrome 64" just reaches the edge** of its box, so it should be shorter.
- **The background of these pages is black:** the look under the cursor cannot be seen before the menu is left.
- **The photos have what was chosen** (log and pictures): Vivid Velvia with Low, Flat Portra 400 with High, Natural Tri-X with High, then Natural Off without grain. 90 steps in the menu; no hook, table or pass failed.
- After switching off and on, the looks were `FILMFX.CFG`'s again, as meant for now.
- Not in the pictures: the pages of Natural, Muted, Portrait and Monotone, and ART; covered by the author's word only.
