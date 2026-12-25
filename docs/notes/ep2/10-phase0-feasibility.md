# Phase 0: Feasibility check (a few evenings)

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

The E-P2 uses the older TruePic V processor, a generation before the E-PL3. Everything depends on whether its firmware looks enough like the E-PL3's for fovea's tools to apply.

1. **Get the E-P2 firmware image** for the latest body version. *(Done; see [the findings](01-firmware-and-cpu.md).)* As with the E-PL3, it has to come from circulating dumps or from the Olympus updater's download.
   - The latest E-P2 firmware is 1.3 (it added VF-4 support), and the body here is already on 1.3. The file needed is the 1.3 image: `OLY_E_<model>_1300_0000_0000.BIN`, where `<model>` is the E-P2's three-digit code (E-PL3 is `086`, E-M10 II is `120`; E-P2 still unknown).
   - OM Workspace still lists the E-P2, but it only downloads firmware for a body that is behind, and it keeps no reachable copy. With 1.3 installed it will most likely report "up to date" and fetch nothing.
   - Routes, easiest first:
     1. **Find a dump.** Search for the filename on mu-43.com, DPReview and similar forums; this is how fenykl and fovea got theirs.
     2. **Ask.** Post on mu-43; someone may have the file.
     3. **Query the update server.** Capture OM Workspace's update request (model, version, serial) with mitmproxy or Fiddler while the E-P2 is connected, then replay it claiming version 1.2 to get a signed, expiring link to 1.3. Static download links stopped working when OM System changed its hosting in late 2025.
   - Check a dump's size and sha256 against a second source; there is no official checksum.
   - Never let OM Workspace update the only body: firmware cannot be rolled back, and if the E-P2 cannot update from the card (step 4), the USB updater is the only recovery path.
2. **Run fovea's unpacker on it** (the `fovea` firmware commands in `py/fovea/`). *(Done: the format is shared and all checksums pass; see [the findings](01-firmware-and-cpu.md).)*
   - If it unpacks, the container format is shared, which is a big head start.
   - If it fails, you have to reverse-engineer the container, checksum and any compression first.
3. **Identify the CPU architecture.** Load the unpacked code into Ghidra.
   - If it disassembles cleanly as MN10300, fovea's toolchain, SDK and simulator tests all apply.
   - If it is a different architecture, the loader, SDK and plugins need rewriting, and the project becomes effectively a new [fenykl](https://github.com/atx/fenykl) (the E-M10 Mark II mod loader that fovea is forked from) built from scratch.
4. **Check the update mechanism.** Find out whether the E-P2 updates from SD card the same way: a `DCOLYMP/E0xx....BIN` file with OK held at power-on. If it updates only over USB from the Olympus updater, flashing a patched image is harder and riskier. *(Done Dec 12: it does, confirmed on the camera; see [the updater](02-card-updater.md).)*
5. **Look at related bodies.** The E-P1, E-PL1 and E-PL2 are probably also TruePic V (unverified). If the E-PL2 firmware is close to both the E-P2 and the E-PL3, use it as a stepping stone when matching functions.

**Decision point:** if the image unpacks, is MN10300 and updates from the card, go on to Phase 1. If two or more of those fail, seriously consider the fallback. *(Dec 12: all three pass.)*
