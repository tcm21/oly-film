# GF1: the built-in flash, and a power set by hand

Dec 31, 2026. The author's questions: does the flash allow for the light that is there, what does exposure compensation do to it, and can its power be set by hand as on the XZ-1? Read from the 1.22 firmware and run in the simulator. **The option is in `gf1fw` and `looks/gf1.toml`, on, and since image 0x42 on the camera: GF1 test 25 passed ([18-done.md](18-done.md), item 16).** Image 0x43 has the [second round](#the-second-round) (GF1 test 26). *Read*: in the code. *Simulator*: Panasonic's own functions ran.

## How the camera works out the flash

`FUN_7bc926fa` (built-in flash), in this order (*read*, the parts *simulator*):

1. The light without flash (0x74275E8A) and with a weak pre-flash (0x74275E8C). The difference says how strong the flash must be: a guide number times 100, scaled to the aperture and ISO of the shot.
2. `FUN_7bc95193` lowers it for the light that is there (below).
3. `FUN_7bc95122`: FLASH ADJUST (0x74276E46). -2 EV gives half the guide number, +2 EV twice.
4. `FUN_7bc95262`: a factor for some scene modes.
5. At most 573 (0x740081AE), about guide number 5.7. If more is needed, the ISO goes up after the pre-flash (0x74275E82), with ISO AUTO only up to 400 or ISO LIMIT SET (*read*, not run).
6. `FUN_7bc950c4` turns the power into the firing time, by a table at 0x74008114: 94 and less is 128, the shortest; 100 is 256, 200 is 544, 300 is 1024, 573 is 31856 (*simulator*).

**Flash settings** (0x74275E93): 0 auto, 1 auto with red-eye, 2 forced, 7 forced with red-eye, 8 slow sync, 3 slow sync with red-eye.

### The light that is there

The flash is lowered by how bright the background comes out in the shot (*simulator*; the scale of "normal" is taken from the metering code):

| Background in the shot | Forced on, not needed by the camera's own judgement | Judged needed (dark or backlit) |
|---|---|---|
| -3 EV | -0.03 EV | |
| -1 EV | -0.24 EV | |
| normal | -0.54 EV | -0.24 EV |
| +1 EV | -1.24 EV | -0.54 EV |
| +2 EV and more | -1.47 EV, the most | -1.24 EV |

### Exposure compensation

The flash code never reads it (0x74276E96). It moves the shutter, aperture or ISO of the shot, and the flash is worked out again for the new aperture and ISO, so the light of the flash on the subject stays. One side effect: a darker background lowers the flash less (at -1 EV by 0.24 instead of 0.54). So compensation is for the background, FLASH ADJUST for the flash.

## The power set by hand

**In the quick menu, on FORCED FLASH ON, the rear dial goes through FORCED FLASH ON (TTL, as Panasonic meters), FORCED FULL, 1/2, 1/4, 1/8, 1/16 and 1/32.** After the last comes the first again; the arrows go on to the other values and rows. A yellow sign of the dial, the one beside the looks, stands before the name. The name shows the power, and the camera keeps it.

- Each step is a stop, half the light: 573, 405, 286, 202, 143, 99 (guide number times 100, ISO 100). At f/1.7 that is right for 3.4 m at full power and 0.6 m at 1/32.
- Existing light, FLASH ADJUST and the pre-flash's result do not change it, and the ISO is not raised. The aperture, the ISO and the distance decide how bright it is. The pre-flash still fires, so a slave flash that answers the first flash fires too early.
- **1/32 is the lowest.** Panasonic's table ends at 94, about 1/37, so 1/64 would come out as nearly the same. 1/32 by the sum is 101, but that came out at about 1/24 (test 25), so it gets 99: its firing time is 234 in place of 257, the shortest is 128. On the camera that is 1.94 EV below 1/8 (test 26; wanted 2); one step of the power is 0.3 EV here, so it cannot be set finer.
- **Only where the menu shows names:** LCD DISP.STYLE or LVF DISP.STYLE on the setting whose menu shows the value's name (1 at 0x74001DC9 and 0x74001DC8). The dumps of the author's camera have that for the LCD and the other one for the finder. In the other style, and on the recording information screen, the dial is Panasonic's and the set power is in force without being shown.
- **Only the built-in flash, only FORCED FLASH ON.** Forced with red-eye, auto and slow sync are as before. With an external flash the menu may show the power, but that flash does not follow it (`FUN_7bc93780`, *read*).

| File | Stock | New | What |
|---|---|---|---|
| 0x36BAA0, 0x36BAA8 | 0x4004BF11, 0x4004BF58 | our code | The dial's two keys in the key table of `FUN_4004be87`, the quick menu |
| 0x07DB98 | `mov` and more | a jump | `FUN_4007db98`, for the name, text 0xFE. This code comes first and hands on to MIN. SHTR SPEED and the looks |
| 0x09893A | `call` | a jump | The last call of `FUN_40098405`, which draws the value's name: the sign goes before it |
| 0x5A3140 | `mov`, `movhu` | `calls` | In `FUN_7bc926fa`, after step 4 and before the limit |

- 514 bytes in all, most in blank flash at file 0x50F800. The choice is one byte of the settings, 0x74003CA9: 1 to 6, anything else is TTL.
- `lumixfw/flashpower.py`, `lumixfw/flashpower/` (`flashpower.S`, `link.ld`; `uv run python -m lumixfw.flashpower` makes `code.txt`). `set_power` under `[flash]` in `looks/gf1.toml`; `gf1fw patch --flash-power` does it alone. Tests: `tests/gf1/test_gf1_flash.py`.

*Simulator:* the dial in the menu's own key function, on LCD and finder; the firing time and power for each step, whatever was metered; all other flash settings, rows, keys and texts as before; the name and the sign as the menu draws them.

## The camera test

**Image 0x42**, sha256 `15258cf3...77b2c7`, `out/gf1/slots-0x42/`: 0x41 and this change, nothing else but the build number. Passed Dec 31: `flashtest/gf1/25-flash-power-0x42/`, results in [18-done.md](18-done.md), item 16. Room light does not explain the strong 1/32: a line through the patches of two shots gives the same.

### The second round

The author's wishes, and the correction. In **image 0x43**, sha256 `43886e30...34c88c`, `out/gf1/slots-0x43/` (the author said to build it): 0x42 and these, nothing else but the build number. GF1 test 26 passed Dec 31: the powers measured, the wrapping and the sign seen by the author ([18-done.md](18-done.md), item 17).

- The dial wraps around. In 0x42 one more click at either end goes on to the next row.
- The sign of the dial before the name, on FORCED FLASH ON only. It goes after three seconds with the name, as Panasonic's menu does.
- 1/32 at 99 instead of 101.
