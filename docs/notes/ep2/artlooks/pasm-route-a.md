# Film looks in P/A/S/M via Picture Mode: E-P1 patch against E-P2 1.3 (Dec 13, static)

> **Record**, true on its day and not kept up to date. Now: [the status table](../../README.md#status).

> **Shelved:** the Art Filter looks this builds on were removed from `ep2-film` on Dec 13, 2026.

Source: pen-ep-mods `e-p1-no-ibis-peaking-films-pasm-a2` and `research_notes/E-P1 art filters in PASM/`.
A stub on the settings getter makes the image pipeline see an art filter code when Picture Mode is one of six new
values; exposure still sees P/A/S/M. On the E-P1 it passed in P (A/S/M, bursts, RAW+JPEG not reported).
Nothing built or flashed for the E-P2.

E-P2 block 0 runs at 0x6F181420.

| Part | E-P1 | E-P2 |
|---|---|---|
| Settings getter | 0x6F1C0401 | 0x6F1C1124, same property ids 0xC011 and 0x9481 |
| 0x9481 sites (5) | | 2182BE→21F128, 553274→57F573, 530EA4→55B2C3, 530FF2→55B411, 5692D7→595616 |
| 0xC011 sites (9) | | 21819C→21F006, 5531D7→57F4D6, 530E13→55B200, 531CD5→55C114, 53D15B→569A10, 20682D→20AD63, 206B96→20B0D1, 206E4B→20B386; **1FEE3E (WB art gains): no match** |
| PICTURE MODE value list | setting 174, record 0x6F4A4328, 6 values | setting 175, record 0x6F4D4954, values 0x6F4D2F2C [7,1..6] (7 = i-Enhance), codes 0x6F4D44E8 [7,0,1,2,5,3,6] |
| Current-value list (op 52) | 0x6F461040 | 0x6F48E858, list 0x6F48D6C4, 11 records |
| Pop-up element 363 | table 0x6F45AA0C | table 0x6F487FF0, same id 363, pop-up 0x6F423140 (7 names) |
| Free element ids | 6 | enough: 538, 539, 1236-1241 (empty list 0x6F4878D4) |

(Addresses in the site rows are 0x6Fxxxxxx.) Matches are masked byte windows. The 0x9481 sites pair in order with
the E-P2's readers, and gaps match (2182BE-21819C = 21F128-21F006 = 0x122). 530FF2 is the weakest (0.63-0.71, close to
55B215); the property id picks 55B411.

Mode codes: the E-P2's M test at 0x6F220163 compares 6 and 58 like the E-P1's, so P/A/S/M = 3-6 carries over (inferred
from that one site). Art codes 69-74 are supported by the builder's class table.

Stub and menu data space: 0x6F1ACD04-0x6F1ADDD0 (4.3 KB of 0xFF, in the from-boot section) has no pointer into it
through 0x6F or 0xAF; enough for the 102 B stub and ~2.4 KB of data. Not proven unused. Higher up in that run there
are 0xAF references (buffers). Do not use 0x6F338429 (referenced), 0x6F4EF77F or 0x6F6043C3 (not copied to RAM), or
the payload RAM.

Related E-P1 work to port or check: `burst-block.md` (stock ART blocks sequential for Soft Focus, Pin Hole and Grainy
through a data rule list; the looks in P/A/S/M need the same) and `live-control.md` (optional Live Control row, later
replaced on the E-P1 by an Fn menu).

Differences for a port:
- New Picture Mode values must start at 8 (7 looks like i-Enhance, inferred), so the stub's range test and table change.
- Open: the 1FEE3E equivalent (without it the WB tints of ORANGE & TEAL and CINE 800 are likely missing in P/A/S/M);
  extra E-P2 readers 568CB3, 56AAEE not classified; drive rules; which mode-indexed tables would run past their end for
  values 8-13; Super Control Panel.
- Downgrade: set a stock Picture Mode before flashing anything without the stub.
