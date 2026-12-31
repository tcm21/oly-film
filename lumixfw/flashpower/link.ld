/* Where the code for the flash power sits (docs/notes/gf1/22-flash-power.md): blank flash, past MIN. SHTR SPEED (lumixfw/shutter/link.ld). */
ENTRY(power)
p_4004bf11 = 0x4004bf11;
p_4004bf58 = 0x4004bf58;
p_4004c001 = 0x4004c001;
p_4004dc7e = 0x4004dc7e;
p_4007db9e = 0x4007db9e;
p_4007ddd2 = 0x4007ddd2;
p_40098941 = 0x40098941;
p_7bc4840b = 0x7bc4840b;
SECTIONS
{
	.hook_text 0x4007DB98 : { *(.hook_text) }
	.hook_name 0x4009893A : { *(.hook_name) }
	.hook_up 0x4036BAA0 : { *(.hook_up) }
	.hook_down 0x4036BAA8 : { *(.hook_down) }
	.text 0x4050F800 : { *(.text) }
	.hook_power 0x7BC93140 : { *(.hook_power) }
	ASSERT(SIZEOF(.text) <= 0x700, "runs into the code for ISO LIMIT SET")
	/DISCARD/ : { *(.data .bss .comment .note*) }
}
