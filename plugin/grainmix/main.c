/*
 * grainmix: colour stills with the camera's own grain texture (the one Grainy Film adds), and a curve
 * that takes its brightness off again. A card diagnostic (FILMDEV.BIN), not in the firmware image. Built on plugin/memshot,
 * whose route passed camera test 81.
 *
 * Counted from switching on, shots go: the camera's own, grain (weight 0x80), grain mixed as 16-bit
 * pixels, the camera's own... The third is a trial: the hardware has half as many pixels to mix, but a
 * brightness that goes past 255 may run over into the colour byte.
 * (Camera tests: 82 at f75d1d1, weights 0x20, 0x40, 0x80 without the curve; 83 at 53e59e1, with it.)
 * For a shot with grain, the hook on img_exec
 *   1. takes 10 blocks of the JPEG heap without waiting (memshot says why); no room: camera's own;
 *   2. develops the raw frame there (ucMode 4);
 *   3. reads 241,152 bytes of the texture from flash into the space left before the picture, and
 *      makes a strip of 84 picture rows from it, each row from a random place;
 *   4. mixes the strip into the picture in place, 72 rows a pass (img_mix, the camera's ucMode 24),
 *      starting each pass at a random place in the strip, so that no repeat shows;
 *   5. for the curve: runs the picture through the camera's convert pass (ucMode 23, as Grainy Film does
 *      after its mix) in 21 bands from the top, each written GM_SHIFT bytes lower, over the strip. The
 *      hook on img_block_convert puts our curve in, in these passes only;
 *   6. encodes the picture for each call of the camera's retry loop (ucMode 21), then frees.
 * If any step before the encode fails, the shot is the camera's own: the raw frame is untouched.
 * The texture is 0..63 with a mean of 25.7, so the picture gets brighter by 13 of 255 at 0x80.
 *
 * FILMFX.LOG is written after 15 s without a still, once the JPEG heap is empty (at the latest after
 * 40 s): the camera's own card writes are not safe against ours (camera test 25).
 */
#include <oly.h>
#include <log.h>

#include "grainmix.h"

#define GM_CTRL 0x6047D0B0u		/* the stills JPEG's IMG_CTRL (FUN_6f59f239) */
#define GM_WH (3024u << 16 | 4032u)
#define GM_FLAGS_OK 0x00800000u		/* the one flag plain P shots have */
#define GM_TOO_BIG 0x2D70u		/* and 0x2D71: FUN_6f1ede17 runs the pass again */
#define GM_HEAP_SEM 0x6F1AC6ECu		/* s16, as FUN_6f204720 reads it */
#define GM_IMG_SEM 0x6F1AC6EEu		/* s16, as img_exec reads it: one pass at a time */
#define GM_HEAP_USED 0x603F7C84u	/* 16 bytes, one per block */
#define GM_HEAP_LOW 0xAA53BAE0u
#define GM_HEAP_END (GM_HEAP_LOW + 16u * 0x278C00u)
#define GM_QUIET_US 15000000u
#define GM_QUIET_MAX_US 40000000u

struct gm_state gm_st;

/* Brightness 0..255 to 0..1023: x - 12.9, eased back to white from 190 up. Constant: the camera loads a
 * curve again only when its address changes (FUN_6f1f5b0f). */
const uint16_t gm_level[256] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 8,
	12, 16, 20, 24, 28, 32, 37, 41, 45, 49, 53, 57, 61, 65, 69, 73,
	77, 81, 85, 89, 93, 97, 101, 105, 109, 113, 117, 121, 125, 129, 133, 137,
	141, 145, 149, 153, 157, 161, 165, 169, 173, 177, 181, 185, 189, 193, 197, 201,
	205, 209, 213, 217, 221, 225, 229, 233, 237, 241, 245, 249, 253, 257, 261, 265,
	269, 273, 277, 281, 285, 289, 293, 297, 301, 305, 309, 313, 317, 321, 325, 329,
	333, 337, 341, 345, 349, 353, 357, 361, 365, 369, 373, 378, 382, 386, 390, 394,
	398, 402, 406, 410, 414, 418, 422, 426, 430, 434, 438, 442, 446, 450, 454, 458,
	462, 466, 470, 474, 478, 482, 486, 490, 494, 498, 502, 506, 510, 514, 518, 522,
	526, 530, 534, 538, 542, 546, 550, 554, 558, 562, 566, 570, 574, 578, 582, 586,
	590, 594, 598, 602, 606, 610, 614, 618, 622, 626, 630, 634, 638, 642, 646, 650,
	654, 658, 662, 666, 670, 674, 678, 682, 686, 690, 694, 698, 702, 706, 710, 715,
	719, 723, 727, 731, 736, 740, 745, 749, 754, 759, 763, 768, 773, 778, 783, 787,
	792, 797, 802, 807, 813, 818, 823, 828, 833, 838, 843, 849, 854, 859, 864, 869,
	875, 880, 885, 890, 895, 900, 906, 911, 916, 921, 926, 931, 936, 941, 946, 951,
	956, 961, 965, 970, 975, 980, 984, 989, 993, 998, 1002, 1006, 1011, 1015, 1019, 1023,
};

static uint32_t gm_heap_map(void)
{
	uint32_t map = 0;

	for (unsigned int i = 0; i < 16; i++)
		if (oly_rd8(GM_HEAP_USED + i))
			map |= 1u << i;
	return map;
}

bool gm_heap_idle(void)
{
	return gm_heap_map() == 0;
}

/* FUN_6f204720 without its wait: 0 when there is no run of blocks long enough. */
static uint32_t gm_take(void)
{
	int sem = *(volatile int16_t *)GM_HEAP_SEM;
	uint32_t a;

	if (fw_sem_wait(sem, -1))
		return 0;
	a = fw_jpeg_heap_find(GM_BLOCKS);
	fw_sem_signal(sem);
	if (a && (a < GM_HEAP_LOW || a > GM_HEAP_END - GM_BLOCKS)) {
		fw_jpeg_heap_free(a);
		return 0;
	}
	return a;
}

static void gm_drop(void)
{
	uint32_t a = gm_st.picture;

	gm_st.picture = 0;
	if (a)
		fw_jpeg_heap_free(a);
}

static void gm_set8(uint8_t *c, unsigned int at, unsigned int v)
{
	c[at] = (uint8_t)v;
}

static void gm_set16(uint8_t *c, unsigned int at, unsigned int v)
{
	*(uint16_t *)(c + at) = (uint16_t)v;
}

/*
 * Our short passes in a row. Through img_exec each one also waited about 15 ms (test 83, against one full
 * pass in test 80), most likely for a live view pass that was let in between. So the semaphore is held over
 * several, and given up after GM_HOLD_US, less than the camera's own stills passes take.
 */
static unsigned int gm_hold(void)
{
	uint32_t t = OLY_TIMER_NOW();

	if (gm_st.held)
		return 0;
	if (fw_sem_wait(*(volatile int16_t *)GM_IMG_SEM, -1))
		return 0xFFFE;
	gm_st.held = 1;
	gm_st.held_since = OLY_TIMER_NOW();
	if (gm_st.time) {
		gm_st.time->waits++;
		gm_st.time->wait_us += OLY_TIMER_ELAPSED(t, gm_st.held_since);
	}
	return 0;
}

static void gm_release(void)
{
	if (gm_st.held) {
		gm_st.held = 0;
		fw_sem_signal(*(volatile int16_t *)GM_IMG_SEM);
	}
}

/* img_exec, for a pass of ours while we hold its semaphore */
static unsigned int gm_pass(void *ctrl)
{
	const volatile uint32_t *cancel = ((const volatile uint32_t **)ctrl)[0x38 / 4];
	uint32_t t = OLY_TIMER_NOW(), took;
	unsigned int r;

	if (cancel && *cancel)
		return 0x2D10;
	r = (uint16_t)fw_img_pass(ctrl);
	took = OLY_TIMER_ELAPSED(t, OLY_TIMER_NOW());
	if (gm_st.time) {
		gm_st.time->us += took;
		if (took > gm_st.time->longest)
			gm_st.time->longest = took;
	}
	return r;
}

static void gm_breathe(void)
{
	if (OLY_TIMER_ELAPSED(gm_st.held_since, OLY_TIMER_NOW()) > GM_HOLD_US)
		gm_release();
}

static unsigned int gm_develop(const uint32_t *ctrl)
{
	uint32_t *w = gm_st.sub;

	for (unsigned int i = 0; i < GM_CTRL_WORDS; i++)
		w[i] = ctrl[i];
	w[0x10 / 4] = gm_st.image;
	gm_set8((uint8_t *)w, 0x9B, 4);
	return OLY_ORIG(img_exec)(w);
}

static unsigned int gm_encode(uint32_t *ctrl)
{
	uint32_t *w = gm_st.sub, had_size, had_status;
	uint8_t *c = (uint8_t *)w;
	unsigned int r;

	for (unsigned int i = 0; i < GM_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = gm_st.image;
	w[0x1C / 4] = ctrl[0x1C / 4];
	w[0x2C / 4] = had_size = ctrl[0x2C / 4];	/* the budget; the JPEG's size after the pass */
	w[0x38 / 4] = ctrl[0x38 / 4];			/* points at the cancel word */
	w[0x3C / 4] = ctrl[0x3C / 4];
	had_status = w[0x44 / 4] = ctrl[0x44 / 4];
	gm_set16(c, 0x46, 4032);
	gm_set16(c, 0x48, 4032);
	gm_set16(c, 0x4A, 3024);
	gm_set16(c, 0x4E, 4032);
	gm_set16(c, 0x50, 3024);
	gm_set16(c, 0x52, 2016);
	gm_set16(c, 0x54, 1512);
	w[0x68 / 4] = GM_WH;
	w[0x74 / 4] = GM_WH;
	gm_set16(c, 0x8A, 100);
	gm_set16(c, 0x8C, *(uint16_t *)((uint8_t *)ctrl + 0x8C));
	/* 3 on a normal still's first call, which only measures and returns 0x2D70, then 1 */
	gm_set8(c, 0x8E, ((uint8_t *)ctrl)[0x8E]);
	gm_set8(c, 0x8F, 4);
	gm_set8(c, 0x9B, 21);
	r = OLY_ORIG(img_exec)(w);
	if (w[0x2C / 4] != had_size)
		ctrl[0x2C / 4] = w[0x2C / 4];
	/* the status half only: +0x46 beside it is the input's width */
	if ((uint16_t)w[0x44 / 4] != (uint16_t)had_status)
		*(uint16_t *)((uint8_t *)ctrl + 0x44) = (uint16_t)w[0x44 / 4];
	return r;
}

/* One band through the camera's convert pass, in the size it has: FUN_6f5a026d's ctrl for a colour picture. */
static unsigned int gm_convert(const uint32_t *ctrl, uint32_t in, uint32_t out, unsigned int rows)
{
	uint32_t *w = gm_st.sub;
	uint8_t *c = (uint8_t *)w;

	for (unsigned int i = 0; i < GM_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = in;
	w[0x10 / 4] = out;
	w[0x34 / 4] = 0x20000000u;	/* puts the colour unit, and so the curve, in the route */
	w[0x38 / 4] = ctrl[0x38 / 4];
	w[0x3C / 4] = ctrl[0x3C / 4];
	gm_set16(c, 0x46, 4032);
	gm_set16(c, 0x48, 4032);
	gm_set16(c, 0x4A, rows);
	gm_set16(c, 0x4E, 4032);
	gm_set16(c, 0x50, rows);
	gm_set16(c, 0x52, 2016);
	gm_set16(c, 0x54, rows / 2);
	w[0x68 / 4] = w[0x74 / 4] = (uint32_t)rows << 16 | 4032u;
	gm_set16(c, 0x8A, 100);
	gm_set8(c, 0x9B, 23);
	return gm_pass(w);
}

/* Our curve, in our convert passes only (img_exec hands the caller's ctrl on), and no sharpening of the
   grain: the block still has the develop's. */
static void gm_block(void *blk, void *ctrl)
{
	uint32_t *b = blk;

	OLY_ORIG(img_block_convert)(blk, ctrl);
	if (ctrl != gm_st.sub || ((uint8_t *)ctrl)[0x9B] != 23)
		return;
	if (!gm_st.bands++)
		gm_st.sharp = b[0x4C / 4];
	b[0x4C / 4] = 0;
	b[0xE0 / 4] = (uint32_t)gm_level;
}
OLY_HOOK(img_block_convert, gm_block);

static unsigned int gm_random(unsigned int below)
{
	gm_st.random = gm_st.random * 1664525u + 1013904223u;
	return (gm_st.random >> 8) % below;
}

/*
 * The strip: brightness from the texture, colour 0, because the mix adds plain bytes (test 80). Whole
 * words, as FUN_6f59d1dd does it: the memory is uncached. Only the source is read by way of the cache
 * (twice as fast, test 32): flushed first, for the last shot's lines are still there, and never written.
 * False when a byte is not the texture's.
 */
static bool gm_widen(uint32_t source, uint32_t strip)
{
	volatile uint32_t *to = (volatile uint32_t *)strip;
	uint32_t seen = 0;

	source -= 0x40000000u;		/* 0xA... to its cached address, 0x6... */
	oly_dcache_flush();
	for (unsigned int row = 0; row < GM_STRIP_ROWS; row++) {
		const volatile uint32_t *from =
			(const volatile uint32_t *)source + gm_random((GM_SOURCE - 4032u) / 4 + 1);

		for (unsigned int i = 0; i < 4032u / 4; i++) {
			uint32_t v = *from++;

			seen |= v;
			*to++ = (v & 0xFF) | (v & 0xFF00) << 8;
			*to++ = (v >> 16 & 0xFF) | (v >> 24) << 16;
		}
	}
	return !(seen & 0xC0C0C0C0u);
}

/* The mix's arithmetic, seen on the camera: both sides of a seam, the last row, and a few between. */
static const struct {
	uint16_t row, x;
} gm_at[GM_SAMPLES] = {
	{ 0, 0 }, { 143, 1000 }, { 144, 1000 }, { 800, 2016 },
	{ 1512, 3000 }, { 2100, 600 }, { 2600, 1200 }, { 3023, 4030 },
};

static void gm_sample(struct gm_shot *s, unsigned int which)
{
	for (unsigned int i = 0; s && i < GM_SAMPLES; i++) {
		uint32_t row = gm_at[i].row, x = gm_at[i].x * 2u;

		s->sample[i][which] = oly_rd32(gm_st.image + row * GM_ROW + x);
		if (which == 2)
			s->sample[i][1] = oly_rd32(gm_st.picture +
				gm_st.start[row / GM_MIX_ROWS] + row % GM_MIX_ROWS * GM_ROW + x);
	}
}

/* Develop, texture, mix, curve. 0, or the step that failed, with its status. */
static unsigned int gm_make(uint32_t *ctrl, struct gm_shot *s, unsigned int weight, bool wide,
			    unsigned int *status)
{
	uint32_t strip = gm_st.picture, source = strip + GM_STRIP;
	uint32_t flash = GM_TEXTURE + gm_random((GM_TEXTURE_SIZE - GM_SOURCE) / 512u + 1) * 512u;
	uint32_t t = OLY_TIMER_NOW(), t1;
	struct gm_mix *m = &gm_st.mix;
	bool ok;

	gm_st.image = gm_st.picture + GM_SHIFT;
	*status = gm_develop(ctrl);
	t1 = OLY_TIMER_NOW();
	if (s)
		s->develop_us = OLY_TIMER_ELAPSED(t, t1);
	if (*status)
		return GM_DEVELOP;
	gm_sample(s, 0);

	t = OLY_TIMER_NOW();
	*status = (uint16_t)fw_flash_read(source, flash, GM_SOURCE, 0x101);
	t1 = OLY_TIMER_NOW();
	if (s) {
		s->load_us = OLY_TIMER_ELAPSED(t, t1);
		s->flash = flash;
		s->source = oly_rd32(source);
	}
	if (*status)
		return GM_LOAD;
	ok = gm_widen(source, strip);
	t = OLY_TIMER_NOW();
	if (s)
		s->widen_us = OLY_TIMER_ELAPSED(t1, t);
	if (!ok)
		return GM_CHECK;

	gm_st.time = s ? &s->mixes : 0;
	for (unsigned int i = 0; i < GM_PASSES; i++) {
		/* in steps of 0x100 bytes: the camera's own second inputs are aligned well */
		gm_st.start[i] = gm_random((GM_STRIP_ROWS - GM_MIX_ROWS) * GM_ROW / 0x100u + 1) * 0x100u;
		m->in1 = m->out = gm_st.image + i * GM_MIX_ROWS * GM_ROW;
		m->in2 = strip + gm_st.start[i];
		m->cancel = ctrl[0x38 / 4];
		m->w = m->w2 = 4032;
		m->h = m->h2 = GM_MIX_ROWS;
		m->weight1 = 0x100;
		m->weight2 = (uint16_t)weight;
		m->code = 0x10;
		m->kind = wide;		/* 0: 8064 bytes a row; 1: 4032 pixels of `code` bits */
		*status = gm_hold();
		if (!*status)
			*status = (uint16_t)fw_img_mix(m);	/* comes back to gm_exec */
		if (*status)
			return GM_MIX;
		gm_breathe();
	}
	gm_release();
	t1 = OLY_TIMER_NOW();
	if (s)
		s->mix_us = OLY_TIMER_ELAPSED(t, t1);
	gm_sample(s, 2);

	t = OLY_TIMER_NOW();
	gm_st.bands = 0;
	gm_st.time = s ? &s->curves : 0;
	for (unsigned int i = 0; i < GM_CURVES; i++) {
		uint32_t band = i * GM_CURVE_ROWS * GM_ROW;

		*status = gm_hold();
		if (!*status)
			*status = gm_convert(ctrl, gm_st.image + band, gm_st.picture + band,
					     GM_CURVE_ROWS);
		if (!*status && gm_st.bands != i + 1)
			*status = 0xFFFF;	/* the route had no curve */
		if (*status)
			return GM_CURVE;
		gm_breathe();
	}
	gm_release();
	gm_st.image = gm_st.picture;
	t1 = OLY_TIMER_NOW();
	if (s) {
		s->curve_us = OLY_TIMER_ELAPSED(t, t1);
		s->sharp = gm_st.sharp;
	}
	gm_sample(s, 3);
	return 0;
}

static void gm_begin(uint32_t *ctrl, struct gm_shot *s)
{
	static const uint16_t weights[3] = { 0, 0x80, 0x80 };
	uint32_t heap = gm_heap_map();
	unsigned int status = 0, step = 0, weight = 0, turn = 0;

	gm_drop();		/* never held here; a leaked buffer would starve the camera */
	gm_st.began = OLY_TIMER_NOW();
	gm_st.calls = 0;
	gm_st.active = 1;
	gm_st.route = GM_STOCK;
	if (s) {
		uint32_t *w = (uint32_t *)s;

		for (unsigned int i = 0; i < sizeof(*s) / 4; i++)
			w[i] = 0;
	}
	if (ctrl[0x68 / 4] != GM_WH || ctrl[0x74 / 4] != GM_WH || (ctrl[0x34 / 4] & ~GM_FLAGS_OK)) {
		gm_st.route = GM_OTHER;
	} else {
		turn = gm_st.seen++ % 3;
		weight = weights[turn];
		if (weight) {
			gm_st.route = GM_NO_ROOM;
			gm_st.picture = gm_take();
		}
		if (gm_st.picture) {
			step = gm_make(ctrl, s, weight, turn == 2, &status);
			gm_release();		/* a step that failed */
			gm_st.time = 0;
			gm_st.route = step ? GM_FAILED : GM_GRAIN;
		}
	}
	if (s) {
		s->in = ctrl[0];
		s->jpeg = ctrl[0x1C / 4];
		s->picture = gm_st.picture;
		s->flags = ctrl[0x34 / 4];
		s->wh = ctrl[0x68 / 4];
		s->heap = heap;
		s->weight = (uint16_t)weight;
		s->wide = turn == 2;
		s->fail_step = (uint8_t)step;
		s->fail_status = (uint16_t)status;
		s->route = gm_st.route;
		s->first_mode = ((uint8_t *)ctrl)[0x9B];
	}
	if (gm_st.route == GM_FAILED)
		gm_drop();
}

static unsigned int gm_exec(void *p)
{
	uint32_t *ctrl = p, t0, took;
	uint8_t mode = ((uint8_t *)p)[0x9B];
	struct gm_shot *s = 0;
	unsigned int r;

	/* our mix, on its way through img_mix */
	if (gm_st.held && mode == 24 && ctrl[0] - gm_st.image < GM_PICTURE)
		return gm_pass(p);
	if ((uint32_t)p != GM_CTRL || mode > 1)
		return OLY_ORIG(img_exec)(p);

	/* one task makes the stills, one at a time: no lock */
	if (!gm_st.active) {
		if (gm_st.shots < GM_SHOTS)
			s = &gm_st.shot[gm_st.shots];
		else
			gm_st.dropped++;
		gm_begin(ctrl, s);
	} else if (gm_st.shots < GM_SHOTS) {
		s = &gm_st.shot[gm_st.shots];
	}

	t0 = OLY_TIMER_NOW();
	r = gm_st.route == GM_GRAIN ? gm_encode(ctrl) : OLY_ORIG(img_exec)(p);
	took = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	if (s) {
		s->encode_us += took;
		if (gm_st.calls < GM_CALLS_MAX)
			s->status[gm_st.calls] = (uint16_t)r;
		s->calls = gm_st.calls + 1;
		s->bytes = ctrl[0x2C / 4];
		s->quality = *(uint16_t *)((uint8_t *)p + 0x8C);
		s->wall_us = OLY_TIMER_ELAPSED(gm_st.began, OLY_TIMER_NOW());
	}
	gm_st.calls++;
	/* FUN_6f1ede17: again after 0x2D70 on the first call, after 0x2D71 on any, 10 calls in all */
	if (!(r == GM_TOO_BIG + 1 || (r == GM_TOO_BIG && gm_st.calls == 1)) ||
	    gm_st.calls >= GM_CALLS_MAX) {
		gm_drop();
		gm_st.active = 0;
		if (s)
			gm_st.shots++;
	}
	gm_st.last = OLY_TIMER_NOW();
	return r;
}
OLY_HOOK(img_exec, gm_exec);

void gm_report(void)
{
	static const char *const route[] = { "stock", "grain", "no room", "failed", "other" };

	for (uint32_t i = 0; i < gm_st.shots; i++) {
		const struct gm_shot *s = &gm_st.shot[i];

		oly_log("shot %u %s weight %02x wide %u", i, route[s->route], s->weight, s->wide);
		oly_log("  develop %u us load %u us widen %u us", s->develop_us, s->load_us, s->widen_us);
		oly_log("  mix %u us encode %u us in all %u us", s->mix_us, s->encode_us, s->wall_us);
		if (s->curve_us)
			oly_log("  curve %u us, sharpening was %08x", s->curve_us, s->sharp);
		for (unsigned int k = 0; k < 2 && s->curve_us; k++) {
			const struct gm_time *m = k ? &s->curves : &s->mixes;

			oly_log("  %s passes %u us, longest %u us", k ? "curve" : "mix", m->us, m->longest);
			oly_log("    waited %u times, %u us", m->waits, m->wait_us);
		}
		oly_log("  raw %08x picture %08x heap %04x mode %u", s->in, s->picture, s->heap,
			s->first_mode);
		oly_log("  jpeg %08x %u bytes quality %u calls %u", s->jpeg, s->bytes, s->quality,
			s->calls);
		oly_log("  size %08x flags %08x failed step %u status %04x", s->wh, s->flags, s->fail_step,
			s->fail_status);
		for (unsigned int k = 0; k < s->calls && k < GM_CALLS_MAX; k++)
			if (s->status[k])
				oly_log("  call %u status %04x", k, s->status[k]);
		if (s->flash)
			oly_log("  texture %08x starts %08x", s->flash, s->source);
		for (unsigned int k = 0; k < GM_SAMPLES && s->route == GM_GRAIN; k++)
			oly_log("  at %u picture %08x texture %08x mixed %08x", k, s->sample[k][0],
				s->sample[k][1], s->sample[k][2]);
		for (unsigned int k = 0; k < GM_SAMPLES && s->curve_us; k++)
			oly_log("  at %u after the curve %08x", k, s->sample[k][3]);
	}
	oly_log("report done: %u shots, %u dropped, heap now %04x", gm_st.shots, gm_st.dropped,
		gm_heap_map());
	gm_st.shots = gm_st.dropped = 0;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	uint32_t quiet;
	int r;

	oly_log_start();
	oly_log("grainmix: loaded at %08x, %u bytes", load_base, image_size);
	r = oly_hook_install(&oly_hook_img_block_convert);
	oly_log("hook img_block_convert install %d", r);
	if (r) {
		oly_log_flush();
		return;
	}
	r = oly_hook_install(&oly_hook_img_exec);
	oly_log("hook img_exec install %d", r);
	oly_log_flush();
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (!gm_st.shots || gm_st.active)
			continue;
		quiet = OLY_TIMER_ELAPSED(gm_st.last, OLY_TIMER_NOW());
		if (quiet > GM_QUIET_MAX_US || (quiet > GM_QUIET_US && gm_heap_idle()))
			gm_report();
	}
}
