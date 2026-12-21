/* E-P2 v1.3 boot loader of the flashed plugin. The pinned bytes of flash.toml are this file
   assembled; they ran on the camera. Derived from fovea epl3/loader/loader.S.

   The payload (FILMFX.BIN format) is part of the firmware image, at its run address in the gap
   0x6F4EF77C-0x6F533000 that the boot does not copy to RAM.

   .hook replaces `call 0x6f55f2f1,[],0` at 0x6F1BB417 in USTART1 (FUN_6f1bb2a5, task 90). The
   replaced function is `mov 0x38ff,d0; retf`; USTART1 overwrites D0 at once and reloads A0 before
   using it, and the next call (start task by ID, FUN_6f190435) takes only D0.
   The site must come after USTART1's two FUN_6f1bf219 calls, which copy 0x6F371000-0x6F4EF77C and
   0x6F533000-0x6F6043C0 (this stub's section) from flash to RAM. The first hook, at 0x6F1BB279 in usr1,
   ran before USTART1 existed, so it called into RAM that did not yet hold the stub: the camera did not
   boot (first camera test, Dec 12). USTART1 is started only on a normal boot, or by the card updater
   when it finds no file; never while flash is written.
   oly_spawn (.text, over the `tft` handler of the serial debug shell at 0x6F542ACE) copies the
   payload to RAM with the boot's own section copy (flash_copy, FUN_6f1bf219: D0 length, D1 0x103,
   A0 destination uncached, A1 flash source; CALL [d2,a2],0x4c, as USTART1's two calls), creates the
   loader task and returns; USTART1 continues as stock.

   The task waits without a limit until the SD card is mounted (fat_mounted[0] = 1) and lets the
   camera's own start-up card access go first (SETTLE). For development, a C:\FILMDEV.BIN then
   replaces the flashed copy, loaded in one call to the card updater's whole-file load
   (FUN_6f1ecd7f, card root, 8.3 name); any load error leaves the flashed copy. The task checks the
   image and calls its entry with D0 = load base, D1 = image size. The loader never sends a mount
   command itself.
   Status printed via dbg_puts_hex: 0 payload returned, 2 bad image.

   Register convention (Panasonic ABI as observed): D0/D1 and A0/A1 are scratch, D2/D3/A2/A3 are
   preserved by every callee (the CALL register list is the callee's save list). The register list
   and frame size of each CALL are those of the firmware's own call sites of that function:
   fat_load_file [d2,a2,a3],0x58 (4 sites), OlyTaskSleep [d2],8 (116), OlyTaskSelfEnd [],8 (26),
   dbg_puts_hex [d2,a2],0x18 (1,561), irq_mask/irq_restore [],0 (373/384), dcache_purge_all [d2],8
   (1). OlyTaskCreate has no caller in the firmware; [],0x1c is its RET. A CALL stores the return
   address at the caller's (0,sp), so stack arguments start at (4,sp) and (0,sp) holds no local.
   Firmware addresses are linker symbols (loader.ld). */
	.equ MOUNTED, 0x60415cf8	/* fat_mounted: u16[2], [0] = SD card, 1 = FAT mounted */
	.equ LOAD,    0x6f4f0000	/* payload RAM candidate (docs/ep2-port.md, "payload RAM"), not proven */
	.equ LOAD_UC, 0xaf4f0000	/* uncached alias: stock callers of fat_load_file read uncached */
	.equ MAXSZ,   0x0003e000	/* LOAD..STK; a multiple of 512, so whole-sector reads stay inside */
	.equ STK,     0x6f52e000	/* loader task stack, low end (acre_tsk stk) */
	.equ STKSZ,   0x4000		/* top 0x6F532000, 4 KiB below the gap's end 0x6F533000 */
	.equ MAGIC,   0x324c4e46	/* "FNL2" */
	.equ MODEL0,  0x32502d45	/* "E-P2": header model, target model zero-padded to 8 */
	.equ MODEL1,  0x00000000
	.equ HDR,     0x1c		/* header size */
	.equ PRIO,    11		/* 69 of the 105 static tasks run at 11; valid 1..16 */
	.equ TICKS,   100		/* OlyTaskSleep ticks between tries */
	.equ SETTLE,  500		/* ticks after the mount before the first directory search */
	.equ REQ,     0x10		/* fat_load_file request on the task stack */
	.equ REQSZ,   0x2c		/* highest field: +0x28 u32 (best hex value, set by the callee) */
	.equ FRAME,   0x40		/* REQ + REQSZ rounded up */

	.equ FLASHSRC, 0x803cec00	/* 0x8024FC00 + (LOAD - 0x6F371000) */

	.section .hook,"ax"
	call oly_spawn,[d2,d3,a2,a3],0x20

	.text
oly_spawn:			/* entered by the hook: no prologue */
	mov MAXSZ,d0
	mov 0x103,d1
	mov LOAD_UC,a0
	mov FLASHSRC,a1
	call flash_copy,[d2,a2],0x4c
	mov PRIO,d0
	movhu d0,(4,sp)		/* OlyTaskCreate stack args: (4) priority u16, (8) stack size */
	mov STKSZ,d0
	mov d0,(8,sp)
	mov 2,d0		/* D0 mode: 2 = create and start */
	clr d1			/* D1 exinf */
	mov oly_task,a0	/* A0 entry */
	mov STK,a1		/* A1 stack base; not 0, so the kernel heap is not used */
	call OlyTaskCreate,[],0x1c	/* D0 = task id > 0, or < 0 (E_xxx) */
	clr d0			/* what the replaced call returned */
	ret [d2,d3,a2,a3],0x20

oly_task:			/* started by the kernel: explicit prologue */
	movm [d2,d3,a2,a3],(sp)
	add -FRAME,sp
1:	mov MOUNTED,a0		/* wait for the SD card to be mounted */
	movhu (a0),d0
	cmp 0,d0
	bne 2f
	mov TICKS,d0
	call OlyTaskSleep,[d2],8
	bra 1b
2:	mov SETTLE,d0
	call OlyTaskSleep,[d2],8
	mov sp,a2			/* A2 = request, zeroed: drive 0 = SD, dir NULL = card root */
	add REQ,a2
	mov a2,a0
	clr d0
	mov REQSZ/4,d1
3:	mov d0,(a0)
	inc4 a0
	add -1,d1
	bne 3b
	mov fname,d0
	mov d0,(8,a2)			/* +8 11-char 8.3 name */
	mov LOAD_UC,d0
	mov d0,(0xc,a2)			/* +0xC buffer */
	mov MAXSZ,d0
	mov d0,(0x10,a2)		/* +0x10 max size */
	mov a2,a0
	call fat_load_file,[d2,a2,a3],0x58	/* D0 = 0 loaded, else 0xE0C / FILECLBK status */
	cmp 0,d0
	beq 4f
	mov MAXSZ,d3		/* no override file: the flash copy */
	bra loaded
4:	mov (0x20,a2),d3		/* D3 = file size = bytes read */
loaded:
	mov 1,d0			/* purge the D-cache as the firmware does (0x6F59D099) */
	call irq_mask,[],0
	mov d0,d2			/* D2 = previous PSW */
	call dcache_purge_all,[d2],8
	mov d2,d0
	call irq_restore,[],0
	mov LOAD,a0			/* check the header through the cached alias */
	mov (a0),d0
	cmp MAGIC,d0
	bne bad
	mov (0x14,a0),d0
	cmp MODEL0,d0
	bne bad
	mov (0x18,a0),d0
	cmp MODEL1,d0
	bne bad
	mov (4,a0),d0
	cmp LOAD,d0
	bne bad
	mov (8,a0),d1			/* D1 = image size */
	cmp d3,d1
	bhi bad				/* size > bytes read */
	cmp HDR,d1
	bcs bad				/* size < header */
	btst 3,d1
	bne bad				/* size not a multiple of 4 */
	mov (0xc,a0),d0
	cmp d1,d0
	bcc bad				/* entry offset >= size */
	cmp HDR,d0
	bcs bad				/* entry offset in the header */
	mov LOAD+HDR,a1			/* sum32 of words [HDR, size) == hdr[4] */
	mov LOAD,d0
	add d1,d0
	mov d0,a3
	clr d0
5:	cmp a3,a1
	bcc 6f
	mov (a1),d1
	add d1,d0
	inc4 a1
	bra 5b
6:	mov (0x10,a0),d1
	cmp d1,d0
	bne bad
	mov (8,a0),d1			/* D1 = image size */
	mov (0xc,a0),d0
	add d0,a0			/* A0 = entry */
	mov LOAD,d0			/* D0 = load base */
	calls (a0)
	clr d0
	bra done
bad:	mov 2,d0
done:	mov msg,a0
	call dbg_puts_hex,[d2,a2],0x18
	call OlyTaskSelfEnd,[],8	/* ext_tsk for any task but id 1: the task becomes dormant */
7:	mov 1000,d0
	call OlyTaskSleep,[d2],8
	bra 7b
fname:	.ascii "FILMDEV BIN"	/* 8.3 directory form */
	.byte 0
msg:	.asciz "[olyfw] status"
