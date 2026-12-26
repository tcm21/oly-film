/* Where the code for ISO LIMIT SET at OFF sits (docs/notes/gf1/20-min-shutter.md): blank flash, past MIN. SHTR SPEED (lumixfw/shutter/link.ld). */
ENTRY(limit)
SECTIONS
{
	.text 0x4050FF00 : { *(.text) }
	.hook_1 0x7BC58F5D : { *(.hook_1) }
	.hook_2 0x7BC58F89 : { *(.hook_2) }
	.hook_3 0x7BC5900F : { *(.hook_3) }
	ASSERT(SIZEOF(.text) <= 0x100, "runs past the blank flash")
	/DISCARD/ : { *(.data .bss .comment .note*) }
}
