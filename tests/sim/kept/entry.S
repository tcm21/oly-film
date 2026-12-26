/* harness.c's entry, the camera's main code at its address (main.bin: cut out by the test) and its CALLs into it; camera_x is
   an address the test gives the linker. */
	.section .fw.main,"awx"
	.incbin	"main.bin"

	.text
	.global	_sim_start
_sim_start:
	mov	0x6f6fe000,a0
	mov	a0,sp
	add	-12,sp
	call	_harness_main,[],0
	mov	91,d1
	mov	1,d0
	syscall

	/* unsigned call_init(void): the settings at the start */
	.global	_call_init
_call_init:
	movm	[d2,d3,a2,a3],(sp)
	add	-12,sp
	call	camera_init,[],0x30
	add	12,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0

	/* unsigned call_run(const uint16_t *request): save, among others */
	.global	_call_run
_call_run:
	movm	[d2,d3,a2,a3],(sp)
	add	-12,sp
	mov	d0,a0
	call	camera_run,[],4
	add	12,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0

	/* the flash task's front: (A0 = from, A1 = to, D0 = size, D1 = mode) */
	.global	_stub_flash
_stub_flash:
	add	-20,sp
	mov	d0,(12,sp)
	mov	d1,(16,sp)
	mov	a0,d0
	mov	a1,d1
	call	_flash,[],0
	add	20,sp
	ret	[d2,a2],0x4c
