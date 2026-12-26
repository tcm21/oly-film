# The look in the photo's EXIF

Dec 18, 2026. Wanted by the author. Built and flashed Dec 19 (camera test 50). The sections up to Steps are the plan as written.
Since Dec 26 the code writes no strength (`Portra 400 Grain Low`), as there is none any more ([21](21-looks-by-picture-mode.md)); the flashed plugin still does.

## What a photo records today

- The maker note's ColorMatrix (ImageProcessing 0x2040, tag 0x0200) is the matrix the camera used, **with the look
  already in it** (look times the camera's own). The ORF and its JPEG carry the same one (RAW+JPEG shots of the card
  tests; one posterize test differs).
- There is no look name. `looklab` finds the look back on the computer, where each shot has a stock JPEG to compare
  with. From one file alone it depends on the picture mode, and strength and grain do not show.
- A RAW Data Edit does not use the ORF's matrix again: its JPEG equals the in-camera one (test 36), not one with the
  look twice.
- ImageDescription is `OLYMPUS DIGITAL CAMERA` (32 bytes, spaces, NUL last). UserComment is blank (125 bytes: 8 zeros,
  then spaces). Both are in the JPEG and the ORF.

## What to write

| Field | Text | Why |
|---|---|---|
| ImageDescription | `Portra 400 100% Grain Low` | Photo apps tend to show it as the caption. The longest, `CineStill 800T 100% Grain High`, is 30 of 31 characters |

- The author chose ImageDescription, the caption field (Dec 18). UserComment stays as the camera leaves it. What
  Lightroom shows is not checked.
- The name is the look the still build **used**: the dialog's pick on a develop, else the shooting look. One function
  gives it to both, noted at build time.
- FILM LOOK OFF, ART or SCN: write the stock `OLYMPUS DIGITAL CAMERA` text, so a develop cannot carry an old name over
  from the ORF (whether it would is not known).
- The bytes are saved before the writer and put back after, as fovea's `main_exif.c` does.
- Photos already taken are not changed in place. A develop writes the name into the new JPEG.

## Where (static)

- **The writer** (fovea's `exif_serialize`, E-PL3 notes (fovea `sdk/docs/exif.md`)): E-P2 **0x6F59364C**, the one hit
  of a masked byte match. Its first bytes are the E-PL3's hook bytes (`43 0c 2c 49 49`). A0 = record, A1 = output.
- **Callers:** 0x6F5649A4, 0x6F57EC07, 0x6F59FBA9, 0x6F5A3737, all with `[d2,d3,a2,a3],0x24`. The E-PL3 has two. Which
  serves JPEG, ORF or a develop is not known.
- **Record offsets** (the tag table, entries at 0x6F5DEE78 and 0x6F5DF01C): ImageDescription **+0x568**, UserComment
  **+0x808**. Their distance (0x2A0) is the same in a JPEG and an ORF from the camera. Do not take `main_exif.c`'s
  offsets: on the E-PL3, +0x568 is Artist.
- **Hook site** (`firmware.toml` exif_serialize): one RET, at 0x6F593B1E; no pointer to the first five bytes in the
  five blocks. The branch pattern at 0x6F59AF47 is inside another instruction. Run core not proven, as for the other
  hooks.

## Steps

1. **Probe, log only** (camera test 48, the same card as [15](15-in-camera-editor.md)'s; built Dec 18): **passed**
   (Dec 19, [04](04-camera-tests.md)). The writer's hook notes the file type (u16 at record +0x6EB8, 2 for an ORF), the record and ImageDescription, and the
   order against the still build. Shots: JPEG, RAW+JPEG, a RAW Data Edit. No marker is written: the design writes the
   field on every call, so what a develop carries over does not matter.
2. **Write the name**, from the card, with simulator tests first (built Dec 19, `bec5847`; camera test 49
   passed). Check JPEG and ORF on the computer, a burst, OFF, and a
   develop with another look. The ORF must still open and develop. Check too whether maker note CameraID (0x0209, the
   same stock text) changes with it. Does not wait for the dialog: it can be built first, with the shooting look.
3. **Flash** and repeat: done, camera test 50 passed (Dec 19).

**As built.** Three differences from the plan above:

- The settings named are those of the build that developed the picture (mode 1 or 0, or grain.c's own mode 4), kept until the camera's mode 4 pass
  (flashed with test 91, Dec 23). Before, the pass's own were taken, wrong if one was changed in the 1.5 s between (test 88).
- The writer is not given a name on every call. Each still build's last pass (mode 4) counts one photo to name and each
  call takes one; with none left (a JPEG Edit, if it builds nothing) the record is left alone. Test 48 showed a build
  before every photo and develop, with REC VIEW off only.
- Grain STANDARD reads `Med`, for length.
- `filmlook.exif=off` leaves the field to the camera.

Test 49: CameraID does not follow the field, and each ORF decodes (libraw). A JPEG Edit after a shot keeps its source's
caption.

## Later: the shot's look as the dialog's default

Wanted, not needed now (the author, Dec 18). The dialog would open on the look written in the photo. That needs the open
photo's text read back while the dialog is up. The plugin cannot read it from the card (`file.c` reads whole files into
static memory; an ORF is about 13 MB), so the camera's copy in RAM has to be found. Not traced. Photos taken before the
name is written have only the matrix.
