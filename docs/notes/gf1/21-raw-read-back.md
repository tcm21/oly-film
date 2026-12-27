# GF1: can the firmware read an RW2 back?

Dec 27, 2026. The author's question, with a RAW Data Edit as on the E-P2 in mind. Read from the 1.22 firmware only: nothing was run in the simulator or tried on a camera.

## Answer

**The file yes, the picture no.** The camera reads whole RW2 files, sensor data included, to send them over USB. In playback it reads only the JPEG inside the RW2. No code was found that takes the sensor data of a file and develops it.

## What reads an RW2

All file reads found go through `FUN_40181b1e` (file, destination, length), except those of the updater and the recovery. No pointers to the functions below are stored in the image, so no hidden callers were found.

| Function | Reads | For |
|---|---|---|
| `FUN_4016cff2` | the first 0x4000 bytes, then up to the end of the JPEG that tag 0x2E names | playback, and rewriting the JPEG's tags |
| `FUN_4016d17b` | at most 0x10000 bytes | the header and thumbnail |
| `FUN_4017cd91`, by `FUN_4017cd26` | **any part of the file**: it names `.RW2` and `.RAW` itself, seeks, and reads up to 0xFA000 bytes at a time | USB: its result codes (0x2001, 0x2009, 0x201D, 0x2013) are PTP's |

- In the author's files the JPEG ends at 0x9D200, and there the sensor data starts (tag 0x118). It is 14,008,320 bytes, 855 blocks of 0x4000.
- `FUN_40173927` looks only for tags 0x2E and 0x10F, `FUN_40173c01` also for 0x112 and 0x132. No instruction in the firmware compares with 0x117 or 0x118, the size and place of the sensor data. The camera writes them (`FUN_40174032`).
- The playback edits (RESIZE, TRIMMING, LEVELING) are the only ones in the menu texts, beside TITLE EDIT. No text for developing a RAW was found.

## What a RAW Data Edit would need

- There already: open, seek and read at any place, `FUN_4017cd26(volume, name, destination, length, offset)`.
- Not there, or not known:
  - the sensor data in a photo frame. That the frame has the file's format is concluded from the sizes, not seen ([11-grain.md](11-grain.md)); the frames are at mapped addresses;
  - the shot's settings (white balance, black level, lens), which the develop step takes from the capture, not from a file;
  - starting the develop step (`FUN_400b422e`) without a capture;
  - a screen for it.

Not planned: loading is the small part, and a mistake in the develop step could stop the camera on every photo.
