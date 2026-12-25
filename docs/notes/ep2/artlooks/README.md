# Art Filter film looks: the static shortcut (Dec 13)

> **Record**, true on its day and not kept up to date. Now: [the status table](../../README.md#status).

> **Removed from `ep2-film` on Dec 13, 2026** (not needed any more): the camera's Art Filters stay stock. This page and
> the scripts here are kept as a record. The ops are also in ep2-film's first commit (`0e36329`, `artlooks/artlooks.json`).

A data-only alternative to the fovea look plugin: overwrite the stock Art Filters' tables with film looks, as
[ep1-film-mod](https://github.com/MrJoshMurray/ep1-film-mod) (MIT) does on the E-P1 and
[pen-ep-mods](https://github.com/Ilia/pen-ep-mods) ships as `e-p1-no-ibis-peaking-films-v21` (camera-tested on the E-P1).
No code and no hooks: only tables that the camera already reads.

## Result of the table match

Reference: E-P1 1.4 stock (`OLY_E_068_1402_0000_0000.BIN`, sha256 `5d132d84…dcbe654`, from OM's update server via pen-ep-mods `tools/fetch.py`).

| What | Ops | E-P2 location | Evidence |
|---|---|---|---|
| Tone curves (stage-1 Natural copies, stage-2 Y, Tri-X still and LV/movie), vignette | 14 | E-P1 block-0 offset + **0x1D514** | stock bytes identical and unique; same pointer-reference count (1) on both bodies |
| 6-axis saturation and hue, Leica M matrix, WB tints | 16 | E-P1 + **0x1D554** | identical (1118/1120 bytes of the region); same reference counts (2–3). Hue tables have 2 hits each, so the delta picks |
| Pro-Mist blend weights (`mov 150,d0` / `mov 106,d0`, LV and still) | 4 | 0x3DE274, 0x3DE27A, 0x41B76D, 0x41B773 | the 24 bytes around each site are unique in both images |
| English menu labels | 6 (block 1) | E-P1 + **0xAB104** | identical and the same delta for all six |

All 35 ops of ep1-film-mod map. `translate.py` writes `e-p2-artlooks-draft.json` (pen-ep-mods `make.py` op format);
pen-ep-mods' `make.apply` + `make.verify` on E-P2 stock: no errors, 3,459 decoded bytes changed, checksums valid.
Image sha256 `24726595…bfcca2bd` (copy in `flashtest/ep2/e-p2-artlooks-draft.BIN`, **not for flashing yet**).

Slots: POP ART → LEICA M (B&W), SOFT FOCUS → PRO-MIST, PALE & LIGHT COLOR → ORANGE & TEAL, LIGHT TONE → EVERYTHING,
GRAINY FILM → TRI-X 400, PIN HOLE → CINE 800.

## On the camera (Dec 13, test 6)

The combined image boots, P shoots normally, all six ART slots give their new look, and `FOVEA.BIN` still loads.
Only the English menu labels are patched: with the Japanese menu language the stock names stay. Details in
[camera tests](../04-camera-tests.md).

## Not shown

- That the E-P2's ART code reads each table for the same slot and pass (inferred from the reference counts and the
  shared code base; not traced in disassembly).
- What the looks look like on this sensor: ep1-film-mod tuned them on the E-P1 (same 12 MP sensor family, I).
- Flashing the looks alone would replace the fovea loader image. Use the combined image instead (below).
- ART-mode limits stay: no bursts, slower saving, looks only in the ART dial position.

Rerun: `python -I match.py <pen-ep-mods>`, `refs.py`, `translate.py <pen-ep-mods> <out.json> <out.BIN>` (scripts expect
the E-P1 stock in `<pen-ep-mods>/firmware/` and the E-P2 stock in the project root).

## Combined with the fovea loader (Dec 13, passed on the camera)

`combine.py <pen-ep-mods> <project> <out.BIN>` builds `flashtest/ep2/5-loader-artlooks/DCOLYMP/E0709999.BIN`
(sha256 `30355aec…677b1e590`) two ways: these ops on the camera-tested loader image (`5a372cdd…6beff`), and fovea's
`ep2/fovea-loader` edits (each checked against its `original_sha256`) on the looks-only image. The two are
byte-identical. 3,806 decoded bytes change: exactly the loader's 347 plus the looks' 3,459, no byte in common, nearest
pair 117 KB apart. Loader bytes are 0x6F1BB418-0x6F542C28. The looks change the tables at 0x6F30507A-0x6F3102D4,
the Pro-Mist immediates at 0x6F55F694/9A and 0x6F59CB8D/93, and block 1 labels. None of them is in the payload RAM
0x6F4F0000-0x6F532000. Camera steps: `flashtest/ep2/README.md`, test 6.
