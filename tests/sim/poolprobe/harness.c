/* plugin/poolprobe in the GDB simulator, run by tests/test_poolprobe.py with the XZ-1's addresses: img_exec at its real
   address with its real relocate span, then a stand-in that takes some time and changes the marks, which must not show.
   Exit status 0, or the check's number. */
#include <stdbool.h>
#include <oly.h>

#include "poolprobe.h"

#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define FULL (2736u << 16 | 3648u)
#define SMALL (480u << 16 | 640u)

static uint8_t ctrl[0xA0] __attribute__((aligned(4))), param[0x70] __attribute__((aligned(4)));
static uint32_t runs, takes, image_param;
static const uint32_t rubbish[] = { 0, 0x5EED0A01, 0x9B600000, 0x6FFFFFFC, 0x12345678 };
static uint16_t status;

unsigned int harness_exec(void *c);
void sim_write(const void *buf, unsigned int len);

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void w8(uint32_t a, uint8_t v)
{
	*(volatile uint8_t *)a = v;
}

/* In place of the log's own (-Wl,--wrap): the line as the camera's sprintf would write it, to standard output. */
void __wrap_oly_log_rec(const char *fmt, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)
{
	uint32_t arg[4] = { a0, a1, a2, a3 };
	char out[192];
	unsigned int n = 0, k = 0;

	for (; *fmt; fmt++) {
		unsigned int width = 1, radix = 10, len = 0;
		char digits[12];
		uint32_t v;

		if (*fmt != '%') {
			out[n++] = *fmt;
			continue;
		}
		if (*++fmt == '0') {
			width = fmt[1] - '0';
			fmt += 2;
		}
		check((*fmt == 'x' || *fmt == 'u') && k < 4, 70);
		if (*fmt == 'x')
			radix = 16;
		v = arg[k++];
		do
			digits[len++] = "0123456789abcdef"[v % radix];
		while (v /= radix);
		while (len < width)
			digits[len++] = '0';
		while (len)
			out[n++] = digits[--len];
	}
	out[n++] = '\n';
	sim_write(out, n);
}

/* The camera's memory with nothing taken. */
static void at_rest(void)
{
	for (unsigned int i = 0; i < 16; i++)
		w8(PP_HEAP_USED + i, 0);
	for (unsigned int i = 0; i < 8; i++)
		w8(PP_FRAME_USED + i, 0);
	for (unsigned int i = 0; i < PP_POOL_BLOCKS; i++)
		w8(PP_POOL_USED + i, 0);
	w8(PP_FRAMES_FREE, 8);
	*(volatile uint16_t *)PP_POOL_FREE = PP_POOL_BLOCKS;
	w8(0x60874825, 0x43);
	w8(0x60874A07, 1);
	w8(0x60874A25, 3);
	w8(0x60874A55, 3);
	w8(0x60874A6D, 3);
	w8(0x60874AAC, 4);
	w8(0x60874B15, 3);
}

unsigned int stock_exec(const uint8_t *c)
{
	check(c == ctrl, 80);
	runs++;
	TIMER -= takes;		/* it counts down */
	w8(PP_HEAP_USED + 15, 1);
	return status;
}

static void run(uint8_t mode, uint32_t in_wh, uint32_t out_wh, int n)
{
	uint32_t *w = (uint32_t *)ctrl, before = runs;

	w[0] = 0xA1121D00;
	w[0x10 / 4] = 0xA4F1FD00;
	w[0x1C / 4] = 0xA8D28100;
	w[0x2C / 4] = 0x00500000;
	w[0x34 / 4] = 0x00800000;
	w[0x3C / 4] = image_param;
	w[0x48 / 4] = in_wh;
	w[0x68 / 4] = out_wh;
	ctrl[0x9B] = mode;
	check(harness_exec(ctrl) == status && runs == before + 1, n);
	w8(PP_HEAP_USED + 15, 0);
}

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;
	const struct pp_pass *p = pp_st.pass;

	for (int i = 0; i < oly_hook_img_exec.length; i++)
		check(entry[i] == oly_hook_img_exec.original[i], 79);
	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	image_param = (uint32_t)param;
	param[0x63] = 0x4A;
	*(uint16_t *)(param + 0x5A) = 0x100;
	*(uint16_t *)(param + 0x5C) = 0x80;
	at_rest();
	TIMER = 0x100;		/* wraps during the run */
	takes = 1000;

	/* live view alone: counted, not kept */
	for (int i = 0; i < 20; i++) {
		run(8, SMALL, SMALL, 1);
		run(23, SMALL, SMALL, 2);
	}
	check(pp_st.passes == 0 && pp_st.count[8] == 20 && pp_st.count[23] == 20 && !pp_st.busy && pp_quiet(), 3);

	/* a RAW + JPEG photo: the marks as they were before the pass */
	for (unsigned int i = 0; i < 9; i++)
		w8(PP_HEAP_USED + i, 1);
	w8(PP_HEAP_USED + 12, 1);
	w8(PP_FRAME_USED, 1);
	w8(PP_FRAME_USED + 5, 1);
	w8(PP_FRAMES_FREE, 6);
	run(1, FULL, FULL, 4);
	check(pp_st.passes == 1 && pp_st.busy && !pp_st.running && !pp_quiet(), 5);
	check(p[0].mode == 1 && p[0].us == 1000 && p[0].gap == 0 && p[0].code == 0x4A && !p[0].weights, 6);
	check(p[0].in == 0xA1121D00 && p[0].out == 0xA4F1FD00 && p[0].jpeg == 0xA8D28100 && p[0].budget == 0x500000, 7);
	check(p[0].mem.heap == 0x11FF && p[0].mem.frames == 0x21 && p[0].mem.frames_free == 6, 8);
	check(p[0].mem.pool_free == 0x100 && p[0].mem.pool_run == 0x100 && !p[0].mem.others, 9);

	/* a filter's mix, the pool in use in two places */
	at_rest();
	for (unsigned int i = 0; i < 79; i++)
		w8(PP_POOL_USED + i, 1);
	w8(PP_POOL_USED + 200, 1);
	*(volatile uint16_t *)PP_POOL_FREE = 176;
	w8(0x60874825, 0x42);
	w8(0x60874B15, 0);
	TIMER -= 500;
	takes = 2000;
	status = 0x2D70;
	run(24, FULL, FULL, 10);
	status = 0;
	check(p[1].us == 2000 && p[1].gap == 500 && p[1].weights == 0x01000080 && !p[1].code && p[1].status == 0x2D70, 11);
	check(p[1].mem.pool_free == 176 && p[1].mem.pool_run == 121 && p[1].mem.others == 0x41 && !p[1].mem.heap, 12);

	/* live view goes on: a few small passes are kept, and they do not put off the log */
	uint32_t big = pp_st.last_big;
	for (int i = 0; i < 40; i++)
		run(23, SMALL, SMALL, 13);
	check(pp_st.passes == 2 + PP_SMALL && pp_st.last_big == big, 14);

	/* rubbish where IMG_PARAM goes (the E-P2's test 79) is not followed */
	for (unsigned int i = 0; i < sizeof(rubbish) / sizeof(rubbish[0]); i++) {
		image_param = rubbish[i];
		run(23, FULL, FULL, 15);
		run(26, FULL, FULL, 16);
		run(4, FULL, FULL, 17);
		run(24, FULL, FULL, 18);
	}
	image_param = (uint32_t)param;
	check(p[2 + PP_SMALL].code == 0 && p[pp_st.passes - 1].weights == 0, 19);

	/* the log waits a minute after the last big pass */
	TIMER -= 59000000u;
	check(!pp_quiet(), 20);
	run(23, SMALL, SMALL, 21);
	TIMER -= 2000000u;
	check(pp_quiet(), 22);

	/* full: further passes still run, and are counted */
	at_rest();
	while (pp_st.passes < PP_PASSES)
		run(0, FULL, FULL, 23);
	run(0, FULL, FULL, 24);
	check(pp_st.dropped == 1 && !pp_st.running && !pp_quiet(), 25);

	/* all of it, in batches the log can hold; then nothing more to say */
	{
		unsigned int more = 0;

		while (pp_report())
			more++;
		check(more == (PP_PASSES - 1) / 40 && pp_st.logged == PP_PASSES, 26);
	}
	check(0, 0);	/* all passed: exit status 0 */
}
