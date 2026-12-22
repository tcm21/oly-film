/* XZ-1 v1.5 boot loader of the flashed plugin: the E-P2 loader (../../ep2/loader/loader.S) with the XZ-1
   addresses of docs/notes/xz1/README.md. NOT TRIED ON THE CAMERA. The pinned bytes of flash.toml are this file
   assembled. Derived from fovea epl3/loader/loader.S (MIT, Josef Gajdusek; see NOTICE.md).

   The payload (FILMFX.BIN format) is part of the firmware image, at its run address in the gap
   0x6F4B5E0C-0x6F663000 (blank in the image) that the boot does not copy to RAM; load address
   0x6F4C0000 is a candidate that still needs the canary check on the camera.

   .hook replaces `call 0x6ed1a3cc,[],0` at 0x6ED05C28 in USTART1 (FUN_6ed05af0, task 88). The
   replaced function is `clr d0; retf`; USTART1 overwrites D0 at once (movhu, then the start-task call
   FUN_6ec90450 takes only D0).
   The site comes after USTART1's two FUN_6ec9d3ec calls, which copy 0x6F03B000-0x6F4B5E0C (this stub's
   section) from flash to RAM, and after the update check at 0x6ED05A01. On the E-P2 a hook before the
   copy did not boot (first camera test). USTART1 is started only on a normal boot.
   oly_spawn (.text, over the `tft` handler of the serial debug shell at 0x6F542ACE) copies the
   payload to RAM with the boot's own section copy (flash_copy, FUN_6ec9d3ec: D0 length, D1 0x103,
   A0 destination uncached, A1 flash source; CALL [d2,a2],0x4c, as USTART1's two calls), creates the
   loader task and returns; USTART1 continues as stock.

   The task waits without a limit until the SD card is mounted (fat_mounted[0] = 1) and lets the
   camera's own start-up card access go first (SETTLE). For development, a C:\FILMDEV.BIN then
   replaces the flashed copy, loaded in one call to the card updater's whole-file load
   (FUN_6ed340f8, card root, 8.3 name); any load error leaves the flashed copy. The task checks the
   image and calls its entry with D0 = load base, D1 = image size. The loader never sends a mount
   command itself.
   Status printed via dbg_puts_hex: 0 payload returned, 2 bad image.

   Register convention (Panasonic ABI as observed): D0/D1 and A0/A1 are scratch, D2/D3/A2/A3 are
   preserved by every callee (the CALL register list is the callee's save list). The register list
   and frame size of each CALL are those of the firmware's own call sites of that function:
   fat_load_file [d2,a2,a3],0x6c (5 sites; the E-P2's is 0x58), the others as on the E-P2: OlyTaskSleep [d2],8,
   OlyTaskSelfEnd [],8, dbg_puts_hex [d2,a2],0x18, irq_mask/irq_restore [],0, dcache_purge_all [d2],8.
   OlyTaskCreate [],0x1c is its RET (byte-identical to the E-P2's). A CALL stores the return
   address at the caller's (0,sp), so stack arguments start at (4,sp) and (0,sp) holds no local.
   Firmware addresses are linker symbols (loader.ld). */
	.equ MOUNTED, 0x608ab180	/* fat_mounted: u16[3], [0] = SD card, 1 = FAT mounted (set by the mount, FUN_6ed6e743) */
	.equ LOAD,    0x6f4c0000	/* payload RAM candidate (docs/notes/xz1/README.md), not proven */
	.equ LOAD_UC, 0xaf4c0000	/* uncached alias: stock callers of fat_load_file read uncached */
	.equ MAXSZ,   0x0003e000	/* LOAD..STK; a multiple of 512, so whole-sector reads stay inside */
	.equ STK,     0x6f4fe000	/* loader task stack, low end (acre_tsk stk) */
	.equ STKSZ,   0x4000		/* top 0x6F502000, inside the blank run that ends at 0x6F663000 */
	.equ MAGIC,   0x324c4e46	/* "FNL2" */
	.equ MODEL0,  0x312d5a58	/* "XZ-1": header model, target model zero-padded to 8 */
	.equ MODEL1,  0x00000000
	.equ HDR,     0x1c		/* header size */
	.equ PRIO,    11		/* 69 of the 105 static tasks run at 11; valid 1..16 */
	.equ TICKS,   100		/* OlyTaskSleep ticks between tries */
	.equ SETTLE,  500		/* ticks after the mount before the first directory search */
	.equ REQ,     0x10		/* fat_load_file request on the task stack */
	.equ REQSZ,   0x2c		/* zeroed part. The callee also writes +0x2C (u32), the last word of FRAME: keep FRAME >= REQ + 0x30 */
	.equ FRAME,   0x40		/* REQ + REQSZ rounded up */

	.equ FLASHSRC, 0x8089ec00	/* 0x80419C00 + (LOAD - 0x6F03B000) = 0x80060000 + 0x20 + (LOAD - 0x6EC81420) */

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
	call fat_load_file,[d2,a2,a3],0x6c	/* D0 = 0 loaded, else 0xE0C / FILECLBK status */
	cmp 0,d0
	beq 4f
	mov MAXSZ,d3		/* no override file: the flash copy */
	bra loaded
4:	mov (0x20,a2),d3		/* D3 = file size = bytes read */
loaded:
	mov 1,d0			/* purge the D-cache as the firmware does (the E-P2's 0x6F59D099) */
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
