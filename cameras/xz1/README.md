# Olympus XZ-1 (model 071), firmware 1.5

Camera status: [docs/notes/README.md](../../docs/notes/README.md). This folder is where the XZ-1 port goes: `camera.toml` (facts), `loader/`
(patch sites), `arch/` (runtime for the plugin). The menu rows are in `plugin/xzlook/menu.c`.

Seen in `OLY_E_071_1502_0000_0000.BIN` (sha256 in `camera.toml`, Dec 17, 2026):

- Same container as the E-P2: five blocks, the same scramble and checksum (`tools/unpack_all.py`).
  Block 0 main code 0xA7FFC0 (11 MB), block 1 language data 0x21FFFC0, block 2 `b106` 0x25FFC0, block 3 images
  0x5FFFC0, block 4 the stabiliser (OM) 64 KB.
- The main code has a model table with `XZ-1`, and the card name pattern `E071????BIN` next to `DCOLYMP`.
- MN10300 (about 40,000 return opcodes, 28,000 `mov imm32,An` pointers). Run base 0x6EC81420, the same `+0x1420`
  shape as the E-P2 and the E-PL3.

The card updater was read (Dec 17): same checks as the E-P2 (model bytes 0x0710, block checksums, no version or signature seen), details in `docs/notes/xz1/README.md`.

`loader/` has the FLASH loader (Dec 17, 2026): `loader.S` and `loader.ld` are the E-P2's with the XZ-1 addresses, and `flash.toml` pins the assembled bytes (hook at 0x6ED05C28, 369-byte stub over the `tft` debug-shell handler at 0x6F0457BD, payload RAM 0x6F4C0000). It passes the same GDB-simulator scenarios as the E-P2's (`tests/test_flashboot.py`) and the checks against the stock image (`tests/test_xz1_loader.py`). **Runs on the camera (test 2, Dec 22, 2026).**

`arch/` is the plugin runtime (the E-P2's ported: `target.toml`, `link.ld`, `crt0.S`, `file.c`, `usb.c`, `oly_target.h`, and `firmware.toml` with the functions and data the runtime uses) and `plugin/hello/` is a test payload that logs to `C:\FILMFX.LOG`. `uv run olyfw --camera xz1 build --stock ../firmware/xz1-1.5/OLY_E_071_1502_0000_0000.BIN` builds `out/xz1/card/DCOLYMP/E0719999.BIN` (stock plus the hook, the stub and the camera's plugin, now `xzlook`; the rest of the image is stock). `hooks.c` is the E-P2's code (Dec 23), works on the camera (test 4). `plugin/memcheck` (camera test 3, passed) and `plugin/colourprobe` (test 4, passed) are run from the card, as is `plugin/xzlook`, the first film looks (test 5, passed) (`docs/notes/xz1/03-memory-and-colour-test.md`). `xzlook` is flashed (test 6, passed: `docs/notes/xz1/05-flash-looks-test.md`), with Highlight and Shadow since test 7 (passed: `docs/notes/xz1/06-highlight-shadow-test.md`). Toning is flashed since test 8 (passed: `docs/notes/xz1/07-toning-test.md`). The Film Look and Grain menu rows are flashed since test 13 (passed: `docs/notes/xz1/13-kept-choices-test.md`). The update file name and key (OK) are camera-tested (stock reflash). Seen working in test 2: the mounted flag, the whole-file write, the timer, the task priority. Unverified in `arch/`: the base-directory offset 0x1C of `fat_drive_info` (read at the XZ-1's own caller at 0x6EC9DEC2), the delete call (`oly_fremove`), the boot-cause word (the wake-reason index, as the XZ-1 has no located power-on factor), the USB-boot test.

The image functions and hook points (colour matrix, tone curve, sharpening, noise filter, EXIF) are in `arch/firmware.toml`, static only (Dec 22); `arch/insn-forms.tsv` is the XZ-1's own instruction table.

The plugin's RAM stayed untouched in camera test 3 (Dec 23). The menu tables are in `docs/notes/xz1/11-menu-map.md`. Not known yet: the display layers. Plan: `docs/notes/xz1/`.
