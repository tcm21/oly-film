# XZ-1 camera test 2: the flash loader with the `hello` plugin

Prepared Dec 17, 2026. **Not run.** Goal: our first code on the XZ-1. The image is the stock 1.5 with the loader's two edits (hook 6 B at 0x6ED05C28, stub 369 B at 0x6F0457BD) and the 3,040-byte `hello` plugin in the blank run at flash for 0x6F4C0000. Sources: `oly-film` `cameras/xz1/loader`, `plugin/hello`.

## Card

`flashtest/xz1/2-loader-hello/card/DCOLYMP/E0719999.BIN` (sha256 `262d059d185d1b8a92d7b62551eafa9c51c0617c86c8fad5e60ca2d9a6ab4fc8`, 55,509,056 B). Use an empty FAT32 card; copy `DCOLYMP` to its root. Keep the test-1 card (`flashtest/xz1/1-stock-reflash`) ready as the recovery card.

**This prepared card predates the file rename (Dec 20):** it writes `FOVEA.LOG`, not `FILMFX.LOG`. Rebuild it from
the current `oly-film` before running the test, and update the hash and sizes here.

## What should happen

1. Flash exactly as in test 1: hold OK, switch on, release when the AF lamp lights, wait until it stops flashing, switch off.
2. Put the card (without the `DCOLYMP` folder if you like; it does not matter) in and switch on normally. The camera should start as usual. At start our loader copies the plugin out of flash, starts a task, waits for the card to mount, then runs `hello`.
3. After about 10 s, switch off and read the card: `FILMFX.LOG` in the root should hold lines like `hello: loaded at 6F4C0000, 3040 bytes, log 0`, `card mounted 1 ...` and `timer: ~1000000 us in 1000 ticks` (1000 ticks should be about a second, as on the E-P2).

## Outcomes

- **Log appears:** the hook, the stub, the flash copy, the task start, the card mount flag and the file write all work. Send me the file.
- **Camera starts normally, no log:** the loader did not reach the plugin or the mount flag (0x608AB180, inferred) is wrong or the task could not be created (priority 11 unchecked). Nothing harmful; send what you saw (try taking a photo too) and I read the cause statically.
- **Camera does not start (black screen, no lamp):** the hook or stub crashes. Recovery: put the test-1 stock card in, hold OK, switch on. The update check runs before our hook, so this should work as in test 1 (it is the same path). If the camera does not react to OK at all, stop and tell me.

## After

Remove the log or leave it; it is only appended to. Take a few photos and look for any change in behaviour (freeze, slow shutter, lost card). The RAM-canary test (is 0x6F4C0000 really free) comes next.
