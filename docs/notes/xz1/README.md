# Olympus XZ-1 (model 071, firmware 1.5)

Dec 17, 2026 · TCM

Open work: [05-next-steps.md](05-next-steps.md). Camera: the stock reflash (test 1, [01-stock-reflash-test.md](01-stock-reflash-test.md)) passed on Dec 17, 2026, and our loader with the `hello` plugin (test 2, [02-loader-hello-test.md](02-loader-hello-test.md)) on Dec 22. Steps 1 and 2 below are done (static, Dec 17, 2026). This is the Phase 0 plan, the same shape as the E-P2's ([10-phase0-feasibility.md](../ep2/10-phase0-feasibility.md)). The code side is `cameras/xz1/`.

## What is known (static, from `firmware/xz1-1.5/OLY_E_071_1502_0000_0000.BIN`)

- The file is the XZ-1's: the main code has the model table entry `XZ-1` and the card name pattern `E071????BIN` beside `DCOLYMP`. sha256 `7fff51c3…164c4278`, 55,509,056 bytes.
- Container as the E-P2's: five blocks, all checksums pass with `tools/unpack_all.py`. Block 0 (main code) is 11 MB, load address in the header 0x40060000.
- CPU MN10300, run base **0x6EC81420** (3,586 string pointers match; the `+0x1420` shape is the same as the E-P2's and E-PL3's).

## Findings: the card updater (Ghidra, `research/xz1/ghidra/`)

Block 0 imported at 0x6EC81420: 43,720 functions, 43.4% of the block disassembled, 183 error bookmarks (the E-P2's were 93 on a smaller block). Listing of the updater: `research/xz1/ghidra/out/updater_dump.txt` (37 functions, 0x6ED3350F to 0x6EF04622), made with `tools/ghi.sh` and `tools/ghl.sh`.

**That is the old Ghidra module (txt231); to read decompiled code use the new project** `xz1_mn103` (nsud-dev/ghidra-mn103, [why](../ep2/01-firmware-and-cpu.md)): `sh tools/xz1/ghm.sh run <Script>.java ...` or `gui`; import takes about 5 minutes. 43,719 functions, 44.1% of the block, no function called with two different register lists or frame sizes.

**Rechecked Dec 22 with the new module.** Of the 81 functions these notes, `cameras/xz1/` and the old listings name, 12 use `exth` or `extb`, nearly all only to pass a task number. No claim here was wrong because of them. The recheck did find other things:

- **Our file code passed requests that were too small** (`cameras/xz1/arch/file.c`, copied from the E-P2; fixed). The XZ-1's whole-file read also writes +0x2C (from the exFAT "no FAT chain" bit, `FUN_6ed34166`), so its request is 0x30 bytes, not 0x2C. Its whole-file write also writes +0x30 to +0x47 (`FUN_6ed74779`); ours was 0x2C bytes on the stack, so every write would have overwritten 24 bytes beside it. The E-P2's functions stay inside 0x2C bytes. The loader was not affected: the extra word falls in the unused end of its frame.
- **The card-mounted flag is confirmed** (0x608AB180, table below).
- **The file split** takes up to 13 blocks, not 12, and its caller reports 0x3322.
- **An eighth `E` block kind**, low byte 7 (`NOREXE`): written at its load address without the + 0x40000000, after the main code, and then the update ends itself. The stock file has none; never build one.

It is the E-P2's updater with the model number changed. Each point below was read in the decompiled code:

| | E-P2 ([02-card-updater.md](../ep2/02-card-updater.md)) | XZ-1 |
|---|---|---|
| Model check on each block header (big-endian bytes 2 and 3) | 0x0700, else error 0x3202 | **0x0710**, else 0x3202 (`FUN_6ed34652`, `FUN_6ed3621b`) |
| Block kinds by header type byte | E main, A language, L lens, F flash, M IBIS | the same letters; a bad sum gives 0x3211 (E), 0x3210 (A), 0x3212 (L), 0x3213 (F), else 0x3203. The model is checked on E, A and M blocks |
| Checksum | head and tail first 20 bytes equal, sum is 0, before any write | the same (`FUN_6ed3621b`, error text `FIRMUP_CHECKSUM_ERROR`, `usr_checksum_error`) |
| File split | up to 12 blocks, else 0x3321 inside, reported as 0x3322 | up to **13** blocks, the same codes. 0x3321 is also reported for two blocks of the same kind (A, L, F, M) |
| Version / signature | no version check | **no version compare and no signature check seen on this path.** A string `sign: ____ size: %d addr` at 0x6EE89674 is elsewhere and unread |
| File name | `E070????BIN` | `E071????BIN` (also S, G, H, W, A, M, V, N), in `DCOLYMP`; search table at 0x6F02B664 |
| Success and failure | `Seikou`, `Shippai` | the same (`FUN_6ef0419c`, `FUN_6ef042ce`) |

So a repacked XZ-1 image with the header model bytes `07 10`, valid checksums and the original load addresses should be taken, like the E-P2's. `DCOLYMP/E0719999.BIN` matches the name pattern. This has not been tried on the camera.

Still unread: the file size limit, the sub-CPU (`S071`) and other firmwares in the same card folder, and the `sign:` string.

## Findings: the update key and the boot order (Dec 17, 2026)

Listings: `research/xz1/ghidra/out/trigger_dump.txt` and `key_dump.txt`.

**Trigger: the same code as the E-P2** (`FUN_6f1edb87` there, `FUN_6ed36459` here). The update starts only if the key state at power-on is `0xC`, `0x1000001` or `0x1000002` **and** the byte at RAM `0x60621518` is 0 (the E-P2's flag is at `0x603896E4`; what it means is still unknown). The key state is a lookup of the raw key value (u16 at `0x6069C586`) in a table of u32 at `0x6EE44100`. The first eleven entries of that table are the same on both cameras, so the same raw key values (indices 0, 1, 8, 9 and 10) give those states. On the E-P2 holding OK starts the update. **Which XZ-1 button gives those indices is not decoded; OK is the best guess, not a finding.** The E-P2's reboot-flag paths (`REBOOT SYSTEM UPDATE`, `REBOOT USER UPDATE`) are reached the same way here (`FUN_6ed33f61` calls `FUN_6ed3648f`); that function is 4 bytes, so the paths are dead code like on the E-P2.

**Boot order** in the user-mode init `FUN_6ed053d0` (the E-P2's `FUN_6f1bae43`):

1. It logs `Usr1`, starts the tasks (`FIRMUP_SRV` at 0x6ED0545B, then the rest, up to `TSK_FACE_FD`, `TSK_HDMI`, `FILECLBK`), then calls `FUN_6ed33f61` at **0x6ED05A01**: the SCPU init, the reboot flag and the key check.
2. Result 1: it logs `[usr]firmup`, starts task `FIRMUP_CLI` (0x6ED05A8C), and the update runs from the card.
3. Otherwise: `USR_FAST`, then `FUN_6ed33fdc`, `FUN_6ed340b4` and the normal start, `USTART1` (0x6ED05AD9).

So, as on the E-P2, a hook placed on the normal-start path (after 0x6ED05A08, near 0x6ED05AC4 to 0x6ED05AD9, the analogue of the E-P2's 0x6F1BB417 in `USTART1`) runs after the update check, and a bad plugin can be replaced from the card. A patch anywhere before 0x6ED05A01 in that function, or in the kernel and driver start that runs before it, may break boot before the check and would not be recoverable that way. E-P2 test 1 hung with a hook in `usr1` at 0x6F1BB279 and was still recovered, which fits this. The XZ-1 has not been tested.

**Not covered:** a power cut or empty battery during the flash (the main code is written last, kernel-side recovery is unknown), the flag byte at 0x60621518, and whether the camera has a boot ROM that can take a firmware over USB.

**So the stock image should work as a recovery card:** `DCOLYMP/E0719999.BIN` is the unmodified stock file (valid model bytes and checksums, no version check), the camera started with the update key held. **Tested on the camera Dec 17, 2026** ([01-stock-reflash-test.md](01-stock-reflash-test.md)): it works. OK held at power-on starts the update, the AF assist lamp flashes while it runs, and the camera comes back as Version 1.5 (EXIF).

## Findings: what the loader needs (static, Dec 17, 2026)

Every piece the E-P2's FLASH loader ([06-port-notes.md](../ep2/06-port-notes.md), `cameras/ep2/loader/loader.S`) uses has an XZ-1 counterpart. Functions were found by masked byte match from the E-P2 (`tools/xmatch.py`), then checked in Ghidra. Run addresses, XZ-1 firmware 1.5:

| Piece | E-P2 | XZ-1 | How found |
|---|---|---|---|
| `OlyTaskSleep` | 0x6F190511 | **0x6EC9052C** | exact byte match |
| `OlyTaskSelfEnd` | 0x6F19052D | **0x6EC90548** | seen in the updater, `[],8`, next to Sleep as on the E-P2 |
| `OlyTaskCreate` | 0x6F19056E | **0x6EC906B6** | exact match |
| irq mask / restore | 0x6F19092F / 0x6F190950 | **0x6EC909FF / 0x6EC90A20** | exact match |
| `dcache_purge_all` | 0x6F2A3E45 | **0x6ECA2DE5** | exact match |
| `dbg_puts` / `dbg_puts_hex` | 0x6F1BBEFC / 0x6F1BBF74 | **0x6ED064C8 / 0x6ED06540** | exact match |
| start task by ID | 0x6F190435 | **0x6EC90450** | exact match |
| `flash_copy` (`D1 = 0x103`) | 0x6F1BF219 | **0x6EC9D3EC**, `[d2,a2],0x4c` | exact match; USTART1 calls it |
| whole-file read | 0x6F1ECD7F, `[d2,a2,a3],0x58` | **0x6ED340F8**, `[d2,a2,a3],0x6C` | same code, request fields at the same offsets; the call's frame size differs |
| whole-file write | 0x6F22C785 | **0x6ED74758** (from `memdump`, FUN_6ed7f3f5) | same 33-byte dispatcher |
| card-mounted flag | u16[2] at 0x60415CF8 | **u16[3] at 0x608AB180** | the mount (`FUN_6ed6e743`) sets 1, a failed mount, the unmount and the FAT init set 0, and file requests answer 0xD0E while it is 0 (`FUN_6ed6d815`) (Dec 22) |
| `USTART1` task body | 0x6F1BB2A5 (task 90) | **0x6ED05AF0** (task 88) | static task table at 0x6ECF3DF0 (28-byte entries, as 0x6F1A9110 on the E-P2) |

**Hook site.** In `USTART1` the two section copies come first (`flash_copy` of 0x6F03B000 to 0x6F4B5E0C, from flash 0x80419C00). The E-P2 replaced a trivial `call … ,[],0` after them. Here the same shape exists at **0x6ED05C28**: `dd a4 47 01 00 00 00` = `call 0x6ED1A3CC,[],0` where `0x6ED1A3CC` is `clr d0; retf`, so the replaced call returns 0 and the next instructions reload D0 for the next start-task call. sha256 of those 7 bytes `85bc05a5…354e6d`. It is after the update check (0x6ED05A01), so a bad plugin should stay recoverable from the card.

**Stub area for the loader's code.** The `tft` command of the serial debug shell, as on the E-P2: **0x6F0457BD, 1,750 bytes** (it starts `[TFT DBG]START`). Only the shell command table (two entries) points to it. It lies in the section `USTART1` copies to RAM before the hook, and the E-P2 loader needs 369 bytes.

**Payload RAM (candidate).** After the last section `USTART1` copies (ends 0x6F4B5E0C) the image has 1.7 MB of `0xFF` up to 0x6F663000, where the next overlay (`USTART4`) loads. The reset code copies to no address in that range, and no code loads an address from it. **Candidate: load 0x6F4C0000, 0x3E000 bytes, loader stack above it**, all inside the blank run; from flash alias 0x8089EC00 (the formula reproduces the second `USTART1` copy's source). On the E-P2 this area was only trusted after a canary check on the camera (240 checks), so the same check is needed here.

**Not yet checked:** task priorities and the valid range (E-P2: 1 to 16, most tasks at 11), and the E-P2's `FOVEA.BIN` model field (`E-P2` in the header; the XZ-1's loader would check `XZ-1`).

## The loader (built Dec 17, 2026, `oly-film` `cameras/xz1/loader/`)

`loader.S` is the E-P2's with the table's addresses, the mounted flag at 0x608AB180, load 0x6F4C0000, flash source 0x8089EC00, model `XZ-1` and the read call's frame 0x6C. It assembles to 7 bytes (hook) and 369 bytes (stub, the same size as the E-P2's); `flash.toml` pins them with the sha256 of the stock bytes they replace. Checked without a camera:

- the pinned bytes are what the source assembles to;
- the six simulator scenarios of the E-P2 loader (no override file, override file, bad override, read error, card mounted late, no plugin in the image) pass on the XZ-1 bytes at the XZ-1 addresses, with the harness's mocks at the XZ-1 function addresses;
- the edits replace exactly the stock bytes analysed, do not overlap, the hook is after the update check and calls the stub, the stub is inside the section `USTART1` copies, and the plugin's room in the stock image is blank.

The loader, the mounted flag, priority 11 and the file write then worked on the camera (test 2, Dec 22). Still not shown: that RAM at 0x6F4C0000 stays free. The plugin runtime (`cameras/xz1/arch`), a `hello` test plugin and the image builder now exist (Dec 17, 2026): `olyfw --camera xz1 build` gives a card file `E0719999.BIN` that differs from stock in the hook (6 B), the stub (369 B) and the 3,040-byte plugin only, and reads back with valid checksums (`tests/test_xz1_image.py`). Still no hooks, menu rows or film-look plugin. The next camera test is the RAM canary check, from the card as `FILMDEV.BIN`.

## The image functions (static, Dec 22, 2026)

The image module is the E-P2's, in the same order in memory (about 0x6ED36400 to 0x6ED45000; the E-P2's 0x6F1EDD00 to 0x6F200000), so what
[ep2-port.md](../../ep2-port.md) says about the pass holds here except as below. Functions were paired by their decompiled C
(`tools/cmatch.py`), then compared line by line. In `cameras/xz1/arch/firmware.toml` with their register lists and hook bytes;
`tests/test_xz1_image.py` checks those against every CALL in the stock image. Nothing here has run on the camera.

| What | E-P2 | XZ-1 | The C compared |
|---|---|---|---|
| `img_exec`, `img_pass` | 0x6F1EDDC0, 0x6F1EE184 | 0x6ED36527, 0x6ED36A90 | the same |
| Handler by `ucMode` | table 0x6F3105B8 | table 0x6EE6276C | modes grouped the same way |
| Curve block, stills (modes 0 to 5) | 0x6F1FD3A7 | **0x6ED40603** | same steps; `[d2,a2,a3],0x20`, not the E-P2's list and frame |
| Curve block, modes 8 and 9 | 0x6F1FE82F | **0x6ED42E90** | same steps; `[d2,a2,a3],0x18` |
| Curve block, developed pictures (16, 21 to 23, 28) | 0x6F1FEC7F | 0x6ED43328 | the same but for constants |
| Tone setup, matrix builder | 0x6F1FEED5, 0x6F1FEFF7 | 0x6ED43690, 0x6ED43819 | same steps |
| 3x3 multiply, normaliser | 0x6F1FF366, 0x6F1FF5C5 | 0x6ED43B8E, 0x6ED43DED | the same |
| Tone curve selector | 0x6F1FFDA2 | 0x6ED449A3 | one more step (below) |
| Sharpening: threshold, strength | 0x6F1FF638, 0x6F1FF6C2 | 0x6ED43E60, 0x6ED43EEB | the same; other tables |
| Write the block to the image processor | 0x6F1F4D97 | 0x6ED380F8 | the same |
| Upload the curves | 0x6F1F5B0F | 0x6ED38E70 | one more condition (below); frame 0x10 |
| Noise filter block, modes 0 to 5 and 8/9 | 0x6F1FD4C2, 0x6F1FE945 | 0x6ED40751, 0x6ED42FC3 | the same; two more filter codes skip it |
| EXIF writer | 0x6F59364C | 0x6F07FF28 | same shape; ImageDescription at rec+0x5A8 |
| `camera_info_get` | 0x6F373A3A | 0x6EDDE447 | same steps; frame 0x10; the setting ids are not checked |
| `queue_send` | 0x6F190232 | 0x6EC9023D | same steps |
| `sem_wait`, `sem_signal` | 0x6F190354, 0x6F1903AA | 0x6EC9036F, 0x6EC903C5 | the same |

Also paired, for grain later, not in the table: the JPEG heap's find and free 0x6ED4EA69 and 0x6ED4D5D7 (16 blocks of 0x3310C0 bytes), the
mix pass (mode 24) 0x6F07F4C2.

**The curve block has the E-P2's layout:** matrix +0x38 to +0x49, sharpening +0x4C/+0x4E, tone curve pointer +0xE0, gamma curve pointer
+0xE4, Cross Process +0xE8 to +0xF0. The registers are the same too (0x9B610000, 0x9B612800).

**What moved** (a plugin with the E-P2's offsets would read and write the wrong fields):

| Field | E-P2 | XZ-1 |
|---|---|---|
| Handler's work block: ISO value (shSv) | +0x18 | +0x2C |
| sharpness, contrast, gradation | +0x1D, +0x1E, +0x1F | +0xBD, +0xBE, +0xBF |
| `ucExpose`, saturation | +0x20, +0x21 | +0xC0, +0xC1 |
| `ucType`, noise filter, picture mode | +0x22, +0x23, +0x25 | +0xC2, +0xC3, +0xC5 |
| `ucFunc`, `ucTcp` | +0x26, +0x2B | +0xC6, +0xCD |
| IMG_PARAM: flags, matrix | +0x0C, +0x10 | +0x10, +0x14 |
| sharpness, contrast, gradation, `ucExpose`, saturation, noise filter | +0x58 to +0x5D | +0x60 to +0x65 |
| picture mode | +0x5F | +0x67 |

IMG_CTRL's fields that were compared (+0, +0x1C, +0x34, +0x3C, +0x99, +0x9B) did not move.

**What is different:**

- **Tone curve.** After choosing the curve the selector can put it through a function (0x6ED4A78B) with five values from the shot, when IMG_PARAM's
  flags have bit 0x2; the result is in RAM (0x608741D0 or 0x608743D0). What it is for is not read. A hook that replaces +0xE0 after
  the builder also replaces this. The upload then sends +0xE0 whenever that step ran, and otherwise only when the pointer changed, as on the E-P2.
- **ISO.** Sharpening tables have 12 ISO points, not 8. The strength's gain stops at 256 (1.0): the E-P2's goes on to 448.
- **Filter codes** 0x5B to 0x5E, 0x60, 0x61, 0x68 and 0x69 are new.

**Modes:**

- Live view and movie frames: 8 or 9 (`FUN_6ee066a9`), as on the E-P2: 9 only when the request has bit 0 and not bit 0x20.
- The still's JPEG (`FUN_6f089cd2`): mode 1, or 0 in one case (words +0x9D4 = 2 and +0x9D8 above 1 of the shot state), through the
  retry loop 0x6ED3657E. The smaller pictures: 4 (`FUN_6f08b017`), and 3 or 4 (`FUN_6f08ed28`).
- Smaller JPEG sizes (`FUN_6f089f65`): a develop in mode 4 to 0xAC02E9A0, then an encode in mode 21. (Corrected Dec 23: this was noted as the art
  filters' route. The buffer is too small for a full picture.)
- Art filters that go by way of memory: `FUN_6f084943` runs the filter's recipe, `FUN_6f084a46` encodes the result in mode 21. That is the route the
  E-P2's grain texture uses ("Grain", below).
- The still's IMG_CTRL is on the task's stack; the E-P2's is at a fixed address, which its grain code looks for.
- RAW Data Edit: not traced.

So the two builders cover live view and stills, as on the E-P2.

### Grain: Grainy Film's parts are the E-P2's (static, Dec 23, 2026)

Grainy Film is the rough monochrome filter (the E-P2's firmware calls it `ROUGH_MONOCHROME`). The filter itself cannot serve a colour look: it is
monochrome, with a hard curve and no noise filter. Its parts can, as on the E-P2 ([ep2-port](../../ep2-port.md), "Grainy Film"). Camera test 9 ([08](08-grain-room-test.md)) saw the passes, buffers and
weights below in a Grainy Film shot; since test 10 the texture is mixed into colour photos, and since test 11 it is in the flashed looks ([10](10-grain-looks-test.md)).

- **The texture is the E-P2's, byte for byte:** block 2 of the image (`02.OE-0106`, at 0x3E0), 1536 x 1536 values of 0 to 63. By the block's header it
  is at flash 0x432E0400. The firmware reads it as resource 10 (`FUN_6f085ba3`).
- **The recipe is the E-P2's** (`FUN_6f085a48`, filter code 0x68 at +0x8F63 of the shot state): tile the texture over the frame (`FUN_6f085c0b`), develop
  to memory (mode 4), picture + texture at weights 0x100 and 0x100 (mode 24, 0x6F07F4C2), then the curve (`FUN_6f08a777`, mode 23). The curve
  (0x6EE79F86) and the straight line (0x6EE81166) have the E-P2's values, and `img_block_convert` picks between them in the same way.

What `filmlook/grain.c` cannot take over as it is:

| | E-P2 | XZ-1 |
|---|---|---|
| Full picture | 4032 x 3024 | 3648 x 2736 (0x1309800 bytes) |
| JPEG heap | 16 blocks of 0x278C00 from 0xAA53BAE0; picture and strip take 10 | 16 blocks of 0x3310C0 from 0xA8D1DD00; they take **7** (6 hold the picture but leave 16 rows) |
| Heap: find, free, marks, semaphore id | | 0x6ED4EA69, 0x6ED4D5D7, 0x60874E24, s16 at 0x6ECF7ABC |
| Raw frames | 8 of 0x134B380 from 0xA0AE1EE0 | 8 of 0xF7F800 from 0xA1121D00 |
| Raw frame marks and count | 0x603F7960; 0x603F7968 counts the **taken** ones | 0x60874608; 0x60874610 counts the **free** ones (starts at 8, as the other classes' counts start full) |
| Stills IMG_CTRL | fixed address | on the task's stack: tell it by mode (0 or 1) and full size, for `FUN_6f089cd2` makes a small picture in these modes too |

- **A second pool the E-P2's notes do not have:** `FUN_6ed4d61f(size, from the end)` and `FUN_6ed4d762(address)` hand out 0x100 blocks of 0x3DFE0 bytes from
  0xA4F1FD00, which are raw frames 5 to 8 (semaphore id at 0x6ECF7AE6). It marks those frames taken itself, and the filters' pictures go there. It could replace the E-P2's borrowed
  frames for RAW + JPEG, but not blindly: it waits for ever when full, and reports error 0x1230000A when one of the four frames is in use.
- **The mix's request** (as the recipe fills it): +0 picture, +4 texture, +8 output, +0xC cancel word, +0x10 flags, +0x16 width, +0x18 height, +0x1E and +0x20 weights,
  +0x22 0x10, +0x23 0. The weights go to IMG_PARAM +0x5A and +0x5C (the E-P2's +0x54 and +0x56).
- **Above ISO 800** (+0x72 of the request over 0x800) the camera runs one more pass first and develops from other buffers. Not followed for grain.
- The noise filter stage is there too (`nr_build`), whatever the menu offers, so the E-P2's fallback is possible.

**In RAM, and safe to patch at our start:** the reset code copies 0x6EC90000 to 0x6EF047A0 before anything else runs, `USTART1` 0x6F03B000 to
0x6F4B5E0C before our hook. All hook points are inside. No branch lands in the bytes a hook replaces, and no block holds a pointer to them.

**Instruction forms:** `cameras/xz1/arch/insn-forms.tsv`, from 1.54 million instructions. The builds now check XZ-1 plugins and the loader against it.

## Phase 0 steps

1. *(Done.)* Import block 0 into Ghidra at 0x6EC81420 (seeds with `tools/seeds.py`, `NoReturnOff.java` as pre-script); project under `research/xz1/ghidra/`.
2. *(Done, static.)* Read the card updater (find `[firmup]`, `E071????BIN`): is the image signed or only checksummed? Does a file named `E0719999.BIN` get taken?
3. *(Done, static.)* Find the debug print, the whole-file read and write calls and a free RAM area, as in [06-port-notes.md](../ep2/06-port-notes.md).
4. *(Done.)* Recovery path: the update check runs before the normal start (above), and the stock image reflashes on the camera (test 1). Open: which key-table index OK is (the table lookup above is not decoded). Back up the camera's own state first (see `firmware/ep2-1.3/backup/`).
5. *(Done, test 2.)* Patch loader and test payload that writes `FILMFX.LOG` to the card. Stop here if the updater refuses a patched image.

Step 5 passed, so Phase 1 follows the E-P2, after the RAM canary check.

## Open

- The `sign:` string at 0x6EE89674. (The update key is OK, camera-tested Dec 17.)

- Whether the XZ-1 can be recovered if a flash fails.
- Sensor and raw format (10 MP CCD, TruePic V). The colour-matrix and tone-curve hook points are found (above).
