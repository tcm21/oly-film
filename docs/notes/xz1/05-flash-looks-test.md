# XZ-1 camera test 6: flash the first film looks

Prepared Dec 23, 2026, **not run**. Steps: `flashtest/xz1/6-flash-looks/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (8,200 bytes) | `43721715b04fc6f839214503cbca083f9f084449ddf21c3d7ed62dce921efe44`, the file that passed test 5 |
| New image `DCOLYMP/E0719999.BIN` | `624605d9c7eff9b536a7f98e936f010195919377a9ecf1772a430433296df901` |
| Fallback (on the camera now, test 2) | `77705ccc97f7575659b604b96ad686d0fd2fc754f5f65b9d0ee1e7e8a08c3389` |

- **Checked on the PC:** `olyfw --camera xz1 check` passes: the two loader edits and the plugin are in the image, everything else is stock. Against the image on the
  camera only the plugin's bytes differ (0x6F4C0008 to 0x6F4C2007), so the loader is the one that ran in tests 2 to 5.
- **Looks:** Vivid Teal Orange, Natural stock, Flat Portra 400. Portrait is Reggie Portra by `FILMFX.CFG` (`cameras/xz1/FILMFX.CFG`, the author's choice);
  without the file it is Tri-X, the plugin's default. Reggie Portra is not complete: its Highlight -1 is missing. No plugin change, so test 5 still stands for it.
- **Part A is there for what test 5 left out:** movies (the log was on, so none were allowed), a burst, flash, scene modes, sleep and wake, daylight and skin.
- **Part B:** the looks without a file on the card, after a restart, and with the settings file. The loader waits for a card, so without one there are no looks.
