# XZ-1 camera test 7: Highlight and Shadow, Reggie Portra by default

Prepared Dec 23, 2026. **Not run.** Steps: `flashtest/xz1/7-highlight-shadow/README.txt`. Part A runs the plugin from the card, part B flashes it.

| File | sha256 |
|---|---|
| Plugin `FILMDEV.BIN` (9,112 bytes) | `6559ef8f94ba53d3f31079261d92c96d508f6f8908ea94701f7165317a5fc10f` |
| New image `DCOLYMP/E0719999.BIN` | `c7a447072e5a30ec41fbd6af1c992c30c5d4ef79b1f719a5856ddcccbc3583e2` |
| Fallback (on the camera now, test 6) | `624605d9c7eff9b536a7f98e936f010195919377a9ecf1772a430433296df901` |

## What is new in `plugin/xzlook`

- **Highlight and Shadow** of the four looks that have them: Reggie Portra (-1, 0), Reggie Superia (-1, +0.5), CineStill (-3.5, +0.5) and Vision3 250D
  (+2.5, +3). In photos, live view, movies and RAW Data Edit. Looks without them keep the camera's own curve.
- **Portrait is Reggie Portra by default**, not Tri-X (the author's choice). `FILMFX.CFG` is no longer needed for it.
- **The log** also has the camera's curve and ours: both addresses, and the values at inputs 64, 128 and 192.

## How it works

- The code is `filmlook`'s (`plugin/filmlook/tonecurve.c`, unchanged; on the E-P2 since test 53). After the stock build, the curve at block +0xE0 goes through the look's
  Highlight and Shadow into one of four buffers, and the block points at that.
- **Nothing compounds:** the tone setup (0x6ED43690) writes +0xE0 anew in every build, for stills and live view (read in the C).
- **The upload** (0x6ED38E70) sends the curve again only when its address differs from the last one, at 0x60621DA4 (`OLY_CURVE_LOADED`; the E-P2's is
  0x6038A170). So a new curve gets a new address, and the buffer the hardware has is never written over. No new hook is needed.
- **From ISO-dependent curves too:** at higher ISO the selector (0x6ED449A3) puts its curve through another table, into RAM at 0x60873FD0. This one, and the result of
  the extra step (0x6ED4A78B), is what the look's Highlight and Shadow then start from.

## Checked on the PC

- Simulator (`tests/test_xzlook.py`), for stills and live view: Reggie Portra's and Vision3's curves are the camera's with their Highlight and Shadow, once; Portra 400,
  Natural and Monotone keep the camera's; the same curve keeps its address; eight other curves in a row never take the loaded buffer; a bad curve address is left alone.
- All four test parts pass. `olyfw --camera xz1 check`: the two loader edits and the plugin are in the image, everything else is stock.
- Not shown on the PC: that 0x60621DA4 is what the C says, and how the curves look. The log and RAW Data Edit of one photo, before and after, show both.
