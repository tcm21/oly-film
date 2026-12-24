/* plugin/xzlook in the GDB simulator, run by tests/test_xzlook.py with the XZ-1's addresses, register lists and frames
   (entry.S is colourprobe's). The stand-ins for the two builders note what they are given and fill the block. Exit status 0,
   or the check's number; the composed matrices go to standard output, for the test to compare with looklab's. */
#include <stdbool.h>
#include <oly.h>

#include "../filmlook/tonecurve.h"
#include "../filmlook/toning.h"
#include "grain.h"
#include "menu.h"
#include "xzlook.h"

#define OFF 0
#define PORTRA 1
#define REGGIE 2
#define KODACHROME 5
#define EKTACHROME 6
#define VELVIA 8
#define VISION 14
#define TEAL 19
#define TRIX 22

#define CURVE 0x6EE76986u	/* the camera's, contrast 0 */
#define LOADED (*(volatile uint32_t *)0x60621DA4)
#define GAMMA 0x6EE6AB7Cu	/* the camera's gamma curve, and another ISO's */
#define GAMMA2 0x6EE6417Cu
#define BLOCK ((volatile uint8_t *)0x60871510)	/* the pass's block, where the upload reads it */
#define E4 (*(volatile uint32_t *)FW_CURVE_E4)
#define MARK (*(volatile uint32_t *)FW_CURVE_MARK)
#define CROSS(c) (((volatile uint32_t *)FW_CURVE_CROSS)[c])
#define CROSS_MARK(c) (((volatile uint32_t *)0x60621DAC)[c])
#define TABLE(c, i) (((volatile uint32_t *)FW_CURVE_TABLES)[(c) * 256 + (i)])

extern struct tonecurve_slots xl_curves;
uint32_t got_blk, got_ctrl, got_param, got_work, call_work, got_curve;
unsigned int harness_still(void *blk, void *ctrl), harness_live(void *blk, void *ctrl), harness_upload(void *ctrl);
void sim_write(const void *buf, unsigned int len);

/* the test's: every look on the two matrices the camera had in test 4 */
static const int16_t sunny[9] = { 265, -152, 15, -36, 204, -40, 3, -82, 207 };
static const int16_t tungsten[9] = { 253, -116, -9, -46, 196, -22, -2, -122, 252 };

static uint8_t blk[0x100] __attribute__((aligned(4))), ctrl[0x100] __attribute__((aligned(4)));
static uint8_t param[0x100] __attribute__((aligned(4))), work[0x100] __attribute__((aligned(4)));
static uint8_t work_was[0x100], param_was[0x100];
static uint32_t calls[3];
static uint8_t seen[0x100];	/* the work block as the camera's builder got it */
static uint16_t seen_r, seen_b;
static int16_t fill[9];
static uint8_t ctrl2[0x100] __attribute__((aligned(4))), *pass_ctrl = ctrl;	/* what the upload is given */
static uint32_t curve_at = CURVE, gamma_at = GAMMA, uploads;

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void w16(uint8_t *p, unsigned int at, uint16_t v)
{
	*(volatile uint16_t *)(p + at) = v;
}

static uint16_t r16(const uint8_t *p, unsigned int at)
{
	return *(const volatile uint16_t *)(p + at);
}

static void w32(uint8_t *p, unsigned int at, uint32_t v)
{
	*(volatile uint32_t *)(p + at) = v;
}

/* the log is not started here */
void __wrap_oly_log_rec(const char *fmt, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)
{
	(void)fmt, (void)a0, (void)a1, (void)a2, (void)a3;
}

void stock_build(int which)
{
	calls[which]++;
	check(got_blk == (uint32_t)blk && got_ctrl == (uint32_t)ctrl && got_param == (uint32_t)param &&
	      got_work == (uint32_t)work, 80 + which);
	memcpy(seen, work, sizeof(seen));
	seen_r = r16(param, 0x26);
	seen_b = r16(param, 0x2C);
	for (int i = 0; i < 9; i++)
		w16(blk, 0x38 + 2 * i, fill[i]);
	w32(blk, 0xE0, curve_at);
	w32(blk, 0x4C, 0x00250007);
}

/* The camera's upload (FUN_6ed38e70) but for the tone curve: the gamma curve into all three tables, or Cross Process's three,
   each only when it is not what was sent last. */
void stock_upload(const uint8_t *c)
{
	uploads++;
	check(c == pass_ctrl && got_curve == *(volatile uint32_t *)0x608715F0, 88);
	if (*(const volatile uint32_t *)(c + 0x34) & 0x20000000) {
		if (CROSS(0) == CROSS_MARK(0) && CROSS(1) == CROSS_MARK(1) && CROSS(2) == CROSS_MARK(2))
			return;
		for (int k = 0; k < 3; k++) {
			CROSS_MARK(k) = CROSS(k);
			for (int i = 0; i < 256; i++)
				TABLE(k, i) = ((const volatile uint16_t *)CROSS(k))[i];
		}
		MARK = 0;
		return;
	}
	if (!E4 || E4 == MARK)
		return;
	MARK = E4;
	for (int i = 0; i < 256; i++)
		TABLE(0, i) = TABLE(1, i) = TABLE(2, i) = ((const volatile uint16_t *)MARK)[i];
	for (int k = 0; k < 3; k++)
		CROSS_MARK(k) = 0;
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

/* One build in picture mode pm. Whatever happened, the camera's own data must be back. */
static void build(unsigned int pm, bool live, int n)
{
	uint32_t before = calls[live ? 2 : 1];

	work[0xC5] = pm;
	ctrl[0x9B] = live ? 8 : 1;
	memcpy(work_was, work, sizeof(work));
	memcpy(param_was, param, sizeof(param));
	check((live ? harness_live(blk, ctrl) : harness_still(blk, ctrl)) == 0x55, n);
	check(calls[live ? 2 : 1] == before + 1, n);
	check(!memcmp(work, work_was, sizeof(work)) && !memcmp(param, param_was, sizeof(param)), n);
}

static bool stock_matrix(void)
{
	for (int i = 0; i < 9; i++)
		if ((int16_t)r16(blk, 0x38 + 2 * i) != fill[i])
			return false;
	return true;
}

static bool look_matrix(unsigned int look)
{
	int16_t want[9];

	if (!xl_compose(want, xl_matrix(look), fill))
		return false;
	for (int i = 0; i < 9; i++)
		if ((int16_t)r16(blk, 0x38 + 2 * i) != want[i])
			return false;
	return !stock_matrix();
}

/* The camera's builder got its own values */
static bool untouched(void)
{
	return !memcmp(seen, work_was, sizeof(seen)) && seen_r == 424 && seen_b == 356 && stock_matrix();
}

/* sharpness, contrast, gradation, saturation and picture mode it got; the rest of the block as it was */
static bool given(int sharp, int contrast, int gradation, int saturation)
{
	for (unsigned int i = 0; i < sizeof(seen); i++)
		if (seen[i] != work_was[i] && i != 0xBD && i != 0xBE && i != 0xBF && i != 0xC1 && i != 0xC5)
			return false;
	return (int8_t)seen[0xBD] == sharp && (int8_t)seen[0xBE] == contrast && (int8_t)seen[0xBF] == gradation &&
	       (int8_t)seen[0xC1] == saturation && seen[0xC5] == 1;
}

static uint32_t r32(const uint8_t *p, unsigned int at)
{
	return *(const volatile uint32_t *)(p + at);
}

/* The block points at a curve of ours: the camera's with this Highlight and Shadow, once */
static bool our_curve(int h10, int s10)
{
	static uint16_t want[TONECURVE_N];
	const volatile uint16_t *stock = (const volatile uint16_t *)CURVE;
	uint32_t at = r32(blk, 0xE0);

	tonecurve_make(want, stock, h10, s10);
	for (unsigned int i = 0; i < TONECURVE_N; i++)
		if (stock[i] != 4 * i || ((const volatile uint16_t *)at)[i] != want[i])
			return false;
	return at >= (uint32_t)xl_curves.curve && at < (uint32_t)xl_curves.curve + sizeof(xl_curves.curve);
}

/* The rest of the pass: the block goes to its place, then the upload */
static void upload(int n)
{
	uint32_t before = uploads;

	for (unsigned int i = 0; i < sizeof(blk); i++)
		BLOCK[i] = blk[i];
	E4 = gamma_at;
	check(harness_upload(pass_ctrl) == 0x66 && uploads == before + 1, n);
}

/* The three tables are the gamma curve at `g` with this toning (0: as it is), and the camera's mark fits */
static bool tables(uint32_t g, const int8_t *pm)
{
	static const int8_t none[6];
	static uint32_t want[3 * 256];

	toning_make(want, (const volatile uint16_t *)g, pm ? pm : none, 100);
	for (int i = 0; i < 3 * 256; i++)
		if (TABLE(0, i) != want[i] || (!pm && want[i] != ((const volatile uint16_t *)g)[i % 256]))
			return false;
	return MARK == (pm ? 0 : g);
}

static void toning(void)
{
	static const int8_t velvia[6] = { 15, -11, 15 }, ektachrome[6] = { -8, 2, 12 }, kodachrome[6] = { 0, 0, 0, 8, -1, -15 };

	for (int i = 0; i < 256; i++) {			/* two gamma-like curves, 0 to 1023 */
		int v = 1023 - (255 - i) * (255 - i) * 1023 / 65025;

		((volatile uint16_t *)GAMMA)[i] = v;
		((volatile uint16_t *)GAMMA2)[i] = (v + 4 * i) / 2;
	}
	xl_vivid = VELVIA;
	xl_flat = EKTACHROME;
	xl_portrait = KODACHROME;
	for (int live = 0; live < 2; live++) {
		int n = 110 + 20 * live;

		xl_st.rec[live][0].toned = 0;
		build(1, live, n);			/* Natural */
		upload(n);
		check(tables(GAMMA, 0), n + 1);
		for (int twice = 0; twice < 2; twice++) {	/* nothing compounds */
			build(0, live, n + 2);
			upload(n + 2);
			check(tables(GAMMA, velvia), n + 3);
		}
		check(xl_st.rec[live][0].toned == 2, n + 4);
		build(2, live, n + 5);			/* from one toned look to the next */
		upload(n + 5);
		check(tables(GAMMA, ektachrome), n + 6);
		build(3, live, n + 7);
		upload(n + 7);
		check(tables(GAMMA, kodachrome), n + 8);
		gamma_at = GAMMA2;			/* another ISO */
		build(3, live, n + 9);
		upload(n + 9);
		check(tables(GAMMA2, kodachrome), n + 10);
		gamma_at = GAMMA;
		build(1, live, n + 11);			/* Natural and Monotone get the camera's own back */
		upload(n + 11);
		check(tables(GAMMA, 0), n + 12);
		build(0, live, n + 13);
		upload(n + 13);
		build(4, live, n + 14);
		upload(n + 14);
		check(tables(GAMMA, 0), n + 15);
		xl_flat = PORTRA;			/* a look without toning */
		build(0, live, n + 16);
		upload(n + 16);
		build(2, live, n + 17);
		upload(n + 17);
		check(tables(GAMMA, 0), n + 18);
		xl_flat = EKTACHROME;
	}

	upload(150);					/* a pass that another builder made */
	check(tables(GAMMA, 0), 151);
	build(0, false, 152);				/* a pass that ended before its upload, then one of another mode */
	ctrl[0x9B] = 10;
	upload(152);
	check(tables(GAMMA, 0), 153);
	ctrl[0x9B] = 1;
	upload(154);					/* it was taken: not a later pass's either */
	check(tables(GAMMA, 0), 155);
	build(0, false, 156);				/* another pass, of the same mode */
	memcpy(ctrl2, ctrl, sizeof(ctrl2));
	pass_ctrl = ctrl2;
	upload(156);
	pass_ctrl = ctrl;
	check(tables(GAMMA, 0), 157);

	build(0, false, 158);
	upload(158);
	gamma_at = 0;					/* a pass without a gamma curve: the tables stay */
	build(2, false, 159);
	upload(159);
	check(tables(GAMMA, velvia) && xl_st.no_gamma == 1, 160);
	gamma_at = GAMMA;

	for (int k = 0; k < 3; k++) {			/* Cross Process after a toned pass: its own three */
		CROSS(k) = 0x6EE65D7Cu + 0x200u * k;
		for (int i = 0; i < 256; i++)
			((volatile uint16_t *)CROSS(k))[i] = 3 * i + 50 * k;
	}
	uint32_t cross[3] = { CROSS(0), CROSS(1), CROSS(2) };
	w32(ctrl, 0x34, 0x20800000);
	build(0, false, 161);
	for (int k = 0; k < 3; k++)
		w32(blk, 0xE8 + 4 * k, cross[k]);
	upload(161);
	for (int k = 0; k < 3; k++)
		for (int i = 0; i < 256; i++)
			check(TABLE(k, i) == (uint32_t)(3 * i + 50 * k), 162);
	w32(ctrl, 0x34, 0x00800000);
	build(1, false, 163);				/* and the next one the camera's */
	upload(163);
	check(tables(GAMMA, 0), 164);
}

/* The grain a still gets: the setting's, when its picture mode picks a look (IMG_PARAM: 0 and 1 Vivid to 5 Monotone). */
static void grain(void)
{
	const uint32_t *c = (const uint32_t *)ctrl;
	int32_t natural = xl_natural, vivid = xl_vivid, flat = xl_flat, portrait = xl_portrait;

	xl_natural = OFF;
	param[0x63] = 3;
	check(xl_grain == 3, 170);			/* HIGH unless the file says otherwise */
	for (int g = 0; g < 4; g++) {
		static const uint8_t look[8] = { 1, 1, 0, 1, 1, 0, 0, 0 };

		for (unsigned int m = 0; m < MENU_MODES; m++)
			menu_grain_set(m, g);
		for (int pm = 0; pm < 8; pm++) {
			param[0x67] = pm;
			check(grain_level(c) == (look[pm] ? (unsigned int)g : 0), 171);
		}
	}
	for (unsigned int m = 0; m < MENU_MODES; m++) {		/* the menu's: each mode its own, Vivid by 0 and 1 */
		menu_grain_set(m, m);
		menu_look_set(m, KODACHROME + m);
	}
	menu_grain_set(3, 4);				/* no such grain or look: left alone */
	menu_look_set(3, 26);
	for (int pm = 0; pm < 5; pm++) {
		param[0x67] = pm;
		check(grain_level(c) == (unsigned int)(pm ? pm - 1 : 0), 178);
	}
	check(xl_vivid == KODACHROME && xl_natural == EKTACHROME && xl_flat == EKTACHROME + 1 && xl_portrait == VELVIA, 179);
	check(menu_look(3) == VELVIA && menu_grain(3) == 3, 180);
	menu_grain_set(1, 3);
	param[0x67] = 2;
	xl_natural = PORTRA;
	check(grain_level(c) == 3, 172);
	param[0x67] = 3;
	menu_grain_set(2, 3);
	uint32_t art = xl_st.art;
	w32(ctrl, 0x34, 0x20800000);			/* art filters and scene modes: none */
	check(!grain_level(c), 173);
	w32(ctrl, 0x34, 0x00800000);
	param[0x63] = 0x0B;
	check(!grain_level(c) && xl_st.art == art, 174);
	param[0x63] = 3;
	w32(ctrl, 0x3C, 0x12345678);			/* no IMG_PARAM: not followed */
	check(!grain_level(c), 175);
	w32(ctrl, 0x3C, (uint32_t)param);
	xl_natural = natural;
	xl_vivid = vivid;
	xl_flat = flat;
	xl_portrait = portrait;

	/* a still being made or written keeps the log off the card */
	*(volatile uint32_t *)FW_TIMER_NOW -= 61000000u;
	check(xl_quiet(), 176);
	gr_st.any = gr_st.active = 1;
	check(!xl_quiet(), 177);
	gr_st.any = gr_st.active = 0;
}

/* The choices of the menu after power-off: the file's, then what saved.c has for them */
static void started(int32_t vivid, int32_t natural, int32_t flat, int32_t portrait)
{
	xl_vivid = vivid;
	xl_natural = natural;
	xl_flat = flat;
	xl_portrait = portrait;
	for (int i = 0; i < 4; i++)
		xl_grain_of[i] = 3;
}

static void kept(void)
{
	static const int32_t slots[MENU_SLOTS] = { PORTRA, REGGIE, VELVIA, TEAL, TRIX, 0, 0, 0, 0, 0, 0 };
	static const int32_t fewer[MENU_SLOTS] = { PORTRA, REGGIE, TEAL, 0, 0, 0, 0, 0, 0, 0, 0 };
	uint32_t entry = SV_INDEX + (SV_PICTURE_MODE >> 4) * 8;

	started(TEAL, OFF, PORTRA, VISION);
	check(xl_restore(slots) == SAVED_NO_BLOCK && xl_vivid == TEAL && xl_grain_of[0] == 3, 200);
	*(volatile uint32_t *)SV_DEVICE = 0x606481F8;		/* the camera has its settings now */
	*(volatile uint32_t *)0x60648208 = SV_BLOCK;
	*(volatile uint32_t *)0x6064820C = SV_SIZE;
	*(volatile uint16_t *)SV_BLOCK = SV_VERSION;
	*(volatile uint16_t *)entry = SV_PICTURE_MODE;
	*(volatile uint32_t *)(entry + 4) = SV_BLOCK + 0x100;
	check(xl_restore(slots) == SAVED_NONE && xl_vivid == TEAL, 201);

	menu_look_set(0, VELVIA);
	menu_grain_set(0, 1);
	menu_look_set(1, TRIX);
	menu_look_set(3, OFF);
	menu_grain_set(3, 0);
	started(TEAL, OFF, PORTRA, VISION);
	check(xl_restore(slots) == SAVED_FOUND, 202);
	check(xl_vivid == VELVIA && xl_natural == TRIX && xl_flat == PORTRA && xl_portrait == OFF, 203);
	check(xl_grain_of[0] == 1 && xl_grain_of[1] == 3 && xl_grain_of[2] == 3 && !xl_grain_of[3], 204);

	/* back to the page's own look, which no slot has */
	menu_look_set(3, VISION);
	menu_look_set(2, REGGIE);
	started(TEAL, OFF, PORTRA, VISION);
	check(xl_restore(slots) == SAVED_FOUND && xl_portrait == VISION && xl_flat == REGGIE && xl_vivid == VELVIA, 205);

	/* the menu no longer offers Velvia and Tri-X: those pages have the file's look, and the kept grain */
	started(TEAL, OFF, PORTRA, VISION);
	check(xl_restore(fewer) == SAVED_FOUND && xl_vivid == TEAL && xl_natural == OFF && xl_flat == REGGIE && xl_grain_of[0] == 1, 206);

	/* another file: its looks, until the next choice, which is then kept for it */
	started(TEAL, OFF, VELVIA, VISION);
	check(xl_restore(slots) == SAVED_OTHER_FILE && xl_vivid == TEAL && xl_flat == VELVIA && xl_grain_of[0] == 3, 207);
	menu_look_set(1, PORTRA);
	started(TEAL, OFF, VELVIA, VISION);
	check(xl_restore(slots) == SAVED_FOUND && xl_vivid == TEAL && xl_natural == PORTRA && xl_flat == VELVIA, 208);
	started(TEAL, OFF, VELVIA, VISION);
	xl_grain_of[2] = 2;					/* xzlook.grain counts too */
	check(xl_restore(slots) == SAVED_OTHER_FILE, 209);
	for (unsigned int look = 0; look < 26; look++)		/* names fit the pop-up's box */
		for (unsigned int n = 0; ; n++) {
			if (!menu_label(look)[n])
				break;
			check(n < 14, 210);
		}
	started(TEAL, OFF, PORTRA, REGGIE);
}

static void print(const int16_t *m, bool ok)
{
	char out[9 * 7 + 1];
	unsigned int n = 0;

	for (int i = 0; i < 9; i++) {
		int v = ok ? m[i] : 9999;
		char d[6];
		unsigned int k = 0;

		if (v < 0) {
			out[n++] = '-';
			v = -v;
		}
		do
			d[k++] = '0' + v % 10;
		while (v /= 10);
		while (k)
			out[n++] = d[--k];
		out[n++] = i < 8 ? ' ' : '\n';
	}
	sim_write(out, n);
}

void harness_main(void)
{
	memcpy(fill, sunny, sizeof(fill));
	for (unsigned int i = 0; i < TONECURVE_N; i++)
		((volatile uint16_t *)CURVE)[i] = 4 * i;
	for (unsigned int i = 0; i < 0x100; i++) {
		work[i] = i ^ 0x5A;
		param[i] = i ^ 0xA5;
	}
	w32(ctrl, 0x3C, (uint32_t)param);
	w32(ctrl, 0x34, 0x00800000);
	w16(param, 0x26, 424);
	w16(param, 0x2C, 356);
	work[0xBD] = 2;		/* the picture mode's own: sharpness, contrast, gradation (High Key), ucExpose, saturation */
	work[0xBE] = -2;
	work[0xBF] = 1;
	work[0xC0] = 3;
	work[0xC1] = 2;
	call_work = (uint32_t)work;
	patch(&oly_hook_img_curve_build);
	patch(&oly_hook_img_curve_build89);
	patch(&oly_hook_img_curve_upload);

	for (int live = 0; live < 2; live++) {
		int n = 10 + 20 * live;

		build(1, live, n);			/* Natural and Monotone: the camera's */
		check(untouched(), n + 1);
		build(4, live, n + 2);
		check(untouched(), n + 3);
		build(2, live, n + 4);			/* Flat: Portra 400, contrast -1, sharpness -1, warmth 20 -40 */
		check(given(-1, -1, 0, 0), n + 5);
		check(seen_r == 432 && seen_b == 342, n + 6);
		check(look_matrix(PORTRA) && r32(blk, 0xE0) == CURVE, n + 7);	/* no Highlight or Shadow */
		build(0, live, n + 8);			/* Vivid: Teal Orange, contrast 1, no warmth */
		check(given(0, 1, 0, 0) && seen_r == 424 && seen_b == 356, n + 9);
		check(look_matrix(TEAL), n + 10);
		build(3, live, n + 16);			/* Portrait: Reggie Portra, sharpness -2, warmth 20 -40, Highlight -1 */
		check(given(-2, 0, 0, 0) && look_matrix(REGGIE) && seen_r == 432 && seen_b == 342, n + 17);
		check(our_curve(-10, 0), n + 18);
		xl_portrait = TRIX;
		build(3, live, n + 11);			/* Tri-X: contrast 2, the three rows equal */
		check(given(0, 2, 0, 0) && look_matrix(TRIX), n + 12);
		for (int c = 0; c < 3; c++) {		/* but for the even m1 and m7 */
			int d = (int16_t)r16(blk, 0x38 + 2 * c) - (int16_t)r16(blk, 0x3E + 2 * c);

			check(d >= -1 && d <= 1 && r16(blk, 0x38 + 2 * c) == r16(blk, 0x44 + 2 * c), n + 13);
		}
		check(xl_st.rec[live][3].look == TRIX && xl_st.rec[live][3].applied == 2, n + 14);
		xl_portrait = REGGIE;
		check(xl_st.rec[live][2].gain[0] == 424 && xl_st.rec[live][2].gain[2] == 432, n + 15);
	}

	work[0xBF] = 2;					/* gradation Auto stays */
	build(2, false, 50);
	check(given(-1, -1, 2, 0), 51);
	work[0xBF] = -1;				/* Low Key does not */
	build(2, false, 52);
	check(given(-1, -1, 0, 0), 53);

	w32(ctrl, 0x34, 0x20800000);			/* an art filter pass */
	build(2, false, 54);
	check(untouched() && xl_st.art == 1, 55);
	w32(ctrl, 0x34, 0x00800000);
	work[0xC0] = 0x0B;				/* a scene mode */
	build(2, true, 56);
	check(untouched() && xl_st.art == 2, 57);
	work[0xC0] = 3;
	build(7, true, 58);				/* a picture mode it does not know */
	check(untouched(), 59);

	xl_flat = 999;					/* no such look */
	build(2, false, 60);
	check(untouched(), 61);
	xl_flat = PORTRA;
	xl_natural = PORTRA;
	build(1, false, 62);
	check(look_matrix(PORTRA), 63);

	fill[0]++;					/* rows that do not sum to 1.0 are left alone */
	build(2, false, 64);
	check(stock_matrix() && xl_st.odd == 1, 65);
	fill[0] = 900;
	fill[1] = 128 - 900 - 15;
	build(2, false, 66);				/* too large for the block */
	check(stock_matrix() && xl_st.range == 1, 67);
	memcpy(fill, tungsten, sizeof(fill));
	build(2, false, 68);				/* the shot's own matrix, not a remembered one */
	check(look_matrix(PORTRA), 69);

	/* Highlight and Shadow: the same curve keeps its address, another gets a new one, what the hardware has stays */
	memcpy(fill, sunny, sizeof(fill));
	build(3, true, 92);
	uint32_t first = r32(blk, 0xE0);
	LOADED = first;
	build(3, true, 93);
	check(our_curve(-10, 0) && r32(blk, 0xE0) == first, 94);
	build(3, false, 95);
	check(our_curve(-10, 0) && r32(blk, 0xE0) == first, 96);
	for (int i = 0; i < 8; i++) {			/* a curve of another ISO each time: all slots go round */
		((volatile uint16_t *)CURVE)[100] = 401 + i % 3;
		((volatile uint16_t *)CURVE)[101] = 405 + i;
		build(3, true, 97);
		check(r32(blk, 0xE0) != first && r32(blk, 0xE0) != CURVE, 98);
	}
	((volatile uint16_t *)CURVE)[100] = 400;
	((volatile uint16_t *)CURVE)[101] = 404;
	build(3, true, 99);
	check(our_curve(-10, 0) && r32(blk, 0xE0) == first, 100);
	xl_portrait = VISION;
	build(3, true, 101);
	check(our_curve(25, 30) && r32(blk, 0xE0) != first, 102);
	xl_portrait = REGGIE;
	build(1, true, 103);				/* Natural: the camera's own again */
	check(r32(blk, 0xE0) == CURVE, 104);
	curve_at = 0;					/* no curve: only that part is left out */
	build(3, true, 105);
	check(!r32(blk, 0xE0) && look_matrix(REGGIE) && xl_st.no_curve == 1, 106);
	curve_at = CURVE;

	/* the log waits a minute after a still, not after live view */
	check(!xl_quiet(), 70);
	*(volatile uint32_t *)FW_TIMER_NOW -= 61000000u;
	check(xl_quiet(), 71);
	build(2, true, 72);
	check(xl_quiet(), 73);
	check(xl_report() && !xl_report(), 74);
	build(2, false, 75);
	check(!xl_quiet() && xl_report(), 76);

	toning();
	grain();
	kept();

	for (int k = 0; k < 2; k++)
		for (unsigned int look = 0; look < 26; look++) {
			int16_t out[9];
			bool ok = xl_compose(out, xl_matrix(look), k ? tungsten : sunny);

			print(out, ok);
		}
	check(0, 0);
}
