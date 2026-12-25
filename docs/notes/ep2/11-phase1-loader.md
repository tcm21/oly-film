# Phase 1: Loader port (the hard part)

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

1. Create `sdk/arch/ep2/` by copying `sdk/arch/epl3/` as a template. *(Done Dec 12, as drafts with only E-P2 values instead of a copy, because the E-PL3 files hold E-PL3 addresses. Renamed to real target files Dec 12, [Next steps](05-next-steps.md) 2.)*
2. Read `sdk/README.md` and `sdk/docs/` to learn what each loader hook does: where it runs at boot, how it opens `FOVEA.BIN`, and which firmware functions it calls (file I/O, memory allocation, task creation). *(Done.)*
3. Find those same functions in the E-P2 image. Match on strings such as file names, error messages and log text, and diff against the E-PL3 image with Diaphora or BinDiff. *(Done for the loader; see [Port notes](06-port-notes.md).)*
4. Build the E-P2 address table and link script, then write the patch set (the equivalent of `epl3/fovea-loader`). *(Done: `loader/patch.toml`, fovea patch `ep2/fovea-loader`, hook 0x6F1BB417.)*
5. Run the loader in the repo's GDB simulator before touching hardware. *(Done: 31 scenarios. The simulator doesn't model the staged code copy at boot; see [Camera tests](04-camera-tests.md).)*
6. Build a tiny test plugin that only writes a line to `FOVEA.LOG`. *(Done as a freestanding test payload, `testpayload/`; a real SDK plugin is [Next steps](05-next-steps.md) 4.)*
7. Flash a spare E-P2 with a fully charged battery, a plain SD card and the lens off. Confirm the log line appears, then confirm that deleting `FOVEA.BIN` gives you a stock camera again. *(Done Dec 12 on the only body: test 2 and 3 under [Camera tests](04-camera-tests.md).)*

**Decision point:** `FOVEA.LOG` gets written on real hardware. *(Dec 12: met.)*
