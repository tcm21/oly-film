/* Where the GF1's card code sits (docs/notes/gf1/16-card-looks.md). lumixfw/card.py has the same addresses. */
ENTRY(_card_load)
_flashed = 0x404E8000;		/* the looks, blank flash */
_state = 0xBBD91300;		/* the padding after the block copied to RAM, 0x7BD91300, past the cache: two cores */
_room = 0xBBD91400;
_kept = 0x74003BA4;		/* free bytes of the camera's settings, up to 0x74003CAB */
p_4001d5e9 = 0x4001d5e9;
p_7bc4840b = 0x7bc4840b;
p_4008dada = 0x4008dada;
p_4007ddd2 = 0x4007ddd2;
p_40062cf3 = 0x40062cf3;
p_4004b152 = 0x4004b152;
p_4004b159 = 0x4004b159;
p_4004b15e = 0x4004b15e;
p_400019a1 = 0x400019a1;
p_4000224c = 0x4000224c;
p_400f1010 = 0x400f1010;
p_400f19a1 = 0x400f19a1;
p_40101c37 = 0x40101c37;
p_40102660 = 0x40102660;
p_7bc46f9e = 0x7bc46f9e;
p_7bc47033 = 0x7bc47033;
p_7bc4704f = 0x7bc4704f;
p_7bc7a042 = 0x7bc7a042;
p_7bc7c95b = 0x7bc7c95b;
p_7bc7c978 = 0x7bc7c978;
p_7bc8623f = 0x7bc8623f;
p_7bc86360 = 0x7bc86360;
p_7bca893a = 0x7bca893a;
p_7bd03cb0 = 0x7bd03cb0;
p_7bd03f9e = 0x7bd03f9e;
p_7bd04650 = 0x7bd04650;
p_7bd0587d = 0x7bd0587d;
SECTIONS
{
	.hook_load 0x4000199C : { *(.hook_load) }
	.hook_screen 0x40062CEC : { *(.hook_screen) }
	.hook_text 0x4007DB98 : { *(.hook_text) }
	.hook_dial_back 0x4036B338 : { *(.hook_dial_back) }
	.hook_dial_on 0x4036B340 : { *(.hook_dial_on) }
	.text 0x404E62E0 : { *(.text .text.*) *(.rodata .rodata.*) }
	.hook_exposure 0x7BC56DD7 : { *(.hook_exposure) }
	.hook_gains 0x7BC7A03D : { *(.hook_gains) }
	.hook_warmth 0x7BC7C954 : { *(.hook_warmth) }
	.hook_tables 0x7BC8623A : { *(.hook_tables) }
	.hook_levels 0x7BCA892E : { *(.hook_levels) }
	.none : { *(.data .data.* .bss .bss.* COMMON) }
	ASSERT(SIZEOF(.none) == 0, "no variables of its own")
	ASSERT(SIZEOF(.text) <= 0x1D20, "runs into the looks")
	/DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
