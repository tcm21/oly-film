/* XZ-1 FILMFX.BIN payload. The loader copies it from the firmware image to 0x6F4C0000; the first 0x1C
   bytes are the FNL2 header added by olyfw/plugin.py, so the code starts at 0x6F4C001C. Everything
   including .bss must stay below the loader task's stack at 0x6F4FE000. ORIGIN and LENGTH follow load
   and max_size in target.toml (olyfw/plugin.py checks the result against them). */
ENTRY(_start)

MEMORY
{
	payload (rwx) : ORIGIN = 0x6F4C001C, LENGTH = 0x3E000 - 0x1C
}

SECTIONS
{
	.text : { KEEP(*(.text.start)) *(.text .text.*) } >payload
	.rodata : { *(.rodata .rodata.*) } >payload
	/* Option descriptors of sdk/include/cfg.h, iterated as one array. */
	.oly_cfg : ALIGN(4) {
		_oly_cfg_start = .;
		KEEP(*(.oly_cfg))
		_oly_cfg_end = .;
	} >payload
	.data : { *(.data .data.*) . = ALIGN(4); } >payload
	.bss (NOLOAD) : ALIGN(4) {
		_oly_bss_start = .;	/* C: oly_bss_start (C symbols get a leading underscore) */
		*(.bss .bss.* COMMON)
		. = ALIGN(4);
		_oly_bss_end = .;
	} >payload
	/DISCARD/ : { *(.comment) *(.note .note.*) *(.eh_frame .eh_frame_hdr) }
}
