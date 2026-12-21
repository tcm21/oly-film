/* Simulator layout for the E-P2 loader stub test: the pinned hook and stub bytes at their run
   addresses, the harness above the loader stack. The .fw.<name> jumps to the mocks are placed by
   tests/test_flashboot.py with --section-start at the addresses of loader/loader.ld. */
ENTRY(_sim_start)

_usr1_tail = 0x6f1bb417;

SECTIONS
{
	.hook 0x6f1bb417 : { KEEP(*(.hook)) }
	.stub 0x6f542ace : { KEEP(*(.stub)) }
	.text 0x6f600000 : {
		*(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.bss .bss.* COMMON)
	}
	/* written by the test payload at fixed addresses (payload.S) */
	.results 0x6f6f0000 : { KEEP(*(.results)) }
}
