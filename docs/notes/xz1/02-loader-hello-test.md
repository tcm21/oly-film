# XZ-1 camera test 2: the flash loader with the `hello` plugin

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Prepared Dec 17, 2026, rebuilt Dec 22. **Passed (Dec 22, 2026)**, see Result. Goal: our first code on the XZ-1. The image is the stock 1.5 with the loader's two edits (hook 7 B at 0x6ED05C28, stub 369 B at 0x6F0457BD) and the 3,076-byte `hello` plugin in the blank run at flash for 0x6F4C0000. Sources: `oly-film` `cameras/xz1/loader`, `plugin/hello`.

## Card

`flashtest/xz1/3-loader-hello/card/DCOLYMP/E0719999.BIN` (sha256 `77705ccc97f7575659b604b96ad686d0fd2fc754f5f65b9d0ee1e7e8a08c3389`, 55,509,056 B; plugin `447e60c3b4ce49f773dabf25ae38a7e86fdc9da628d3cca36041dd2cad75907c`). Use an empty FAT32 card; copy `DCOLYMP` to its root. The recovery image (stock) is in `fallback/` beside it, the same file as test 1's.

**Do not flash the old card `flashtest/xz1/2-loader-hello`** (Dec 17): its plugin overwrites its own stack when it writes the log ([README](README.md), Dec 22 recheck), and it uses the old file names.

Checked on the PC (Dec 22): only the hook, the stub and the plugin differ from stock, the block headers and tails agree, a second build is byte-identical, and the XZ-1 tests pass. `olyfw check` does not work for the XZ-1 (it walks the E-P2's menu rows).

This test is a flash without a try from the card first: that needs our loader in the camera, and the XZ-1 is still stock.

## What should happen

1. Flash exactly as in test 1: hold OK, switch on, release when the AF lamp lights, wait until it stops flashing, switch off.
2. Put the card (without the `DCOLYMP` folder if you like; it does not matter) in and switch on normally. The camera should start as usual. At start our loader copies the plugin out of flash, starts a task, waits for the card to mount, then runs `hello`.
3. After about 10 s, switch off and read the card: `FILMFX.LOG` in the root should hold lines like `hello: loaded at 6F4C0000, 3076 bytes, log 0`, `card mounted 1 ...` and `timer: ~1000000 us in 1000 ticks` (1000 ticks should be about a second, as on the E-P2).

## Result (passed, Dec 22, 2026)

`FILMFX.LOG` (209 bytes, kept in `flashtest/xz1/3-loader-hello/`):

```
[    0.000] ===== olyfw log boot: build d8c7c5b9, boot cause 01
[    0.450] hello: loaded at 6f4c0000, 3076 bytes, log 0
[    0.450] card mounted 1, usb cable 0
[    1.452] timer: 1002585 us in 1000 ticks
```

- Build `d8c7c5b9` is this image's plugin (its header sum), so the changed image was really written, and the hook, the stub, the copy from flash and the loader task work.
- The mounted flag, the file write and the task creation at priority 11 work. A tick is 1 ms and the timer at 0x99200050 counts microseconds, as on the E-P2.
- The camera took a photo afterwards (`PC220104`, "Version 1.5" in its EXIF).
- **Boot cause 1** is entry 1 of the key table, 0xC, which is one of the three states that start the update. The camera still started normally, so on this start the flag byte at 0x60621518 must have been set: that byte, not the table entry, probably says whether OK is held (inferred).

Not shown: that 0x6F4C0000 stays free while the camera is used (the canary test), `FILMDEV.BIN` from the card, deleting a file, recovery from an image that does not start.

## Outcomes

- **Log appears:** the hook, the stub, the flash copy, the task start, the card mount flag and the file write all work. Send me the file.
- **Camera starts normally, no log:** the loader did not reach the plugin or the mount flag (0x608AB180, read in the code, not measured) is wrong or the task could not be created (priority 11 unchecked). Nothing harmful; send what you saw (try taking a photo too) and I read the cause statically.
- **Camera does not start (black screen, no lamp):** the hook or stub crashes. Recovery: put the test-1 stock card in, hold OK, switch on. The update check runs before our hook, so this should work as in test 1 (it is the same path). If the camera does not react to OK at all, stop and tell me.

## After

Remove the log or leave it; it is only appended to. Take a few photos and look for any change in behaviour (freeze, slow shutter, lost card). The RAM-canary test (is 0x6F4C0000 really free) comes next.
