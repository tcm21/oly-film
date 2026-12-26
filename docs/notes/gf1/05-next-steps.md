# GF1 next steps

Only open work. Finished items, the settled facts and the tools are in [18-done.md](18-done.md); the findings
are in [README.md](README.md), the tools in [19-how-to.md](19-how-to.md).

- The image on the camera: [the status table](../README.md#status). The next image needs another build word (`gf1build` counts by itself).
  `uv run looklab gf1build --check` compares the code with it (`lumixfw/known.toml`; update that after each passed test).
- Building an image meant for a camera, and flashing, need the author's explicit go-ahead each time.
- Never commit the Olympus/Panasonic images or any built `.BIN`.
- Do not use Motion JPEG VGA with images 0x3A and 0x3B; 0x37 and 0x3C on have Panasonic's own again.

## Open work (most useful first)

The numbers are those of the old list; the missing ones are done.

13. **ISO LIMIT SET at OFF up to ISO 3200** ([20-min-shutter.md](20-min-shutter.md#iso-limit-set-at-off-up-to-iso-3200)): right in the simulator. **The next image is built with it (Dec 26), not flashed.** Next: GF1 test 24, `flashtest/gf1/24-iso-off-3200-0x41/`. If it passes: `lumixfw/known.toml`, the status table, [18-done.md](18-done.md), and "NOT ON A CAMERA YET" in `looks/gf1.toml`.
    Left of the minimum shutter speed, which is on the camera (GF1 test 23): S with ISO AUTO, and RESET.

12. **Menu languages on a Japanese camera** ([17-language.md](17-language.md)): read and right in the simulator, not built. Next: `gf1fw`
    and `looks/gf1.toml`, then the next image.

11. **Looks from the card** ([16-card-looks.md](16-card-looks.md)).
    - Reading `FILMFX.CFG` works only in the simulator; then, if wanted, phase 2 with the card (`[card] looks = "on"`).
    - Not tried on the camera: the battery taken out, longer use of the RAM padding.

10. **1080p movies, as a trial** ([15-video.md](15-video.md)): the sensor gives movies only 1334 x 750.

## Not measured, unknown or unchecked

None of these blocks the items above.

- Warmth in My Film and in flash photos ([12-warmth.md](12-warmth.md)).
- The blend between the two colour tables (about 3200 K to 5000 K) is not measured.
- Whether Standard's edits show in P, A, S and M is not checked with a shot (README, "What else changes the colour of a shot").
- How My Film 1 and 2 (modes 9, 10) pick a real mode. Not needed so far.
- Whether the chip has its own boot ROM. The recovery keys do not cover a cut-off flash or damaged startup code.
- `FUN_4002fe47` is only assumed to be the battery check.
- Not reread with the new Ghidra module: places the notes give only as an address, such as the update screen's handler 0x4004A9B0.
- A comparison with a public decompilation left 117 longer bodies not looked into ([14-cross-check.md](14-cross-check.md)).
- Not independently reviewed: the install/table trace, the recovery trace and the USB trace (the last two have worked on the camera).
