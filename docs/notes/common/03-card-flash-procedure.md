# Card flash procedure

Confirmed on the E-P2 on Dec 12 by reinstalling stock 1.3. The steps match those documented in [azqeurio/om-c-firmware](https://github.com/azqeurio/om-c-firmware) for other Olympus bodies.

1. Copy the image to the card as `DCOLYMP/E0709999.BIN`. FAT32 card, no other `?070????BIN` files on it. Fully charged battery, lens off.
2. Hold **OK** and switch on. The LED lights up.
3. Release OK. The LED stays lit while the firmware is written; leave the camera alone.
4. The LED starts **blinking rapidly**: the update is finished.
5. Switch off, then on again. Check the version in the menu.
6. Delete `DCOLYMP/E0709999.BIN` from the card, so a later power-on with OK held doesn't flash it again.

## Notes

- **E-PL3 has the same updater.** Its main code contains every one of these strings (`[usr]firmup`, `FIRMUP_CLI`, `RebootFlag`, `OLY or O jya Nai`, `S086/E086????BIN`, `usr_checksum_error`, `Seikou`/`Shippai`/`Owariyade`). fovea's E-PL3 recovery card (`DCOLYMP/E0869999.BIN`, OK held at power-on) works, so the same procedure should work on the E-P2.
- **Still open:** no battery-level check was found on the card path itself; the boot-time `BCHK_MAIN` battery task may stop the camera first. The key-code mapping and the `[BC FUP]` path (`EBCFIRMUP`, `ID CHECK`; it looks like a separate boot-code updater) have not been looked at.
