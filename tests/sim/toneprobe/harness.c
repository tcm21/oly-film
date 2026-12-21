/* plugin/toneprobe in the GDB simulator, run by tests/test_toneprobe.py: the curve upload at its
   real address with its real relocate span, then a stand-in that loads the tables as the camera's
   upload does, 0x9B612800 filling all three (what the disassembly suggests). The hook is patched in
   as installing it does, then called as the engine start calls it. Exit status 0, or the check's
   number. */
#include <oly.h>

#include "toneprobe.h"

#define TABLE(c) ((volatile uint32_t *)(FW_CURVE_TABLES + 0x400u * (c)))
#define ALL ((volatile uint32_t *)FW_CURVE_TABLES_ALL)
#define MARK (*(volatile uint32_t *)FW_CURVE_MARK)
#define E4 (*(volatile uint32_t *)FW_CURVE_E4)
#define CROSS(c) (*(volatile uint32_t *)(FW_CURVE_CROSS + 4u * (c)))

static uint16_t curve[256], cross[3][256];
static uint8_t ctrl[0x100] __attribute__((aligned(4))), param[0x60];

unsigned int harness_upload(void *c);
int harness_fn(void);

/* The stand-in's body: what FUN_6f1f5b0f does with the three kinds of curve. */
void stock_upload(const uint8_t *c)
{
	const volatile uint32_t *flags = (const volatile uint32_t *)(c + 0x34);

	if ((*flags & 0x20000000u) && param[0x5B] == 0x55) {
		for (unsigned int i = 0; i < 256; i++)
			for (unsigned int k = 0; k < 3; k++)
				TABLE(k)[i] = cross[k][i];
		MARK = 0;
	} else if (E4 && E4 != MARK) {
		MARK = E4;
		for (unsigned int i = 0; i < 256; i++)
			for (unsigned int k = 0; k < 3; k++)
				TABLE(k)[i] = ALL[i] = curve[i];
	}
}

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static uint16_t red(uint16_t v)
{
	return v < 512 ? v - v * 15 / 100 : v;
}

/* Entries of the three tables unlike gamma + the tint, or unlike the stock gamma. */
static int tinted(void)
{
	int bad = 0;

	for (unsigned int i = 0; i < 256; i++)
		bad += (TABLE(0)[i] != red(curve[i])) + (TABLE(1)[i] != curve[i]) + (TABLE(2)[i] != curve[i]);
	return !bad;
}

static int stock(void)
{
	int bad = 0;

	for (unsigned int i = 0; i < 256; i++)
		for (unsigned int k = 0; k < 3; k++)
			bad += TABLE(k)[i] != curve[i];
	return !bad;
}

static const struct tp_state *last(unsigned int mode)
{
	return &tp_st.last[mode];
}

static void run(uint8_t mode, int base)
{
	ctrl[0x9B] = mode;
	check(harness_upload(ctrl) == 0x77, base);	/* the stand-in's D0 comes back */
}

static void patch(struct oly_hook *h)
{
	volatile uint8_t *at = (volatile uint8_t *)h->entry;
	uint32_t rel = h->stub - h->entry;

	at[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		at[1 + i] = rel >> (8 * i);
}

void harness_main(void)
{
	for (unsigned int i = 0; i < 256; i++) {
		curve[i] = i < 64 ? i * 10 : 640 + (i - 64) * 2;
		for (unsigned int k = 0; k < 3; k++)
			cross[k][i] = curve[i] / (k + 2);
	}
	*(uint32_t *)(ctrl + 0x3C) = (uint32_t)param;
	param[0x5B] = 0x15;
	patch(&oly_hook_img_curve_upload);
	patch(&oly_hook_fn_release);
	tp_tint = 0;
	tp_read = 1;

	/* 2a: read only */
	E4 = (uint32_t)curve;
	run(1, 1);
	check(stock(), 2);
	check(MARK == (uint32_t)curve, 3);
	check(last(1)->e4 == (uint32_t)curve && !last(1)->wrote, 4);
	check(!last(1)->diff[0] && !last(1)->diff[1] && !last(1)->diff[2] && !last(1)->diff[3], 5);
	check(last(1)->at[0][1] == curve[64] && last(1)->want[2][2] == curve[128], 6);
	run(1, 7);
	check(tp_st.events == 1, 8);	/* nothing changed: one event */

	/* Fn: the tint on */
	check(harness_fn() == 0x66, 9);
	check(tp_tint == 1, 10);
	run(1, 11);
	check(tinted(), 12);
	check(MARK == 0, 13);
	check(last(1)->wrote && !last(1)->wrong[0] && !last(1)->wrong[1] && !last(1)->wrong[2], 14);
	check(!last(1)->diff[0], 15);	/* read before the write: the camera's broadcast */
	run(1, 16);
	check(tinted() && !last(1)->diff[0], 17);

	/* a pass with no curve of its own: nothing written, the tables keep the last */
	E4 = 0;
	run(21, 18);
	check(!last(21)->wrote && last(21)->diff[0] > 0 && !last(21)->diff[1], 19);
	check(tinted(), 20);
	E4 = (uint32_t)curve;

	/* Cross Process: left alone */
	for (unsigned int k = 0; k < 3; k++)
		CROSS(k) = (uint32_t)cross[k];
	*(uint32_t *)(ctrl + 0x34) = 0x20000000u;
	param[0x5B] = 0x55;
	run(1, 21);
	check(last(1)->cross && !last(1)->wrote, 22);
	check(!last(1)->diff[0] && !last(1)->diff[1] && !last(1)->diff[2], 23);
	check(TABLE(0)[64] == cross[0][64] && TABLE(2)[64] == cross[2][64], 24);
	*(uint32_t *)(ctrl + 0x34) = 0;
	param[0x5B] = 0x15;

	/* the tint off: the next pass is stock again */
	check(harness_fn() == 0x66, 25);
	run(1, 26);
	check(stock() && !last(1)->wrote && !last(1)->diff[0], 27);

	/* the reads off */
	tp_read = 0;
	TABLE(0)[5] = 1;
	run(4, 28);
	check(!last(4)->diff[0], 29);
	tp_read = 1;

	/* a ucMode may add only so many events */
	for (unsigned int i = 0; i < 2 * TP_PER_MODE; i++) {
		TABLE(0)[64] = i;
		run(5, 30);
	}
	check(tp_st.added[5] == TP_PER_MODE, 31);
	check(tp_st.passes > 2 * TP_PER_MODE && tp_st.stills, 32);

	/* the report takes eight at a time */
	tp_report();
	check(tp_st.logged == 8, 33);
	check(0, 0);	/* all passed: exit status 0 */
}
