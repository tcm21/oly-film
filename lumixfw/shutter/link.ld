/* Where the code for MIN. SHTR SPEED sits (docs/notes/gf1/20-min-shutter.md): blank flash, past the looks (lumixfw/card/link.ld). */
ENTRY(open)
p_4003e1e7 = 0x4003e1e7;
p_4003eeae = 0x4003eeae;
p_4007db9e = 0x4007db9e;
p_40085e31 = 0x40085e31;
SECTIONS
{
	.hook_grey_on 0x40039463 : { *(.hook_grey_on) }
	.hook_grey_off 0x40039479 : { *(.hook_grey_off) }
	.hook_text 0x4007DB98 : { *(.hook_text) }
	.hook_open 0x40368CD4 : { *(.hook_open) }
	.hook_store 0x40368F08 : { *(.hook_store) }
	.hook_options 0x40375A00 : { *(.hook_options) }
	.hook_show 0x403780BC : { *(.hook_show) }
	.hook_state 0x404D26CA : { *(.hook_state) }
	.text 0x4050F000 : { *(.text) }
	.hook_meter 0x7BC58ED0 : { *(.hook_meter) }
	ASSERT(SIZEOF(.text) <= 0x1000, "runs past the blank flash")
	/DISCARD/ : { *(.data .bss .comment .note*) }
}
