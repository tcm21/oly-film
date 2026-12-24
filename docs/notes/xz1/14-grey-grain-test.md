# XZ-1 camera test 14: Grain is grey while Film Look is Off

Prepared Dec 24, 2026, **not run**. Steps: `flashtest/xz1/14-grey-grain/README.txt`. Part A runs the plugin from the card, part B flashes it (needs the author's go-ahead after A).

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (19,876 bytes) | `70fb165822422ad769893ac6d1b29702b688eb00084babc834bc7567da7680a0` |
| New image `DCOLYMP/E0719999.BIN` | `18b8fcdccda0aa9063c872acb6e8c36cbc35f4be76db19ee7f51d93a41cddd48` |
| Fallback (on the camera now, test 13) | `10bb6a6aa26a69a2e96349f542cfd20a5a62094b9ade95319dfd1eebbc64fb9e` |

## What is new (`plugin/xzlook/menu.c`)

- Grain never did anything without a look; now the menu says so (the author, Dec 24). On a page with Film Look Off the Grain row is grey and the cursor passes over it. **The level is kept** and shown in grey; it counts again with the next look.
- How the camera greys a row: [11-menu-map.md](11-menu-map.md), "Grey rows".

## Checked on the PC

- With the camera's own menu code (`tests/test_xzmenu.py`, simulator): grey on the pages without a look only, back with a look, the level unchanged, the cursor passes over it both ways, the camera's own rows as before. 7 of 7 faults put in on purpose were found.
- **Not covered:** the grey colour on the screen, that the page is filled again after the list of looks closes (read in the code: `FUN_6f13058b` is what puts new values into the page; the other writer on that way, 0x6F113869, changes a redraw mark only), and where the cursor stands when a page is opened (step 7):
  the OK key does not look at the grey mark, so on a grey Grain it would open the list. That would do no harm.
