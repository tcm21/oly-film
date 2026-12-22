/* plugin/colourprobe in the GDB simulator, run by tests/test_colourprobe.py with the XZ-1's addresses, register lists
   and frames: the two builders are stand-ins that fill the curve block after the call. The hooks are patched in as
   installing them does. Exit status 0, or the check's number. */
#include <stdbool.h>
#include <oly.h>

#include "colourprobe.h"

uint32_t got_blk, got_ctrl, got_param, got_work, call_work;
unsigned int harness_still(void *blk, void *ctrl), harness_live(void *blk, void *ctrl);

static uint8_t blk[0x100] __attribute__((aligned(4))), ctrl[0x100] __attribute__((aligned(4)));
static uint8_t param[0x100] __attribute__((aligned(4))), work[0x100] __attribute__((aligned(4)));
static uint16_t tone[CP_CURVE_N], gamma_[CP_CURVE_N];
static uint32_t stock_calls[3];
static int16_t red = 0xC3;

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void w16(uint8_t *p, unsigned int at, uint16_t v)
{
	*(volatile uint16_t *)(p + at) = v;
}

static void w32(uint8_t *p, unsigned int at, uint32_t v)
{
	*(volatile uint32_t *)(p + at) = v;
}

void sim_write(const void *buf, unsigned int len);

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

/* The stand-in's body: what the camera's builder leaves in the block. */
void stock_build(int which)
{
	stock_calls[which]++;
	check(got_blk == (uint32_t)blk && got_ctrl == (uint32_t)ctrl && got_param == (uint32_t)param &&
	      got_work == (uint32_t)work, 80 + which);
	for (int i = 0; i < 9; i++)
		w16(blk, 0x38 + 2 * i, i % 4 ? -(i + 1) : red);
	w16(blk, 0x4C, 3);
	w16(blk, 0x4E, 0x120);
	w32(blk, 0x24, 0x01100100);
	w32(blk, 0x28, 0x01800100);
	w32(blk, 0xE0, (uint32_t)tone);
	w32(blk, 0xE4, (uint32_t)gamma_);
}

static void patch(struct oly_hook *h)
{
	volatile uint8_t *at = (volatile uint8_t *)h->entry;
	uint32_t rel = h->stub - h->entry;

	for (int i = 0; i < h->length; i++)
		check(at[i] == h->original[i], 79);
	at[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		at[1 + i] = rel >> (8 * i);
}

static void still(uint8_t mode, int n)
{
	ctrl[0x9B] = mode;
	check(harness_still(blk, ctrl) == 0x55, n);
}

static void live(unsigned int passes, int n)
{
	ctrl[0x9B] = 8;
	while (passes--) {
		w16(work, 0x2C, passes);	/* auto ISO, all the time */
		red++;				/* and auto white balance */
		check(harness_live(blk, ctrl) == 0x55, n);
	}
}

void harness_main(void)
{
	const struct cp_pass *p;

	for (unsigned int i = 0; i < CP_CURVE_N; i++) {
		tone[i] = i * 4;
		gamma_[i] = 1023 - i;
	}
	w32(ctrl, 0x3C, (uint32_t)param);
	w32(ctrl, 0x34, 0x00800000);
	w32(param, 0x10, 0x82);
	for (int i = 0; i < 9; i++)
		w16(param, 0x14 + 2 * i, 100 + i);
	w16(work, 0x2C, 1234);
	for (int i = 0; i < 7; i++)
		work[0xBD + i] = 0x10 + i;
	work[0xC5] = 0x21;
	work[0xC6] = 0x22;
	work[0xCD] = 0x23;
	call_work = (uint32_t)work;
	patch(&oly_hook_img_curve_build);
	patch(&oly_hook_img_curve_build89);
	cp_st.second = 7;

	/* a still: the camera's own builder runs once and everything is read from the right place */
	still(1, 1);
	check(stock_calls[1] == 1 && !stock_calls[2], 2);
	check(cp_st.events == 1 && cp_st.busy && cp_st.event[0].second == 7, 3);
	p = &cp_st.event[0].pass;
	check(p->mode == 1 && !p->live && p->iso == 1234, 4);
	check(p->set[0] == 0x10 && p->set[6] == 0x16, 5);
	check(p->picmode == 0x21 && p->func == 0x22 && p->tcp == 0x23, 6);
	check(p->matrix[0] == 0xC3 && p->matrix[1] == -2 && p->matrix[8] == 0xC3, 7);
	check(p->base[0] == 100 && p->base[8] == 108 && p->param_flags == 0x82 && p->flags == 0x00800000, 8);
	check(p->sharp[0] == 3 && p->sharp[1] == 0x120 && p->wb[0] == 0x01100100, 9);
	check(p->curve[0] == (uint32_t)tone && p->curve[1] == (uint32_t)gamma_ && p->sum[0] != p->sum[1], 10);
	check(cp_st.curves == 2 && cp_st.curve[0][255] == 1020 && cp_st.curve[1][0] == 1023, 11);

	still(1, 12);
	check(cp_st.events == 1 && cp_st.still_passes == 2, 13);	/* the same again */
	still(4, 14);
	check(cp_st.events == 2 && cp_st.curves == 2, 15);
	tone[9]++;							/* same address, another curve */
	still(1, 16);
	check(cp_st.events == 3 && cp_st.curves == 3, 17);

	/* live view: ISO and white balance change with every pass and are no new setting */
	live(CP_STEADY - 1, 20);
	check(cp_st.events == 3, 21);
	live(400, 22);
	check(cp_st.events == 4 && cp_st.lives == 1 && stock_calls[2] == CP_STEADY + 399, 23);
	check(cp_st.event[3].pass.live && cp_st.event[3].pass.mode == 8, 24);

	/* more picture modes than fit: stills still have their room */
	for (unsigned int i = 0; i < 80; i++) {
		work[0xC5] = 0x40 + i;
		live(CP_STEADY, 25);
	}
	check(cp_st.lives == CP_LIVES && cp_st.keys == CP_KEYS && cp_st.events == 3 + CP_LIVES, 26);
	red = 0;
	for (unsigned int m = 0; m < 6; m++)
		for (unsigned int i = 0; i < 2 * CP_PER_MODE; i++) {
			red++;
			still(m, 27);
		}
	check(cp_st.per_mode[1] == CP_PER_MODE && cp_st.stills == CP_STILLS && cp_st.events == CP_EVENTS, 28);
	check(cp_st.lost > 0 && cp_st.curves <= CP_CURVES, 29);

	/* a curve in the image is not copied; a bad address is not read */
	{
		uint32_t n = cp_st.curves;

		for (unsigned int i = 0; i < 2 * CP_CURVES; i++) {
			tone[3] = 2000 + i;
			cp_st.stills = 0;
			cp_st.per_mode[1] = 0;
			cp_st.events = 0;
			still(1, 30);
		}
		check(cp_st.curves == CP_CURVES && cp_st.curves_lost > 0 && n < CP_CURVES, 31);
	}

	/* the log: no write until a minute after the last still pass */
	check(!cp_quiet(), 40);
	*(volatile uint32_t *)FW_TIMER_NOW -= 59000000u;
	check(!cp_quiet(), 41);
	*(volatile uint32_t *)FW_TIMER_NOW -= 2000000u;
	check(cp_quiet(), 42);
	still(1, 43);
	check(!cp_quiet(), 44);
	cp_st.still_passes = CP_STREAM + 1;
	check(cp_quiet(), 45);

	/* and in parts that fit between two writes */
	cp_st.events = CP_EVENTS;
	check(cp_report() && cp_st.curves_logged == 4 && !cp_st.logged, 46);
	check(cp_report() && cp_st.curves_logged == 8 && !cp_st.logged, 47);
	check(cp_report() && cp_st.logged == 40, 48);
	check(cp_report() && cp_st.logged == 80, 49);
	check(cp_report() && cp_st.logged == 120, 50);
	check(!cp_report() && cp_st.logged == CP_EVENTS, 51);
	check(0, 0);	/* all passed: exit status 0 */
}
