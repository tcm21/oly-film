/* Links loader.S at its run addresses in main-code-01 of the XZ-1 v1.5. Evidence for each symbol is in
   docs/notes/xz1/README.md ("what the loader needs"). Comments stand above the symbols. NOT TRIED ON THE CAMERA. */

/* exact byte match of the E-P2 function (0x6F190511) */
OlyTaskSleep = 0x6ec9052c;
/* OlyTaskSleep + 0x1C as on the E-P2; CALLs [],8 */
OlyTaskSelfEnd = 0x6ec90548;
/* exact match of the E-P2's; the updater calls it with [d2,a2],0x18 */
dbg_puts_hex = 0x6ed06540;
/* exact matches of the E-P2's 0x6F19092F / 0x6F190950 */
irq_mask = 0x6ec909ff;
irq_restore = 0x6ec90a20;
/* exact match of the E-P2's 0x6F2A3E45; call irq_mask, dcache_purge_all, irq_restore */
dcache_purge_all = 0x6eca2de5;
/* exact match of the E-P2's OlyTaskCreate wrapper (0x6F19056E) of acre_tsk:
   D0 mode (2 = create+start), D1 exinf, A0 entry, A1 stack base, (4,SP) u16 priority, (8,SP) stack size;
   CALL [],0x1c */
OlyTaskCreate = 0x6ec906b6;
/* USTART1's own section copy (D0 length, D1 0x103, A0 uncached destination, A1 flash source) */
flash_copy = 0x6ec9d3ec;
/* the whole-file read of the card updater (4 call sites, all [d2,a2,a3],0x6c); request layout as on
   the E-P2 (+0 u16 drive, +4 dir or NULL = root, +8 8.3 name, +0xC buffer, +0x10 max, +0x20 out size) */
fat_load_file = 0x6ed340f8;

SECTIONS
{
	/* USTART1 (FUN_6ed05af0, task 88), after it has copied the stub's section to RAM and after the
	   update check at 0x6ED05A01: `call 0x6ed1a3cc,[],0` (dd a4 47 01 00 00 00; the target is
	   clr d0; retf, and D0 is overwritten right after). */
	.hook 0x6ed05c28 : { *(.hook) }
	/* `tft` handler of the serial debug shell, 1,750 bytes, reached only from the shell's command
	   tables (0x6EE429A4 / 0x6EE42BDC) */
	.text 0x6f0457bd : { *(.text) *(.data) *(.bss) }
}

ASSERT(SIZEOF(.hook) == 7, "the hook must replace exactly the 7-byte CALL")
ASSERT(SIZEOF(.text) <= 1750, "the stub must fit into the tft shell handler")
