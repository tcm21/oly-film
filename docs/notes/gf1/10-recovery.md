# GF1: recovery from a bad flash

Dec 19, 2026. Question from the author: is there a way back? Read from the 1.22 firmware (Ghidra) and the web. **Tried on the author's GF1 (Dec 23): the USB backup, and a whole recovery with the unchanged backup. Both work.**

## Answer

Yes for most bad patches, no for a broken flash. The stock firmware has a startup programmer: with certain keys held at power-on it writes `A:\GF1.AHX` from the SD card to the flash, with no menu. It is part of the normal firmware, not a separate bootloader, so it only helps while the startup code is intact.

| What went wrong | Way back |
|---|---|
| Camera still starts to the menu | Stock file through the normal update (the patcher's floor 0x2F allows it) |
| Camera starts, then hangs or shows garbage (bad film table) | `GF1.AHX` at power-on: the tables are only data, and the keys are checked early |
| Startup, card or SD code damaged; power cut during a flash | None found in software. The flash chip would have to be rewritten outside the camera, or the main board replaced |

## The startup programmer (Ghidra)

- The startup task at 0x4000189A (not `FUN_40001873`, as written here before Dec 22) loads the settings (`FUN_40001a83`, called at 0x40001954) and then calls `FUN_40001af7` (at 0x40001992), which reads the keys.
- **Keys: hold DISPLAY + AF/AE LOCK while switching on, with the drive lever on SELF-TIMER.** Worked out from the GF1
  service manual and the firmware together (below). On the author's GF1 the lamps blinked (Dec 23, no `.AHX` on the card).
- `FUN_40001af7` needs both buttons and then reads the drive mode lever (`FUN_400b9bb7`, two sensors, `REC_MODE0` and `REC_MODE1` in the schematic):

| Lever | Code | Test | Action with both buttons held |
|---|---|---|---|
| SINGLE | 2 | `FUN_400ba305` | 0x74001FAC from 1 to 2: the manual's "temporary cancellation of INITIAL SETTINGS" (service mode until switched off) |
| BURST | 0 | `FUN_400ba345` | Sets 0x74121502, another test mode, and then (`FUN_40001b54`, if 0x74001FAC is not 1) 0x74001FAA, which is in the settings block. May stay on after power-off; **avoid**. With 0x74001FAC at 1 (a normal camera) `FUN_40001b54` clears it at once, so it should matter only when the initial settings are not done |
| AUTO BRACKET | 1 | `FUN_400ba37f` | Opens `A:\ESFFFFFF.BIN`, only sets a flag |
| **SELF-TIMER** | **3** | `FUN_400ba2cb` | **`FUN_400c89f0(0)`: program `A:\GF1.AHX`, else `A:\GF1E.AHX`** |

  Why these are right:
  - Buttons: the manual (p. 35) uses DISPLAY + AF/AE LOCK with the lever on SINGLE. The firmware's other combinations agree with the
    manual too: DISPLAY + MENU/SET + LEFT is logical 0x51, AF/AE LOCK + UP is 0x408, so 0x40 is DISPLAY (raw 0x800) and
    0x400 is AF/AE LOCK (raw 0x400), the two that `FUN_40001af7` wants.
  - Lever: `FUN_4001762a` turns code 2, 0, 1, 3 into drive mode 0, 1, 2, 3. Mode 1 uses the burst rate setting, 2 sets a flag of its own
    (bracket) and 3 uses the self-timer setting. That is the order on the lever (manual p. 17), one sensor changing per step.
    SINGLE = 2 then gives exactly the action the manual describes.
- `FUN_400c89f0` blinks two outputs (likely lamps), tries the card up to 11 times, and goes on with a normal start if there is no file. So the keys can be checked **without flashing**, with a card that has no `.AHX` on it.
  The blinking comes before the card is read. `GF1E.AHX` is tried only when `GF1.AHX` cannot be opened. A `GF1.AHX` under 0x600010 bytes, or
  with a bad line before the last one, is not flashed: it is read again, up to the 11 tries, and then the camera starts normally. A bad or cut-off **last**
  line passes and is flashed ("File format" below) (Dec 22).
  AUTO BRACKET runs the same function and blinks the same way, so blinking proves the two buttons, not that the lever is on SELF-TIMER.
- No version or model check was seen on this path. The start-up battery test (`FUN_4000224c`) looks to be skipped when these keys are held,
  so a full battery matters.

### File format

ASCII S-records (`FUN_400c86d4`, `FUN_400c8904`): `S3`, count `15`, 8 address digits, 32 data digits, checksum, CR LF. 48 bytes a line, addresses from 0 in steps of 0x10 with no gaps, then one `S7` line at the end. The file must be at least 0x600010 bytes. That is only 2 MB of data: a short file passes the check and the rest of the flash is then written with whatever was in RAM. **Only ever use a full 8 MB image.**

**A file cut off inside a line passes.** The reader takes any line it cannot read as the end mark, if it is the last thing in the file. A copy to the card that
stopped early nearly always ends inside a line, so from 0x600010 bytes on the camera would accept it and flash RAM contents after the cut. The test
`test_a_file_cut_inside_a_line_fools_the_camera_but_not_the_check` shows this on a model of the reader. Always check the copy on the card.

### The writer: `gf1ahx`

`lumixfw/ahx.py`, built Dec 19 at the author's request. Tested against a model of the camera's reader, and on the author's GF1 (Dec 23) with its unchanged backup.

```
uv run gf1ahx make --stock ../firmware/gf1-1.22/GF1__122.bin --dump out/gf1/flash.bin
uv run gf1ahx check path/to/card/GF1.AHX --stock ../firmware/gf1-1.22/GF1__122.bin --dump out/gf1/flash.bin
```

- With `--dump` (from `gf1usb read`) the camera gets its own settings and data back. Without it the file holds Panasonic's image, and it says what that replaces.
- It takes only a 1.22 dump whose firmware equals Panasonic's outside the camera's own areas, with at least one valid copy of the settings. No patched image.
- It refuses the name `GF1E.AHX`. It overwrites nothing. `*.AHX` is ignored by git; no recovery file is kept.
- `check` is for the copy on the card, after taking the card out and putting it back in. It compares every byte.

### What it writes

Same writer as the normal update: 0 to 0x7FC000. It ignores failed writes and ends in an endless loop that very likely resets the camera (below).

**Reread in the new disassembly on Dec 23** (keys, file reader, merge, erase, write, end). The earlier claims hold. New or sharper:

- **RAM:** the image waits at 0xB4A00000 to 0xB51FFFFF. Of the 411 functions `FUN_400c89f0` reaches by direct calls (8 indirect calls not followed), none but the
  recovery code itself names an address in it. Buffers reached only through pointers would not show.
- **Interrupts are off** from the first instructions of the RAM copy of the writer (0x400C7ACC) to the end. The write routine and the erase routine run from RAM too.
- **Blocks:** 64 KB steps from 0 to 0x7EFFFF, then 8 KB steps to 0x7FBFFF: 133 erases, startup code first. 0x7FC000 and up is never touched.
- **The end is very likely a chip reset:** 0, then 1 to port 0x8204, over and over. The startup code clears the same port (0x40001222), and the exception entry at 0x4000006A ends the same
  way (0x4010E489). So the camera should restart by itself. On the author's GF1 it started normally after the flash (Dec 23). **Let go of the keys once the lamps blink**: held through a restart they would start the whole write again.
- **No sign of failure:** a failed erase or word is ignored, and the lamps do not show progress while writing. The whole recovery took about 5 minutes on the author's GF1. Never switch off or take the battery out early.
- The author's backup, encoded by `gf1ahx` and put through the model of the reader, the merge and the write ranges, gives the same flash back byte for byte (in memory, no file made).

| File | Kept from the camera | Taken from the file |
|---|---|---|
| `GF1.AHX` | 0x7F4000 to 0x7F6DFF (likely factory adjustment), 0x1F8 bytes at 0x7F1E00 and 0x7F3E00 | All the rest, **including settings (0x7F0000 to 0x7F3FFF) and 0x760000 to 0x7DFFFF** |
| `GF1E.AHX` | Nothing | Everything. **Never use with Panasonic's file: it would overwrite the adjustment data** |

The normal update keeps the settings and 0x760000 to 0x7DFFFF; `GF1.AHX` does not. In Panasonic's file 0x760000 to 0x7DFFFF is all zeros. A camera very likely keeps its **face recognition data** there (traced Dec 22, table at file 0x4CFA0C; entries hold what looks like a name and a date): two 64 KB copies of a list, then 18 places of 0x5400 bytes for 320 x 240 pictures cut out around a face, up to 3 for each entry. Read through `FUN_400c7669`, written by `FUN_400c767c`. So a stock `GF1.AHX` very likely loses only the registered faces there. Panasonic's file, either way, also puts zeros in 0x7E0000 to 0x7EFFFF, which the camera saves with its settings (`FUN_400c7439`); what is in it is not known. A `GF1.AHX` made from the camera's own dump puts both back. A backup of the camera's own flash would avoid that, and the firmware has a command for one ("Backup over USB" below). `A:\ROMDATA.BIN` and `A:\FIRMWARE.BIN` are named in the image, but no code was found that uses them.

## What it does not cover

- There is one copy of the firmware and no separate loader in the 8 MB. The writer goes upwards from 0, so the startup code goes first; until the card code near 0x0C8000 and 0x0F0000 and the copied block (0x510000 to 0x6AB900) are written too, a stopped flash leaves nothing that can start the programmer. Whether the chip itself has a boot ROM is unknown.
- The 0x7F4000 to 0x7FC000 block that holds the film tables also holds values the startup needs, such as the key thresholds (RAM 0x7400B282, file 0x7FB5CE). A wrong edit there could disable the recovery keys. `gf1fw` therefore edits only the film mode tables.

## From the web

- **No GF1 recovery guide, and no report of a GF1 killed by a patched file, was found.** The hacking community flashed GH1 and GF1 bodies with PTool for years and went back to stock by the normal update ([PTool FAQ](https://www.dvxuser.com/threads/ptool-for-beginners-ptool-faq.213693/)). This is absence of reports, not proof.
- A refused patch was solved by a larger version step ([DVXuser](https://www.dvxuser.com/threads/gf1-stuck-in-japanese-after-first-firmwar-ptool-update.215226/)), which fits our header check.
- The same mechanism on the later GM1, GM1S and GM5: [AHX notes](https://github.com/flickering-star/lumix-firmware-research/blob/main/docs/reference/firmware/ahx.md) and [recovery coverage](https://github.com/flickering-star/lumix-firmware-research/blob/main/docs/guides/backup-recovery.md). They report a GM5 recovered and a GM1S installed this way, and also say it is not an independent loader. Their keys, addresses and 32 MB size do not apply to the GF1.
- [G1 service procedure](https://masterelectronicsrepair.blogspot.com/2019/04/panasonic-dmc-g1-panasonic-digital.html): DISPLAY + FILM MODE there. The GF1 differs.

## From the GF1 service manual (the author's PDF, read Dec 19)

The PDF is kept outside the repositories, at `research/gf1/panasonic-dmc-gf1-service-manual.pdf` (from the project root). Do not commit it.

- It does not mention `GF1.AHX` or any way to recover the firmware. A dead MAIN P.C.B. is replaced as a unit (p. 9); no schematic of it is given.
- Service mode: DISPLAY + AF/AE LOCK with the lever on SINGLE at power-on, battery and SD card in (p. 14, 35). It ends when the camera is switched off.
- **A flash backup exists.** Before a board is replaced, the "FLASH-ROM data" is to be backed up from the camera and written to the new board
  (p. 61; p. 9 calls it "EEPROM data"). This is done by the adjustment software talking to the camera, so the GF1's firmware must have a
  command for it. Which data it covers is not said. Without a backup the camera needs a full readjustment with a light box.
- The firmware chip is X9101, NOR flash, 64 Mbit (block diagram, p. 73): 8 MB, as in the image.

## Backup over USB (Ghidra trace, Dec 19)

**The stock firmware can send its flash over USB.** Service mode, the ID, the handshake and 0x5C were confirmed on a GF1 (Dec 23), and the whole flash was read. The reader is `gf1usb` (below).

**Read command: 0x5C** (`FUN_400d00ae`, from the dispatcher `FUN_400cedc9`). Request: start address and end address (end not included), both
32-bit little-endian, at frame bytes 4 and 8. It copies straight from those CPU addresses, with no limit on the address. The flash
is at 0x40000000 to 0x407FFFFF: the firmware itself reads 0x40760000 and 0x407F0000 there by plain copies. So 8,192 reads of 1 KB give all 8 MB,
with the settings, the adjustment data and 0x760000 to 0x7DFFFF.

- **Never ask for more than 0x400 bytes.** The length is not checked either: a longer read runs past the reply buffer in the camera's RAM.
- Do not read outside the flash range: other addresses are hardware registers, and reading some may have effects.
- Nothing is written by 0x5C. Its neighbours do write: 0x9C stores to any address, 0x34, 0x3D and 0x5B change the settings. A reader should be
  able to send 0x5C and nothing else.

**Getting there:**

1. Power on with DISPLAY + AF/AE LOCK held and the lever on SINGLE (service mode, above). This sets 0x74001FAC to 2.
2. Plug in USB with the camera in its recording state (`FUN_400273db` wants state 1; state 2 is playback, 1 is taken as recording, so a mode such as P).
   With 0x74001FAC not 1, `FUN_40028495` lets through USB mode 2, the initial value of 0x741214CF. Message 0xD005, `FUN_400bb1f7`.
3. The camera then shows up as **04DA:2370**, class FF/A0/B0, bulk OUT 01, bulk IN 82, interrupt IN 83 (`FUN_4011092a`, `FUN_40110b1c`). In normal use
   it is 2372 or 2373 (storage) or 2374 or 2375 (PTP). Windows has no driver of its own for 2370; WinUSB or libusb would be needed.
4. Vendor control request, type 0x40, request 0, no data: index 0 before a frame is sent to the camera, index 1 before each read (`FUN_400cea53`).
   The camera first sends one byte, the reply class, then the frame (`FUN_4010fbbf`, `FUN_4010f9ec`).

Frames: class, page, page inverted, opcode, data, checksum (sum of bytes 1 to N-3) at N-2, 0 at N-1. Request: class 08, 16 bytes. Reply: class 01, page 0,
opcode 05, 1,024 data bytes, 1,030 bytes in all.
The IDs, endpoints, handshake, frames and 0x5C agree with the [public notes on the GM1 and GM5](https://github.com/flickering-star/lumix-firmware-research),
where the reply is read in two steps (one byte, then the whole frame).

**The reader: `gf1usb`** (`lumixfw/usbread.py`, Dec 19). Tested against a model of the camera written from the firmware, and used on a GF1 on Dec 23: all 8 MB twice in 3 min 18 s, 0 retries.

```
uv run --group usb gf1usb info
uv run --group usb gf1usb read --stock ../firmware/gf1-1.22/GF1__122.bin
uv run gf1usb compare out/gf1/flash.bin --stock ../firmware/gf1-1.22/GF1__122.bin
```

- It can only send 0x5C, for one whole 1 KB block inside the flash. It refuses any model but the GF1 (header word 0x6AA).
- It reads the flash twice, the second time backwards, and saves only if both agree: a reply does not name its address. It never overwrites a file.
- **Timing, measured on the camera (Dec 23):** the first index 1 request must come some ms after the frame. Sent at once it is usually lost and no
  reply comes, very likely because the camera has not handled the frame yet (`FUN_400ceac4`). With 5, 20 or 50 ms between them 48 of 48 blocks were
  read; the reader waits 10 ms. The second index 1 request, before the 1,030 bytes, is always needed: without it 0 of 84 reads worked.
- On Windows 04DA:2370 needs the WinUSB driver (for example with Zadig), installed for that ID only.
- The camera left USB within some minutes of being idle in service mode (Dec 23; the author found it asleep). Set its sleep time to 10 minutes first; the backup then ran through.
- 0x740000 to 0x74FFFF may be empty (0xFF): the camera erases it itself, once (`FUN_400c7095`, when 0x74001FAE is 0x100 or 1; flag 0x74001FB2). In Panasonic's
  file it holds characters of a font. `gf1usb` and `gf1ahx` accept it only when the whole block is empty and the setting word is one of those.
- The dump holds the camera's serial number and adjustment data. It goes to `out/`, which git ignores.

**Service mode is temporary in the code too:** when settings are saved, a value of 2 or more at 0x74001FAC is first put back from flash (`FUN_400c72a9`, `FUN_400c7439`).
While in it, do not press PLAYBACK and then AF/AE LOCK + UP (`FUN_40028c3d`): that cancels the initial settings for good, and the camera then asks for its region.
The manual (p. 15) says the region can be chosen only once after a new board.

**What this means for `GF1.AHX`:**

- A file made from the camera's own dump puts its own data back. This is the better recovery file.
- The settings in Panasonic's file pass the boot check (`FUN_400c7064`) but have 0x74001FAC at 0, "initial settings not done". After a recovery with
  stock content the camera would likely need the INITIAL SETTINGS procedure of the manual (p. 14, 15).

## If this is taken further

1. Confirm the keys on a GF1 with an SD card that has no `.AHX` file: SELF-TIMER plus the two buttons should blink lamps, then start normally.
2. Back up the flash: `gf1usb info`, then `gf1usb read`.
3. `gf1ahx make` from that backup, copy to a card, `gf1ahx check` on the copy.
4. On a spare body only, with the author's go-ahead: prove the recovery with the unchanged dump before any patched image.

Dumps: `research/gf1/ghidra/out/` (`ahxd`, `ahxk`, `keys2`, `rec`; lever and buttons: `lev` to `lev6`; USB: `usb1` to `usb15`).
