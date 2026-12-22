# Findings: firmware image, container and CPU

- **Firmware image obtained:** `OLY_E_070_1302_0000_0000.BIN` from the [unofficial Olympus/OM System firmware download page](https://ofu.infinityfreeapp.com/), which fetches the latest version of each camera's firmware from Olympus's servers. It is in the project folder.
  - Size 24,576,064 bytes; sha256 `c2b0adb18a84a8e45d1c8b646d1b59b0a59479bd6202477a89ab7effc6c51df7`. The site publishes no hash to compare against.
  - Header version `0x1302` = body 1.3, the same as the camera here. **E-P2 model code is `070`** (header model signature `07 00`).
- **fovea's container format fits.** Walking the file with the block layout and checksum from fovea's `py/fovea/firmware.py`, all five blocks pass, end to end with no leftover bytes:

| Block | Type | Flags | Load address | Size | Contents |
|---|---|---|---|---|---|
| 0 | OE (main) | 0x0100 | 0x40060000 | 0x51ffc0 (5.1 MB) | main code, scrambled |
| 1 | OE (main) | 0x0101 | 0x40760000 | 0xdfffc0 (14 MB) | language data |
| 2 | OE (main) | 0x0106 | 0x41560000 | 0x25ffc0 (2.4 MB) | unknown (`b106`) |
| 3 | OE (main) | 0x0102 | 0x40580000 | 0x1dffc0 (1.9 MB) | images |
| 4 | OM (IBIS) | 0x0100 | 0x00000000 | 0x10000 (64 KB) | stabiliser firmware |

- **Identity confirmed:** the main code contains `E-P2`, `OLYMPUS IMAGING CORP.`, `Copyright (c) 2004-2005 OLYMPUS IMAGING CO.,LTD.` and a uITRON error table (the same RTOS family as the later bodies).
- **SD-card update looks supported:** the main code contains `DCOLYMP`, the filename pattern `E070????BIN` and the debug message `[firmup]...Binary file Hakken` ("found"). A patched image would go in `DCOLYMP/E0709999.BIN`. Confirmed on the camera on Dec 12 (see the [card flash procedure](../common/03-card-flash-procedure.md)).
- **CPU is MN10300 (step 3, Dec 12).** Checked statistically with `tools/archcheck.py` on the unscrambled block 0 (`unpacked/00.OE-0100.bin`), then confirmed in Ghidra (below).
  - **Calls match returns.** In MN10300 the CALL instruction carries the saved-register list and frame size, and the callee's RET must repeat them. Of 49,173 `call (d32,PC)` candidates landing in the block, 99.2% reach a `ret`/`retf` with the same registers and frame within 16 KB; random targets manage 34%. For `call (d16,PC)` it is 92.2% against 33%.
  - **Returns look real.** 21,192 `ret` opcodes, 89.9% with a valid register byte (random data: 12.5%). The commonest forms (`ret [],4`, `ret [d2],8`, `ret [a2],8`, `ret [d2,a2],12`) are typical compiler output.
  - **Not ARM, Thumb or SH:** ARM BL words and Thumb push/pop are about 10 times rarer than in random data.
  - **Reset code at the block start:** `and 0xf0ff,psw` (interrupts off), `nop; nop`, then `mov imm32,a0` / `mov imm32,a1` / `calls` triples with RAM addresses near 0x60000000, which looks like .data copy and .bss setup.
- **Real run address of block 0 is 0x6F181420**, not the header's 0x40060000. `tools/basefind.py` matches 2,643 of the 3,570 strings in the block to `mov imm32,An` pointers at exactly that base. It has the same `+0x1420` shape as the E-PL3's `0x6E601420` in fovea's `target.toml`, another sign the two firmwares are built the same way.
- **Ghidra confirms it (Dec 12).** This is the first project, with the old module; to read decompiled code use the new one ("A better Ghidra module" below). Ghidra 12.2 on Temurin JDK 25, with the [txt231/GhidraMn10300](https://github.com/txt231/GhidraMn10300) processor module (SLEIGH only, compiled from source; language `mn10300:LE:32:default`). fovea's own `ghidra-mn103` module is not public.
  - Project: `ghidra/project/ep2_v13.gpr`, block 0 imported at 0x6F181420. Seeded from `ghidra/seeds.txt` (`tools/seeds.py`: the reset entry and all ret-matched call targets), then auto-analysis.
  - Result: 14,955 functions, 866,551 instructions, 42.2% of the block disassembled as code, only 93 error bookmarks.
  - Imports must run `ghidra/scripts/NoReturnOff.java` as a pre-script. With this module, Ghidra's "Non-Returning Functions - Discovered" analyzer wrongly marks the debug print as never returning and drops the code after every call to it.
  - The disassembly reads like compiled code, and the base checks out: string pointers land exactly on the `[firmup]` messages.
  - **Card updater is in 0x6F1ECA8D–0x6F1EDA..** (`FUN_6f1eca8d`, `FUN_6f1ed2a2`, `FUN_6f1ed9ba`), next to the `E070` string at 0x6F302C84. Each message goes into A0 and then to a debug print at `0x6F1BBEFC`, the same pattern fovea documents for the E-PL3's `dbg_puts`.
  - Headless runs started from the Claude app need `APPDATA`/`LOCALAPPDATA` pointed at `ghidra/appdata/`, because the app's redirected `%APPDATA%` breaks Ghidra's OSGi script cache. Opening Ghidra normally (`ghidraRun.bat`) is not affected.
- **Instruction forms (Dec 22).** Ghidra and objdump (base MN10300) agree on all but 8 of 751,299 instructions in the functions: 215 forms (`cameras/ep2/arch/insn-forms.tsv`, made with `research/ep2/ghidra/scripts/InsnStarts.java` and `olyfw/isa.py`). The film-look plugin has no foreign instruction, and only two forms Olympus never uses, `mov (d32,An),An` and `mov An,(d32,An)`; both ran on the camera (the Fn panel, test 78). Both loaders use Olympus's forms only.
- **Alignment (Dec 22).** Olympus's code avoids misaligned word and halfword accesses: `olyfw/align.py` finds 29 in 183,344, all but 2 in two short runs around 0x6F5BCC15 and 0x6F5BD7B5 that look like data. That is after leaving out 52 KB (25,110 "instructions") where Ghidra took data for code, recognised by reads and writes at addresses below 0x8000. Whether the E-P2 traps on one is not tested; [olympus-firmware-notes](https://github.com/nsud-dev/olympus-firmware-notes) reports it for later bodies. Our plugins and both loaders have none that the check can see. One form in `insn-forms.tsv`, `movbu (#),dn /3`, comes only from that data, so the table does not prove it.
- **A better Ghidra module (tried Dec 22): use it for reading decompiled code.** [nsud-dev/ghidra-mn103](https://github.com/nsud-dev/ghidra-mn103) (GPL-3, commit `9e30567`; used as a tool, nothing copied here), in its own project `research/ep2/ghidra-mn103/project/ep2_mn103.gpr`. `ep2_v13` and the Ghidra install are untouched. `tools/ghm.sh` imports it (about 2 minutes), runs scripts and opens it (`gui`).
  - Of 617 sampled functions, 595 decompile with no unexplained registers or stack slots, against 340 with the txt231 module. Arguments and stack locals show, pointers first (A0, A1, D0, D1).
  - No function is called with two different register lists or frame sizes.
  - **The txt231 module decompiles `exth` and `extb` wrongly** (read in its `mn103.sinc`): `exth` gives 0 for any value that is not negative, and `extb` does not change its register. So its C can drop code and show signed bytes as unsigned. Its disassembly is not affected. Notes read from its C, not from the instructions, may be wrong where a signed byte or halfword is used: check them again in the new project before relying on one.
  - **Rechecked (Dec 22):** of 248 E-P2 functions the notes and code comments cite, 66 use `exth` or `extb`; what is said about them was compared with the new C and, where it mattered, the instructions. Corrected in [ep2-port](../../ep2-port.md): when live view uses mode 9, the high-ISO step of the tone curve, `img_exec`'s second path, when the JPEG encoder is programmed, three functions that are not card mounts, a noise filter table's address, the colour matrix being signed, and Grainy Film, which does add a grain texture. The last was missed calls, not `exth`. The other 182 functions were not reread.
  - Found before that: `FUN_6f1ff366` is a 3x3 multiply (it looked like a clear), and the matrix normaliser `FUN_6f1ff5c5` also makes the middle row's m3 and m5 even when their sum is odd ([ep2-port](../../ep2-port.md)).
  - **Open:** the plugin (`fl_compose`) and `looklab/camera.py` keep m1 and m7 even but not m4. With the usual camera matrix, 10 of the 26 looks have an odd m4, which the stock firmware never sends. What the hardware does with it is not known; if it drops the last bit, green in that row is 1/128 low. The Dec 15 photos show no sign of that: a dropped bit would move green by about half a level (of 255), and the shots with an odd m4 (Gold 200, Cinestill, Aerochrome; 8) are no further off than those with an even one (9). Too small to rule out, and too small to matter: no change planned. The normaliser's rounding was read again in the instructions (0x6F1FF5E5 to 0x6F1FF60F).
- **Block 2 (`b106`) is not MN10300 code** (no return opcodes at all). It starts with a small header (`0x240000`, `0x41560400`: size and flash address) and holds one thing: the 1536 x 1536 grain texture Grainy Film adds (found Dec 22, `tools/grainblock.py`, [ep2-port](../../ep2-port.md)).
- **Reference E-PL3 v1.6 image obtained (Dec 12):** `OLY_E_086_1600_0000_0000.BIN`, in the project folder.
  - Size 46,596,160 bytes; sha256 `89b70dd65c6739de1cd762777205953ee15864df73369b84815df7ed8a0eb4b1`, **identical to the hash fovea pins** in `sdk/arch/epl3/target.toml` `[stock]`, so this is exactly the image fovea's E-PL3 addresses refer to.
  - All five blocks pass the checksum. Unpacked (unscrambled) into `unpacked_epl3/` with `tools/unpack_all.py`:

| Block | Flags | Header load | Size | E-P2 counterpart |
|---|---|---|---|---|
| 0 | 0x0100 | 0x402C0000 | 0xd7ffc0 (13.5 MB) | main code (E-P2: 5.1 MB) |
| 1 | 0x0101 | 0x42700000 | 0x15fffc0 (22 MB) | language data |
| 2 | 0x0106 | 0x43D00000 | 0x25ffc0 (2.4 MB) | `b106`, same size as the E-P2's |
| 3 | 0x0104 | 0x43F60000 | 0x67ffc0 (6.5 MB) | flags differ (E-P2 block 3 is 0x0102, images) |
| 4 (OM) | 0x0100 | 0 | 64 KB | stabiliser firmware |

  - **Base and unscramble check out:** at run base 0x6E601420, the stock bytes at both of fovea's loader patch sites (0x6E70A0AB, 7 bytes; 0x6E7BA37B, 340 bytes) match `loader/patch.toml`'s `original_sha256`.
  - The E-PL3 main code has the same updater strings as the E-P2: `DCOLYMP` (0x6E93A239), `E086????BIN` (0x6E939F88), `[firmup]` (0x6E93A120), `Hakken`. That makes it a direct reference for step 4: fovea's E-PL3 card-flash path is known to work, so its updater can be compared function by function with the E-P2's around 0x6F1ED2A2.
