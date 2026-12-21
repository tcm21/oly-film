/* Links loader.S at its run addresses in main-code-01 of the E-P2 v1.3. Evidence for each symbol
   is in docs/ep2-port.md. Comments stand above the symbols: tests/test_flashboot.py reads
   lines of the form `name = 0x...;`. */

/* exact byte match of the E-PL3 function; all 116 CALLs [d2],8 */
OlyTaskSleep = 0x6f190511;
/* OlyTaskSleep + 0x1C as on the E-PL3; CALLs [],8; ends usr1 */
OlyTaskSelfEnd = 0x6f19052d;
/* all 1,606 CALLs [d2,a2],0x18, msg in A0, value in D0 */
dbg_puts_hex = 0x6f1bbf74;
/* exact match of E-PL3 0x6E623B1F; the flash writer brackets with it */
irq_mask = 0x6f19092f;
/* paired with irq_mask (FUN_6f1eda13, the card flash writer) */
irq_restore = 0x6f190950;
/* exact match of E-PL3 0x6E634C41; the E-P2 has no _irqsafe wrapper:
   call irq_mask, dcache_purge_all, irq_restore (as at 0x6F59D099) */
dcache_purge_all = 0x6f2a3e45;

/* unused Oly wrapper of acre_tsk 0x6F1A204E. NOT the E-PL3 signature:
   D0 mode (2 = create+start), D1 exinf, A0 entry, A1 stack base
   (0 = kernel heap), (4,SP) u16 priority 1..16, (8,SP) stack size;
   CALL [],0x1c; returns id > 0 or negative E_xxx. No name. */
OlyTaskCreate = 0x6f19056e;

/* replaces rpc_fopen/fread/fclose (the E-P2 has no file-server RPC):
   finds and reads a whole file in one call; A0 = request (+0 u16
   drive, +4 dir or NULL = root, +8 8.3 name, +0xC buffer, +0x10 max,
   +0x20 out size); CALL [d2,a2,a3],0x58 (all 4 sites); D0 = 0 loaded */
fat_load_file = 0x6f1ecd7f;
/* fat_mounted (MOUNTED) is the u16 at 0x60415CF8, an .equ in loader.S as on the E-PL3. */

SECTIONS
{
	/* USTART1 (FUN_6f1bb2a5, task 90), after it has copied the stub's section to RAM:
	   `call 0x6f55f2f1,[],0` (dd da 3e 3a 00 00 00; the target is mov 0x38ff,d0; retf, and D0 is
	   overwritten right after). Not usr1's 0x6F1BB279: that runs before the copy (camera, Dec 12).
	   The spawn stub creates the loader task and returns; USTART1 continues as stock. */
	.hook 0x6f1bb417 : { *(.hook) }
	/* `tft` handler of the serial debug shell (USR> tft ...), 1,564 bytes, reached only from the
	   shell's command table (0x6F2BB5B0/0x6F2BB1F4); see docs/ep2-port.md, "stub area" */
	.text 0x6f542ace : { *(.text) *(.data) *(.bss) }
}

ASSERT(SIZEOF(.hook) == 7, "the hook must replace exactly the 7-byte CALL")
ASSERT(SIZEOF(.text) <= 1564, "the stub must fit into the tft shell handler")
