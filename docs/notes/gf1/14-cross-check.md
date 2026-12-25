# GF1: exposure by film mode, and a cross-check with a public decompilation

Dec 24, 2026. The author asked to check our work against [iampaulc/lumix-gf1-firmware-tools](https://github.com/iampaulc/lumix-gf1-firmware-tools) (Dec 2026, the same 1.22 image, a Ghidra C export; no licence shown, so nothing
is copied from it). No flash, no camera.

## Result

- **The export adds no function to ours.** It has 5,525 against our 14,368. All its starts are in our project but two (the entry stub and a stray). Nothing of it is at 0x7BC00000, where the film modes, colour and white balance run, and 40 of
  the 0x40000000 functions these notes cite are missing, the updater, header check and recovery among them. It holds no patches.
- **What both have agrees:** the 20 cited functions in both have the same size. Read side by side: the USB commands 0x5C and 0x9C, the same code.
- **In 117 functions its body is longer than ours** (0x40133318: 8,907 bytes against 15), so our C may be cut short there, or the rest is in other functions of ours: not looked into. None is cited here. If one matters later, compare. The list: `research/gf1/iampaulc-decomp/longer.txt`.
- Following its leads through our own project gave the two findings below.

## Auto exposure depends on the film mode

`FUN_7bc56c78` picks an index by film mode (0x74276E4E), and `FUN_7bc624b2` multiplies the brightness that auto exposure aims for (500, file 0x7F8700) by a table of per cents, about 1/3, 1/2, 2/3 and 1 stop apart (file 0x4DBBD6, 18 words, RAM 0x7412AF36):

| Film mode | Index | Per cent | Exposure |
|---|---|---|---|
| Standard, Dynamic, Nature, Nostalgic, Standard B&W, Dynamic B&W | 12 | 100 | 0 |
| Vibrant | 11 | 123 | +1/3 stop |
| Smooth | 13 | 81 | -1/3 stop |
| Smooth B&W | 9 | 162 | +2/3 stop |

- **Seen on the camera for Vibrant:** in the photos of GF1 test 7 (P mode, one scene, ISO 200, f/3.5) Standard, Nature and Nostalgic got 1/20 s and Vibrant 1/15 s, twice (P1050052 to 59).
- **All nine seen on the camera (Dec 25, GF1 test 10, image 0x35):** one scene in P, ISO 200, f/3.5 (P1050068 to 76, `flashtest/gf1/10-exposure/`). The six modes with 100 % got 1/25 s, Smooth 1/30, Vibrant 1/20, Smooth B&W 1/15.
  That is 0, -1/3, +1/3 and +2/3 stop in the camera's steps. Mean brightness of the JPEG: 92 to 96 in the six, 107 in Vibrant, 122 in Smooth B&W.
- Some scene modes and My Color effects use the same table, by the shooting mode and not the film mode.
- **What it means for the looks:** a look in Vibrant (Velvia) comes out 1/3 stop brighter than the look asks for with auto exposure, and one in Smooth B&W (HP5) 2/3 stop. A fixed exposure in M mode is not touched; whether its meter shifts is not traced. By hand: exposure compensation -1/3 and -2/3.
- **The correction (Dec 25, works on the camera, GF1 test 11):** `gf1build` and `looklab gf1` take the shift out of a slot that holds a look; an original slot keeps Panasonic's. `FUN_7bc56c78` tests for each of the three film modes with a `cmp` and a
  2-byte `beq` (file 0x566DDF Vibrant, 0x566DE3 Smooth, 0x566DE7 Smooth B&W). With two NOPs there the mode falls through to Standard's 100 %. No new code, and the shared table stays. Scene modes and My Color branch off before these
  tests, so they do not change. `gf1fw` takes only these bytes (`patch.exposure`).
- **Simulator (`tests/gf1/test_gf1_exposure.py`, in WSL):** against Panasonic's code for all 256 shooting modes, 11 film modes and 10 My Color effects: the picked film modes get no shift, everything else is the same.
- The changed code runs whenever the camera meters, live view included, so a fault should show once the camera mode starts, after the recovery keys are read. Likely, not proved, as for the gains (12-warmth.md).
- **GF1 test 11 (Dec 25, image 0x37):** one scene in P, ISO 100, f/3.5 (P1050101 to 109, `flashtest/gf1/11-shadow-tint-exposure/`). Vibrant and Smooth B&W got Standard's 1/13 s, as did the other modes; Smooth, original, 1/15 s and 0.80 of
  the light in the RAW file (-1/3 stop). The RAW files of Vibrant and Smooth B&W have 0.99 and 0.98 of Standard's light. Images before 0x37 are without it. **Exposure compensation set for them goes back to 0.** Not tried: the meter in M mode.

## Nostalgic has no second warmth

`FUN_7bc606c4` also tests for Nostalgic and gives an exposure value from file 0x7F889E instead of 0x80. The word is 0x80 in Panasonic's file, so it does nothing. Only the two white balance bytes make Nostalgic warm ([12-warmth.md](12-warmth.md)).

## An idea: try a look over USB, without a flash

- USB command 0x9C (`FUN_400cff51`) writes one 16-bit value to any address: address at frame byte 4, value at byte 8. Every film mode's curve but Dynamic's and most colour tables are read from RAM (the curves from 0x740098B4, file 0x7F9C00), so a look could be tried by writing
  them there, and would be gone after a restart. The same holds for single words, such as the exposure target.
- **Not tried, and not safe as it is:** a wrong address can hit hardware registers, and `FUN_400c7131` writes the whole RAM block 0x74003CB4 to 0x7400BCB3 back to flash 0x7F4000 to 0x7FBFFF, adjustment data included. It runs at power-off when
  0x74121134 is 1 (set by the steps that finish or undo the initial settings, `FUN_40028985`, `FUN_40028d16`, `FUN_4002d764`), and from `FUN_4001de21`. Not known: whether photos can be taken while USB is in service mode.
- `gf1usb` can only read, on purpose. Writing needs the author's go-ahead, a fixed list of addresses, and a read back of each word.

## Still open

- Where My Film 1 and 2 (mode 9, 10) become a real mode: the export has nothing on it. `FUN_400b0ffa` copies the picture settings (0x74276E30, 708 bytes) into one of 24 places, very likely one per shot being processed, so not My Film.
