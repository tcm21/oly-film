# Port notes (static analysis, Dec 12)

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

The working copy is `fovea/` in the project, branch `ep2-port`, based on fovea commit `2d9d3b8`. The E-P2 files were drafts at first, named so fovea's tools would skip them. Since Dec 12 they are the real target `ep2` (see [Next steps](05-next-steps.md) 2). Nothing is copied from `epl3/`: an address that hasn't been found stays TODO, never a guess.

- **Firmware functions:**
  - `OlyTaskSleep` 0x6F190511 and `OlyTaskSelfEnd` 0x6F19052D
  - `dbg_puts_hex` 0x6F1BBF74
  - interrupt mask 0x6F19092F and restore 0x6F190950, and `dcache_purge_all` 0x6F2A3E45. The E-P2 has no `_irqsafe` wrapper, so the loader calls the three itself.
- **Tasks:** stock tasks come from a static table (0x6F1A9110, 0x1C bytes per entry) and are started by ID with `FUN_6f190435`. `OlyTaskCreate` at 0x6F19056E is an unused wrapper of the kernel's `acre_tsk` (0x6F1A204E). It builds a uITRON create packet: D0 attributes (2 = start at once), D1 extended info, A0 entry, A1 stack base, (4,sp) priority, (8,sp) stack size. It takes no name, and the argument order differs from the E-PL3's.
- **Files:** there is no file-server RPC. `FUN_6f1ecd7f` reads a whole file from the card root in one call, using 8.3 names. `FUN_6f22c785` writes a whole file. The card-mounted flag is the u16 at 0x60415CF8. The normal-boot mount site wasn't found and isn't needed.
- **Stub area:** 0x6F542ACE, the `tft` command handler of the serial debug shell, 1,564 bytes; the loader uses 347. Only the debug shell reaches it.
- **Card updates:** the loader never runs during a card update, because USTART1 isn't started while flash is written. USB/PC updates are not covered (see the flashing rules in [Next steps](05-next-steps.md)).
- `tools/funcmatch.py` searches the E-P2 for E-PL3 functions by masked byte patterns. It only finds small, unchanged functions; most code changed between the two builds.
