# Panasonic Lumix GF1 (firmware 1.22): first look

Dec 19, 2026. Traced without a camera; the author has a GF1 (Dec 23), backed up over USB and restored from that backup with the recovery keys; it now runs a patched image ([status](../README.md#status)). Question: could the film looks be ported?

Image: `firmware/gf1-1.22/GF1__122.bin` from Panasonic's support site (8,912,930 bytes, sha256 `c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3`). Its licence agreement forbids modifying and reverse engineering; the author was shown this before the download.

## Found

- **Container:** not encrypted, but framed: 32 data bytes + a big-endian u16, which is minus the sum of the 16 big-endian data words. All 262,145 frames match. `tools/gf1/gf1_deframe.py` strips it to `research/gf1/unpacked/gf1.bin` (8 MB + 32 bytes). Strip it before any analysis: on the raw file, code and strings look corrupted.
- **Last 32 bytes:** not a hash. They are the last frame's payload, set so the global column checksum closes (see the updater section). The camera does check them.
- **CPU:** MN10300 family. 99.2% of `call d32` targets reach a matching return (E-P2: 99.2%, random control 24.5%).
- **Memory map:** file 0 to 0x510000 runs at 0x40000000. File 0x510000 to 0x6AB900 is copied to 0x7BC00000 by `FUN_400010e4`. Settings data at RAM 0x7400xxxx comes from the file's 0x7F0000 area (file = RAM - 0x74009CB4 + 0x7FA000). At boot `FUN_400c6f5c` copies file 0x7F4000 to 0x7FC000 to RAM 0x74003CB4, which is that offset. `FUN_40001000` copies file 0x4D1D90 to 0x4DE014 to RAM 0x741210F0 (menu lists and other initialised data) and 0x4DE014 to 0x4E62D4 to 0x74425020.
- **Shared code with the E-P2 is small:** 136 functions have the same masked first 40 bytes, out of about 9,200 on each side (E-P2 against XZ-1: 2,671). They sit in two clusters (GF1 0x4061xxxx and 0x4055xxxx); what they are has not been read.
- **The image hardware registers differ:** the E-P2 colour unit is at 0x9B600A00 and its curve at 0x9B610000. The GF1 has no cluster of references to 0x9B60xxxx; its busy I/O pages are 0x9C00 to 0x9C02, 0x9A00 and 0xAB01.
- **Film modes** are in the menu text (Dynamic, Nature, Smooth, Nostalgic, Vibrant, My Film 1 and 2). Their tables are found, see below.

## Film mode to hardware (Ghidra trace, Dec 19)

`FUN_7bc86360` reads a mode byte (settings +0x1E, 0 to 8) and a level (0 to 4, very likely contrast) and stores table pointers in a settings block:

| Block | Table | Goes to |
|---|---|---|
| +0x08 | Curve, 70 bytes: 28 segments, each a 4-bit shift and a 16-bit slope | `FUN_7bc98a46`, then `FUN_7bcbaac2`: registers 0x9C002C10 (live view) and 0x9C002D10 (stills) |
| +0x07 | Colour kind: 3 for modes 6, 7 and 8 (black and white) and for My Color Monochrome, 4 for My Color Sepia | `FUN_7bc78bc3`, then registers 0xA6 (on), 0xA8 and 0xAA: a fixed colour, read as replacing the picture's own |
| +0x14, +0x18 | Four cross terms, then four gains, 16 bits each; tungsten and daylight | `FUN_7bc7901e`, then registers 0x62 to 0x68 (cross terms) and 0x6A to 0x70 (gains) |
| +0x24, +0x28 | 12 + 12 signed bytes; tungsten and daylight | `FUN_7bc78c75`, then registers 0x32 to 0x48 and 0x4A to 0x60 |
| +0x2C, +0x30 | 12 + 12 signed bytes added to the two above. Zero in Panasonic's file, but part of the camera's own data (corrected Dec 22, below) | `FUN_7bc78c75` |
| +0x34 | The saturation setting: four equal bytes, 120, 124, 128, 132 or 136 for its five levels | `FUN_7bc87256`, then `FUN_7bc7901e`: each gain is multiplied by it and divided by 128 |

Colour registers are offsets from 0x9C002000 or 0x9C002200, one bank per path like the curve. `FUN_7bc98a46` fills the block that the writers
`FUN_7bcba10e` (12 + 12), `FUN_7bcba1be` (cross terms), `FUN_7bcba1ec` (gains) and `FUN_7bcba35f` (fixed colour) copy out.

- `python tools/gf1/gf1_film.py` prints the curves and the colour tables. The curves are plain data in the file: modes 0 to 5 near 0x7F9C00 to 0x7FA846, except mode 1 at 0x4A3640.
- Why this is read as the tone curve: the slopes fall from shadows to highlights like a gamma curve. All 29 curves listed for modes 0 to 5 share one segment layout, and the slopes move steadily from level to level. The flags that switch the curve on are 1 in the file for both live view and stills.
- Nine modes fits the menu's six colour and three black and white modes, and 6, 7 and 8 are the black and white ones: they get colour kind 3, whose fixed colour is (0, 0). Names: next section.
- There is one curve per mode, not one per colour channel.
- **Movies:** how the sensor is read for them, measured with a chart (GF1 test 9: the looks reach movies too); manual exposure on C1, on the camera (GF1 test 14); open gate, tried and dropped, an experimental option (GF1 tests 14 to 17); a plan for 1080p: [15-video.md](15-video.md).
- The film mode also moves auto exposure: Vibrant +1/3 stop, Smooth -1/3, Smooth B&W +2/3, seen on the camera ([14-cross-check.md](14-cross-check.md)).

### Which number is which film mode (Dec 19)

| Mode byte | Film mode | Maker note 0x42 | Curve numbers (block +0x06), levels 0 to 4 | Curves in the file |
|---|---|---|---|---|
| 0 | Standard | 1 | 0 to 4 | 0x7FA000 |
| 1 | Dynamic | 2 | 25 to 29 | 0x4A3640 |
| 2 | Nature | 3 | 5 to 9 | 0x7FA15E, 0x7FA400 |
| 3 | Smooth | 4 | 10 to 14 | 0x7FA4D2, 0x7FA800 |
| 4 | Nostalgic | 10 | 35 to 39 | 0x7F9C8C |
| 5 | Vibrant | 11 | 30 to 34 | 0x7F9F18, 0x7F9C00 |
| 6 | Standard B&W | 5 | as mode 0 | the same tables as Standard |
| 7 | Dynamic B&W | 6 | 15 to 19 | 0x7FA846 |
| 8 | Smooth B&W | 7 | 20 to 24 | 0x7FA9A4, 0x7F9E00 |

- Evidence 1: `FUN_7bc82d50` turns the same mode byte (0x74276E4E) into the photo's maker note tag 0x42 (FilmMode), through the jump table at
  0x7BD0CA54. The names are those ExifTool lists for that tag ([Panasonic tags](https://exiftool.org/TagNames/Panasonic.html)).
- Evidence 2: the curve number goes unchanged into tag 0x2C (contrast mode). ExifTool's GF1 list names the middle number of each group: 2 Normal,
  7 Nature, 12 Smooth, 17 Dynamic B&W, 22 Smooth B&W, 27 Dynamic, 32 Vibrant, 37 Nostalgic. All eight agree.
- **Standard and Standard B&W share every table**, so changing Standard changes both. Dynamic B&W and Smooth B&W have their own curves but use Standard's
  level 0 colour tables. Some scene settings also borrow tables from Standard, Smooth, Nostalgic and Vibrant; none of those seen borrow from Dynamic or Nature.
  Not every scene was followed.
- The mode byte can also be 9 or 10, with tags 8 and 9, which ExifTool does not name. By their place they are My Film 1 and 2. `FUN_7bc86360` has no tables for
  them, so something must swap in a real mode first; where is not traced.

### What the colour tables do (traced Dec 19)

**Known from the code**

- Each table comes as a pair, blended by white balance (0x74275E1A). The first is used alone up to 172, the second from 260. By the camera's own Kelvin table
  (0x74009194, 2500 K to 10000 K in steps of 500) that is about 3200 K and 5000 K. A look therefore needs both tables, or it changes with the light.
- The gains are saturation: the saturation setting scales all four equally, about 3% a level.
- Black and white modes have ordinary gains in their tables; what they add is the fixed colour, two words at file 0x7F94AC, (0, 0). Only `FUN_7bc78bc3`
  reads them, and it uses them for all three modes.
- My Color (mode 0x44, effect number at settings +0x52) has two pairs of its own: effect 4 uses 0x7F94A8 = 0x13, 0xF0 and effect 5 uses 0x7F94A0 = 6, 0xF0.
  The names in the firmware's order (file 0x3A3A72, from 0) make 4 Sepia and 5 Monochrome. So the words are read as signed bytes, red then blue:
  Sepia is (19, -16), more red and less blue.
- `gf1fw patch --bw-tint sepia|monochrome|RED,BLUE` sets the tint, -32 to 32 each. One step is 1 of 255 in Cr and Cb ([13-toning.md](13-toning.md)). Not known: whether the hardware takes
  values past the stock ones the same way.

**What the author's camera holds (USB backup, Dec 23)**

- All film mode tables equal Panasonic's (0x7F6E00 to 0x7FBFFF, and the firmware from 0 to 0x73FFFF).
- The setting word 0x74001FAE is 0x100, not 0x102. So by the code **Standard does not use its second set of colour tables on this camera**, and an edit of its
  main tables should show in P, A, S and M too. Not checked with a shot. 0x7F43DA is 1.
- The camera's own colour tables (0x7F64C0 to 0x7F69F7) are all zero, as in Panasonic's file: no factory correction there on this camera.

**What else changes the colour of a shot (Dec 22, from the recheck with the new Ghidra module)**

- **Standard has a second set of colour tables, for P, A, S and M.** `FUN_7bc7d896` picks it in those four modes (0x0B, 0x10, 0x11, 0x12; maker note shooting
  modes 6, 7, 8 and 11) when the setting word 0x74001FAE is 0x102 (likely the sales region; an update keeps the camera's own), the initial settings are done, and
  two words that are 1 in Panasonic's file (0x7F43DA, 0x7F731E) are 1. The cross terms and gains then come from file 0x7F72E0 and 0x7F72F0, and the 12 + 12
  values from 0x7FA340 and 0x7FA360, at every contrast level. The curves stay the same. On such a camera an edit
  of Standard's gains at 0x7FA200 to 0x7FA29F shows in the other modes only, so edit 0x7F72E0 to 0x7F72FF as well: `gf1fw patch` takes both and prints a note
  when only one is edited, or when 24-byte tables of other contrast levels are edited without 0x7FA340 or 0x7FA360 (Dec 22). Standard B&W takes the
  same second set; the other film modes have none. One of the two words, 0x7F43DA, is in the area an update keeps from the camera, so its value on a real
  camera is not known. To see a colour edit in P, A, S or M for certain, edit Dynamic or Nature.
- **The camera's own colour tables.** All 30 tables that +0x2C and +0x30 point to (15 pairs) lie at file 0x7F64C0 to 0x7F69F7. That is inside 0x7F4000 to
  0x7F6DFF, which an update keeps from the camera. Panasonic's file has zeros there, which says nothing about a real camera: it may hold a
  correction made in the factory. A flash dump (`gf1usb read`) would show it.
- **Intelligent exposure** adds a third 12 + 12 table (file 0x7F8C60, 0x7F8C78, 0x7F8C90, 0x7F8D20; values -24 to 0) and uses another table in place
  of block +0x10. The setting for stills goes to maker note tag 0x5D (IntelligentExposure in ExifTool's list).
- **Adobe RGB** (settings +0x28 = 1, the byte that also sets the EXIF colour space) multiplies the four gains by 104, 86, 121, 115 (first table)
  or 104, 86, 118, 113 (second), each divided by 128, and adds 24, 4, -4, -16 to the cross terms. File 0x7F8C00 to 0x7F8C5F, the same for modes 0 to 5; the other
  modes are left alone.
- **White balance past 272** (0x74275E1A) lowers the first gain only, down to 116/128 from 286 on.
- **Live view gains are not the stills' gains:** they are also multiplied by 125/128. The two other factors are no loss of saturation (corrected Dec 25): 0x74275DBC / 100 goes with the brightness of live view (0x74275DB0 / 128, `FUN_7bc5c8f2`; never above 128 in its table),
  and 224/255, when 0x74275ADC is 1, comes with 219/255 and + 16 for brightness, so it is the usual video range. The clips agree: AVCHD starts at 16, Motion JPEG uses 0 to 255. Next section.
- **A switch that turns the film mode's colours off for stills:** with bit 0x200 of 0x74276CB2 set (not identified), the four gains are all 0x40, the cross terms 0x28,
  0x28, 0x54, 0x54, and the 12 + 12 values are off. A patched colour table would then do nothing.
- The 12 + 12 values also have an on bit, bit 0 of file 0x7F975A. It is 1 in Panasonic's file, so they are in use.
- A flag (0x74275DBB, 1 or 2; not identified) raises all four gains by 134/128 in some calls.
- **Nostalgic with auto white balance** has red +8 % and blue -10 %, from two bytes of its own ([12-warmth.md](12-warmth.md)).
- My Color changes the saturation bytes too: effect 9 by its own setting (-5 to 5), effects 0, 1 and 7 by fixed values.

So test shots for matching colours need sRGB, Intelligent exposure off, one fixed white balance and no My Color.

**The looks in live view (Dec 25, by the code; the camera agrees, GF1 test 19 below)**

The camera's own functions for live view (`FUN_7bc86081`, `FUN_7bc7e061`, `FUN_7bc98888`, called by `FUN_7bc48ee8`) and for a photo (`FUN_7bc860f4`, `FUN_7bc7e0c1`, `FUN_7bc98929`, called by `FUN_7bc4ab07`) ran in the simulator for the nine film modes and
seven white balance presets, in P with contrast and saturation 0, with Panasonic's image and with 0x3C, both with the author's camera's own adjustment data (`flashtest/gf1/19-live-view/chains.py`, `looks.py`). With junk in memory before each
run, and with the photo first, the colours come out the same (`order.py`). What they hand to the image hardware:

- **The same in live view and photo, in every case:** tone curve, the 12 + 12 values, cross terms, the fixed colour of black and white.
- **Saturation:** the four gains are 2 to 4 % lower in live view, 3 steps at most, about 2 of 255 on a strong colour. Panasonic's own film modes have the same gap.
- **White balance:** live view has its own base values, up to 5 % from the photo's, in every film mode alike. It shows only as 1 to 2 of 255 (test 19). A look's warmth against Standard is the same in both, to 0.8 % at worst.
- **Not in live view:** a look's shadow tint by black levels (only Velvia has one; 13-toning.md). It is worth about 2 of 255 on dark greys.
- **Movies very likely use the live view functions:** the photo ones run only for a shot, and AVCHD clips have the video range that only the live view branch makes. GF1 test 9 (Portra 400 in a Motion JPEG clip, 2 of 255 from the model) then measured this
  path once already, and the looks should reach AVCHD too.
- **GF1 test 19 (Dec 25, image 0x3C, no flash): passed.** A photo and a Motion JPEG HD clip in each of the nine film modes, daylight preset, compared at the same brightness (`flashtest/gf1/19-live-view/measure.py`). Clip minus photo, of 255:

  | | Light greys: Cb, Cr | Strong colours: Cb, Cr |
  |---|---|---|
  | Standard (original) | 1.8, 0.8 | 1.1, 2.3 |
  | Dynamic, Teal Orange | 0.8, 0.9 | 0.7, 1.3 |
  | Nature, Portra 400 | 1.7, 0.0 | 0.8, 0.7 |
  | Smooth (original) | 1.3, 1.0 | 0.6, 2.9 |
  | Nostalgic, Bleach Bypass | 1.0, 0.2 | 0.8, 0.5 |
  | Vibrant, Velvia | 1.4, 0.8 | 0.3, 1.4 |

  So the looks are as close as Panasonic's own modes. In all colour modes the photo is slightly yellower (Cb 1 to 2 lower), as the base white balance above says. The author saw it by eye in Portra. Velvia's greys, mostly dark, differ from Standard's gap by -0.6, -1.5: the shadow tint that only the photo has.
  The clips measure the live view path, not the screen; on the screen the author saw no other difference in colour. **Live view has more noise than the photo:** very likely its short exposure (these clips 1/60, the photos 1/15 at ISO 400, so about two stops more gain) and the skipped sensor lines. Not from the looks.
- Not covered: auto white balance (its sensor statistics are not in the simulator), sharpness and noise reduction (they differ, not part of a look), what the screen itself does, and the brightness of live view, which need not be the photo's.

**Measured on the camera (Dec 23, GF1 test 2: a 192 patch chart on a monitor, six film modes, daylight white balance)**

The whole path fits one model. R', G', B' are the RAW values after white balance and one fixed 3x3 matrix, each put through the film mode's curve (0 to 255):

- **The curve works on R, G and B separately**, not on brightness (error 1.4 against 7.2). A harder curve therefore also makes colours stronger.
- Y = 0.299 R' + 0.587 G' + 0.114 B'.
- **Cr = gain/128 x (R'-G') - cross/512 x (B'-G')**, with gain 0 when R' > G', else gain 1, and cross 0 when B' > G', else cross 1.
- **Cb = gain/128 x (B'-G') - cross/512 x (R'-G')**, with gain 2 when B' > G', else gain 3, and cross 2 when R' > G', else cross 3.
  The firmware's "colour off" values (gains 64; cross terms 40, 40, 84, 84) are then the standard YCbCr formula. The fit gives 0.98, 1.09 and 0.98 of these units.
- **Corrected by test 6 (Dec 24), see there: the hue turn is added to the picture's plain colour; it is not a turn of the adjusted one.**
- **The 12 + 12 values: saturation, then hue, for twelve hues 30 degrees apart**, blended linearly between neighbours. Angle in the CbCr plane from +Cb towards +Cr; number k sits at about 30k + 20 degrees:

  | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
  |---|---|---|---|---|---|---|---|---|---|---|---|
  | violet | magenta | pink | red | orange | yellow | yellow-green | green | green-cyan | cyan | azure | blue |

  One saturation step is about +1.3%. One hue step is about 0.45 degrees at the stock modes' strength, positive towards smaller angles (yellow towards red, red towards magenta). The hue names are from the angles, not checked one by one.
- How good: each mode predicted from a fit to the other five misses the photo's Cb, Cr by 1.8 to 3.2 (median, 92 moderate patches) and 2.9 to 4.6 (all 152 patches, some very strong monitor colours).
- **Test 4 (Dec 24): the tungsten tables mean the same.** New shots of a more muted chart, 182 patches in six modes with incandescent white balance: with the tungsten tables and test 2's scales the colour miss is 1.7 (median),
  with the daylight tables 3.1, both with the 3x3 matrix fitted again; that matrix is nearly the daylight one. The scales fitted freely come out alike (gain 1.03, saturation 0.94, hue 1.10, start 19 degrees; cross terms 1.40 and 0.84,
  less certain). New daylight shots, nothing fitted: 2.1.
- Not measured: the blend between the two tables (about 3200 K to 5000 K), live view.

**Likely before test 2 (kept for the reasons)**

- Four gains and four cross terms fit the usual design: one pair for each half (plus and minus) of the two colour difference signals, where the cross term mixes
  in the other signal and so turns the hue. Which pair is which half is not known. They are not tints: stock colour modes use -80 to 92, which would stain every grey.
- The 12 + 12 values fit twelve hue sectors: the first twelve are mostly positive (0 to 72), the second spread around zero (-80 to 24), so probably saturation and hue
  for each sector. Which is which, the starting hue and the units are not known. Mode 4 has all 24 at zero, so it is the neutral one to compare with.

**Not there**

- No 3x3 matrix for a film mode. The other blocks of 9 to 12 registers next to these were checked: two are read back from the hardware, one depends on ISO (noise),
  and the six values at registers 0x24 to 0x2E are zero and not set by mode. Blocks outside the film mode path were only listed, not read.
- No curve per colour channel, so no different tint in shadows and highlights (what comes near, and a black level per channel in the sensor stage: [13-toning.md](13-toning.md)).

## Firmware updater (Ghidra trace, Dec 19)

The card image (`GF1__122.bin`) is read and verified by `FUN_400c8583`, called from `FUN_400bbe4a`, from `FUN_400bbcac`. Before that, a header check decides whether the file is offered at all (below). The file itself is checked with **two plain checksums and no cryptography**, both confirmed against the file in Python:

- **Per frame.** For each 34-byte frame, `FUN_400c82c8` sums the 16 big-endian data words and requires the trailing u16 to equal `(-sum) & 0xFFFF`. This is the container framing itself; all 262,145 frames pass.
- **Global.** `FUN_400c8695` keeps a running big-endian sum of the payload words in 8 columns (it repeats every 16 bytes) across the whole file, and after the last frame `FUN_400c86be` requires them to be zero mod 0x10000. Panasonic's file meets a stricter rule, all 16 columns of a 32-byte payload at zero, and so does the patcher. The **last 32 bytes are the free term** that makes this hold; they are not a digest. The camera then sums the copy in RAM the same way a second time; the same trailer satisfies both.

The accepted payload is copied straight into the flash staging windows (`0xB4A00000` / `0xB51Fxxxx`), then written with the usual NOR unlock sequences (`AA`/`55` to `0x...AAA`/`0x...554`; `FUN_400c7e80` is the sector erase), so there is no further gate between the checksum and the flash. What gets written is in "From the menu to the flash" below.

- **MD5 is present but off this path** (corrected Dec 22). The only code that uses it (`FUN_40003504`) checks the face data at 0x760000: `FUN_4018f081` loads a 64 KB block to RAM 0x985CA6D4, wants 0x12345678 at its start, and compares the MD5 of its contents. There is no coprocessor in it.
- **The header check does apply to this file** (corrected Dec 19; an earlier version of this page said it did not). `FUN_400bbd2b` calls `FUN_400c834c`, which reads the start of the card file. For a file that starts `fc dd 18 00`, as this one does, it takes the header at raw 0x70A, which is frame 53, image offset 0x6A0, and compares it with the running firmware's own at 0x400006A0:

| Offset | Stock value | Check | Code if it fails |
|---|---|---|---|
| 0x6A0 | 0x0122 | None; sent with the result code, so likely the version shown | |
| 0x6A2 | 0x30 (build) | Must be above the camera's own 0x6B2 | 0xE0 |
| 0x6A2 | | Must differ from the camera's own 0x6A2 | 0x10; if 0x6AC differs and 0x741265C8 is 0, 0x33, which passes |
| 0x6AA | 0xB3 | Must equal the camera's (likely the model) | 0xD0 |
| 0x6B2 | 0x30 (floor) | Read only here | |

  A new build gives 0x31. The update screen goes on only if `code & 0x30` is 0x30 and `code & 3` is not 0 (0x4004AA92), so 0x31 and 0x33 pass and 0xE0, 0xD0 and 0x10 do not. A camera on 1.22 refuses both the stock 1.22 file and a patched one with the stock header (0xE0).
- **Way back.** The floor is in the image, so a patched image that kept 0x30 would make its camera refuse the stock file. The patcher sets build 0x31 and floor 0x2F, which lets the patch in and the stock file back. The build word has other readers, which copy it to settings or logs; that a new value does no harm is untested.

**Verdict: a modified image should be accepted if its header is changed too.** To change a film mode's tables, edit the bytes, set the build and floor words, reset the 32-byte trailer so the 16 column sums return to zero, and recompute the frame checks. `gf1fw` in `` does this (below). This is the same class of obstacle as the E-P2 — a checksum, not a signature.

## From the menu to the flash (Ghidra trace, Dec 19)

1. `FUN_4015e32b` looks for update files on the card. `GF1__???.BIN` is type 0x20000; `GF1__122.bin` matches it.
2. `FUN_4001dea3` sends message 0x4001, and `FUN_400bbc0c` runs the header check and sends the code back. `FUN_4001deed` stores it at 0x74132F50.
3. The screen's handler (0x4004A9B0, reached from a table at file 0x4D204C) tests the code. If `FUN_4002fe47` fails (level 0x7413314F not 0 or 1, likely the battery: 5 and 6 end the session) it shows message 0x6E instead. Otherwise it opens screen 0x6003.
4. That screen's list (0x74124338, file 0x4D4FD8) has two entries: 0 goes on, 3 cancels. The cursor starts on 3.
5. `FUN_4001df17` sends message 0x4002 with the entry as the mode, and `FUN_400bbe4a` checks the sums and calls `FUN_400c770b`.
6. For type 0x20000, `FUN_400c770b` first puts the camera's own data in the staged image: 0x760000 to 0x7E0000 (the camera's face data, zeros in the file), parts of 0x7F0000 to 0x7F3FFF (settings), and 0x7F4000 to 0x7F6DFF.
7. The writer (`FUN_400c7ad0`; 0x400C7C9F is a place inside it) in mode 0 writes 0 to 0x7FC000. Mode 1 would leave out 0x7F0000 and up, where most film tables are, but this screen does not offer it.
   It waits for each erase and word to finish, but ignores a reported failure and compares nothing afterwards. At the end it clears four registers and loops for good, pulsing port 0x8204. Very likely that is a chip reset, so the camera restarts (Dec 23, 10-recovery).
   0x7E0000 to 0x7EFFFF, which the camera writes together with its settings, is not kept: Panasonic's file has zeros there, and they are written.

So an edited film table is written to flash, and at the next boot it is copied to the RAM address that the film mode code reads. Mode 1's tables at 0x4A3640 are read from flash directly.

## Patcher

`lumixfw/patch.py`, built Dec 19 at the author's request. Run from the repository's root:

```
uv run gf1fw patch --stock ../firmware/gf1-1.22/GF1__122.bin --edit 0x7FA00E=1234
uv run gf1fw check out/gf1/GF1__122.bin --camera ../firmware/gf1-1.22/GF1__122.bin
```

- Offsets are in the deframed image. `--edit OFFSET=@file` takes the bytes from a file.
- It edits only the film mode tables, and takes only the stock file. `uv run gf1fw tables` lists them: 40 tone curves of 70 bytes, 62 colour
  tables of 16 and 60 of 24. They are in 0x7F9C00 to 0x7FABF7, with unused gaps that are refused too, in 0x4A3640 to 0x4A3C4D without gaps, and Standard's second set at 0x7F72E0 to 0x7F72FF.
  A test compares the list with the table addresses in the film mode code that lie in those three areas; it would not see a table elsewhere. An earlier version of these notes ended the second area at
  0x4A3C1D; it missed the fifth level of mode 4 (`FUN_7bc871d6`).
- Also the black and white tint and, since Dec 24, Nostalgic's two white balance bytes at 0x7F96F8 and one change of code, with its exact bytes only: a red and a blue gain for each film mode ([12-warmth.md](12-warmth.md)). Since Dec 25 also three 2-byte edits that take out a film mode's own exposure shift ([14-cross-check.md](14-cross-check.md)).
- Since Dec 25 two changes for movies, each whole and with its exact bytes only: `--manual-movies` and `--open-gate 960x720|1216x912|1344x1008` ([15-video.md](15-video.md)). Open gate is experimental: black rows at the bottom, off in `looks/gf1.toml` since image 0x3C.
- Not included: tables shared with other features or not read (block +0x0C, +0x10, +0x1C, +0x20, +0x2C, +0x30). The My Color tints at 0x7F94A0 and 0x7F94A8 stay shut too.
- A second patch for a camera that already has one needs another `--build` (0x32 and up).
- With no edit and `--stock-header` it gives Panasonic's file back byte for byte. One edit changes its own frame, the header frame and the last frame only. The tests (`tests/gf1/test_gf1.py`) repeat the camera's checksums separately.
- The tests delete their images. One patched image has run on the author's camera (below).

### GF1 test 1: Portra 400's tone in Dynamic (Dec 23, passed)

- Installed from the update menu on a 1.22 camera: build 0x31 was accepted, the edited curves were written and are used. This confirms the header check, the checksums and the curve format.
- One scene, M mode, fixed exposure, contrast 0; the RAW files agree in brightness within about 1 to 2%. Medians of flat 20 x 20 patches, brightness of the JPEG, 0 to 255:

  | Standard | Patched Dynamic | Wanted by the curves |
  |---|---|---|
  | 18 | 20 | 20 |
  | 42 | 45 | 46 |
  | 78 | 82 | 82 |
  | 151 | 149 | 149 |
  | 186 | 182 | 181 |

- Against the stock Dynamic shot from before the flash: shadows about 10 higher, light greys about 9 lower, as the curves say (mean miss 1.5; larger at the door's edge, where the camera had moved a little).
- Not covered: Standard before the flash, the other contrast levels, live view, movies, and colour.

## Conclusion

Realistic on paper, by a different route from the E-P2: replace an existing film mode's tables in the file, with no code added, then fix the header and the two checksums. That gives, in live view and stills, one tone curve, overall saturation, hue and saturation by colour region, separate settings for warm and cool light, and probably toned black and white. It does not give per-channel curves or split toning. The exact effect of the colour numbers can only be measured with a camera.

The E-P2 plugin, loader and image builder do not carry over. The updater is now understood and is not the barrier; a patched image runs on the author's camera (GF1 test 1). A recovery path exists in the firmware for a camera that still starts, but not for a broken flash, and `gf1usb` can back up the whole flash first (untested on a camera): [10-recovery.md](10-recovery.md).

## Next, if wanted

Open work: [05-next-steps.md](05-next-steps.md). Done work, tools and the settled facts a fresh session needs: [18-done.md](18-done.md).

### A look's tone as a curve (Dec 19; on the camera since Dec 23, see GF1 test 1)

`uv run looklab gf1 LOOK --mode MODE --stock <E-P2 image> --gf1 <GF1__122.bin>` writes a look's tone as the five curves of
one film mode, in a text file for `gf1fw patch --edits`. It makes no update file.

- Curve format: the 28 words are how far the curve rises over each segment; the knots run to 16384 in and 512 out (514 to 528 in a few). Decoding
  and encoding all 40 stock curves gives the same bytes.
- The look goes on top of Standard's curve of the same contrast level (`--base own`: the mode's own curve). The look's tone is its change of a grey
  on the E-P2: the contrast step, and also Highlight / Shadow and the fitted maps, which the E-P2 plugin does not apply.
- Result for all 26 looks in all 8 modes: within 3.3 of 255 of the wanted tone past the first segment, except Rose Matte (7) and Coral Haze (19).
  The largest word in the stock curves is 82, so larger ones are held there. That affects looks that lift black: a GF1 curve starts at 0, so the
  darkest tones rise steeply instead (those two looks).
- The hardware applies the curve to R, G and B each (GF1 test 2). Not known: how wide the slope registers are.
- Best modes to replace: Dynamic or Nature; Dynamic B&W or Smooth B&W for black and white looks. Standard also changes Standard B&W.

### A look's colour (Dec 23; on the camera since Dec 24)

`looklab gf1` now also writes the mode's ten colour tables (`looklab/gf1colour.py`; `--tone-only` leaves them alone). It takes the base mode's stock picture (Standard's), puts the look on it with the
E-P2 model, and fits the 4 gains, 4 cross terms and 24 hue values for each contrast level and light, with the look's own curve in place.

- Values stay inside the ranges the stock tables use. "Off" gives the base mode's tables back exactly.
- Muted colours count more than strong ones, and skin and wood hues double. Without that, the fit made strong colours right and brown shadows slightly worse.
- Portra 400 in Dynamic, daylight, contrast 0: 2.7 of 255 from the look on average (12.8 with Dynamic's stock colour). Strong blues miss most (16). On the RAW of test 1's scene: median 0.3, 95 % within 2.0.
- No table tints a grey. Warmth ([12-warmth.md](12-warmth.md)) and part of the toning ([13-toning.md](13-toning.md)): by a red and a blue gain for each film mode, a change of code.
- The tungsten tables are made with the same model, which holds for them (test 4).

**GF1 test 4: Portra 400 in Nostalgic on a chart, both lights (Dec 24, passed).** Colour distance from the look, of 255, mean (stock Nostalgic by the model): daylight 3.3 (10.9) over 127 patches, warm light 2.7 (10.9) over 162.
Near greys 1.5 and 0.6. Worst: red in daylight 6.8 (23.3), cyan in daylight 6.4 (7.7), blue in warm light 7.5 (19.9). Orange is 15 % too strong in both. No new fit is needed. Data and scripts: `flashtest/gf1/04-chart-two-lights/`.

**GF1 test 3: Portra 400's tone and colour in Nostalgic (Dec 24, passed).** Daylight, against the look put on a Standard shot of the same minute (Cb, Cr distance, of 255):

| | Camera | Model said | Stock Nostalgic in the same light (model) |
|---|---|---|---|
| Wall, pot, leaves, tatami, blue bag | 0.8 to 2.6 | 0.9 to 1.9 | 3.1 to 10.5 |
| Wood leg, dark wood | 5.1 | 6.2, 2.0 | 11.6, 4.2 |
| Orange mat | 5.3, 10.4 | 5.5, 11.4 | 10.7, 15.5 |
| Red ball | 8.6 | 14.2 | about 40 |

- The daylight was about 2.3 times brighter and 8 % warmer after the flash than before it. The camera and the look are compared in shots 4 seconds apart, so that does not touch the result. The photos of stock
  Nostalgic are from the dimmer light; the last column is the model's stock Nostalgic for the new light (it matches the old photos within 0.5 to 4.0). `light.py` in the test's folder.
- Over all flat patches: colour 2.6 on average (median 1.5), brightness 3.0. So the decoded tables hold for real objects, not only for a monitor.
- Strong orange and yellow stay a little weaker than the look, pale warm walls a little stronger.
- The look turns a red ball orange, on the camera and in the target alike: that is the look's own matrix on the GF1's red, not a fault of the tables (hue 20 degrees from the look, 3 from the change of light).

### GF1 test 5: six looks in one image (Dec 24)

Image 0x33 from the slots file runs, and every mode shows its own look. One scene in lamp light, model from the RAW files against the photos (Cb, Cr, of 255): Standard 1.0, Smooth 2.0, Velvia in Vibrant 2.0, Portra 400 in Nature
2.2, but **Teal Orange in Dynamic 8.0 and Bleach Bypass in Nostalgic 11.4**. Against the look itself those two miss by 12.7 and 15.2.

- **Likely cause: values Panasonic never uses at that place.** `gf1colour.RANGES` holds each kind of value (cross, gain, saturation, hue) to what the stock tables use anywhere, not at the same position. Both looks have hue values
  of -26 to -49 at numbers 2 to 4, where the stock tables stop at -4 to -8, and Bleach has cross term 2 at -40, where they use 4 to 64. Velvia is inside the stock range nearly everywhere and fits.
- Teal Orange's hue turn in orange was about 7 degrees, not 12. In Bleach the camera seems to drop the minus sign of cross term 2 (miss 6.3 with 40 or 6.8 with 88 instead of 11.4). Not settled: nearly all of the scene is one orange.
- Standard and Standard B&W are 6 of 255 brighter than their curve says here (alike to the last step), the other modes are not. Not explained; it did not show in test 4. It makes the page's previews 6 to 10 too bright for this scene.

### GF1 test 6: how saturation and hue really combine (Dec 24)

Test 4's charts again with image 0x33 on the camera, ten shots (no Vibrant). All 24 chart shots of tests 2, 4 and 6 fit one form, better than before:

    Cb = (gain, cross part) x (1 + s / 80) + h / 70 x Cr0
    Cr = (gain, cross part) x (1 + s / 80) - h / 70 x Cb0        Cb0, Cr0: plain YCbCr of R', G', B'

- Before, the turn was taken from the adjusted colour. The stock modes all have gains of about 80, where the two are alike; Bleach Bypass (gains 56) showed the difference: turns twice as large as expected.
- With this form, fitted without them, Bleach Bypass goes from 4.7 and 4.4 to 2.6 and 1.7 (daylight, warm); Portra 400, Standard and Smooth stay at 1.9 to 3.1. The minus sign of its cross term 2 was not the matter.
- **Teal Orange still misses by 5.6 and 4.8**, nearly all of it in orange (hue 3), where it has strong saturation and a strong turn at once. Not explained.
- So the converter now holds every value to what the model was seen to work for at that same place (`LOW`, `HIGH`), and saturation times turn at each hue as well (`BOTH`). `flashtest/gf1/06-chart-six-looks/ranges.py` makes the numbers.
  New predictions, daylight and warm: Teal Orange 4.2 and 3.6, Bleach Bypass 3.3 and 3.6, Portra 400 2.7 and 2.7, Velvia 2.9 and 2.8. Aerochrome (18) is out of reach.

### GF1 test 7: every look right, with its warmth (Dec 24)

Image 0x35: Teal Orange 2.2 and Bleach Bypass 0.7 of 255 from their looks on a colourful scene, and each slot's own warmth. Table: [12-warmth.md](12-warmth.md).

### Looks in slots (Dec 24)

`looks/gf1.toml` says which look each of the eight film modes gets; `looklab gf1pick` (page) and hand edits both change that one file, and `looklab gf1build` makes the image from it. The page refuses to
save over a change made elsewhere. `last_build` in the file goes up with each build, since the camera only takes an image with another build word than its own.
Until the correction of test 6, the slots file of test 3 gave the image of that test byte for byte. The page's preview then of Nostalgic differs from the camera's own photo of test 3 by 2.9 of 255 on average.

Way back from a bad flash: [10-recovery.md](10-recovery.md).
