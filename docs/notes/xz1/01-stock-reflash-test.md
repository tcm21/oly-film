# XZ-1 camera test 1: no-change reflash of the stock firmware

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 17, 2026. **Passed (Dec 17, 2026)**, see Result. Goal: learn whether the XZ-1 accepts a card update file, which button starts it, and that the stock 1.5 image goes back on without harm. Nothing of ours is in this image.

## Card

`flashtest/xz1/1-stock-reflash/card/DCOLYMP/E0719999.BIN` is the unmodified `OLY_E_071_1502_0000_0000.BIN` (sha256 `7fff51c3f192de48c9ff7790037e2af2638cd836a4ca9a09f164dad95d7c4278`, 55,509,056 B). Copy the `DCOLYMP` folder to the root of a FAT32 SD card (an empty or freshly formatted one).

## Before

- Full battery (ideally a spare body: a flash that is cut off may brick the camera, and the XZ-1 has no known recovery path).
- Note the firmware version in the camera's menu (should read 1.5).
- The file name `E0719999.BIN` is a guess from the E-P2's `E0709999.BIN`; the updater's accepted names are not decoded.
- Which button starts the update is not decoded: OK is a guess (the E-P2's key code is the first of eleven table entries that match).

## Steps

1. Camera off. Card in.
2. Hold OK, switch on. (If nothing happens, try the other buttons one by one with the camera off in between; do not keep trying after a screen appears.)
3. Expected: an update screen. Let it finish; do not touch the camera or power. Write down anything on screen.
4. The camera restarts. Check the version is still 1.5 and a photo can be taken.

## Result (passed)

Hold OK, switch on: the AF assist lamp lights. Release OK: the lamp flashes rapidly while the camera updates (there is no update screen). When the flashing stops, switch off, switch on, take a picture: the EXIF Software field reads "Version 1.5" (the camera's menu does not show the version). So:

- `DCOLYMP/E0719999.BIN` is the accepted file name;
- **OK** is the update key (hold at power-on);
- the progress indicator is the AF assist lamp, not the screen;
- the stock image reflashes without harm, so it is a usable recovery card (for a camera that still starts the updater).

Not learned: how long it took, and nothing here shows that the flash was really written (the image was identical to what was in the camera). The next test with a changed image shows that.

## Report back (kept for later tests)

What screen or message appeared (a photo helps), which button worked, how long it took, and whether the camera is normal after. If nothing appeared with any button, say so: the file name or key is then wrong, and nothing was written.
