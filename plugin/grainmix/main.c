/*
 * grainmix: colour stills with the camera's own grain texture (the one Grainy Film adds), at three
 * strengths. A card diagnostic (FILMDEV.BIN), not in the firmware image. Built on plugin/memshot,
 * whose route passed camera test 81.
 *
 * Counted from switching on, shots go: the camera's own, weight 0x20, 0x40, 0x80, the camera's own...
 * For a shot with grain, the hook on img_exec
 *   1. takes 10 blocks of the JPEG heap without waiting (memshot says why); no room: camera's own;
 *   2. develops the raw frame there (ucMode 4);
 *   3. reads 241,152 bytes of the texture from flash into the space left behind the picture, and
 *      makes a strip of 160 picture rows from it, each row from a random place;
 *   4. mixes the strip into the picture in place, 144 rows a pass (img_mix, the camera's ucMode 24),
 *      starting each pass at a random place in the strip, so that no repeat shows;
 *   5. encodes the picture for each call of the camera's retry loop (ucMode 21), then frees.
 * If any step before the encode fails, the shot is the camera's own: the raw frame is untouched.
 * The texture is 0..63 with a mean of 25.7, so the picture gets brighter by 3, 6 or 13 of 255.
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
#define GM_HEAP_USED 0x603F7C84u	/* 16 bytes, one per block */
#define GM_HEAP_LOW 0xAA53BAE0u
#define GM_HEAP_END (GM_HEAP_LOW + 16u * 0x278C00u)
#define GM_QUIET_US 15000000u
#define GM_QUIET_MAX_US 40000000u

struct gm_state gm_st;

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

static unsigned int gm_develop(const uint32_t *ctrl)
{
	uint32_t *w = gm_st.sub;

	for (unsigned int i = 0; i < GM_CTRL_WORDS; i++)
		w[i] = ctrl[i];
	w[0x10 / 4] = gm_st.picture;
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
	w[0] = gm_st.picture;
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

static unsigned int gm_random(unsigned int below)
{
	gm_st.random = gm_st.random * 1664525u + 1013904223u;
	return (gm_st.random >> 8) % below;
}

/*
 * The strip: brightness from the texture, colour 0, because the mix adds plain bytes (test 80). Whole
 * words, as FUN_6f59d1dd does it: the memory is uncached. False when a byte is not the texture's.
 */
static bool gm_widen(uint32_t source, uint32_t strip)
{
	volatile uint32_t *to = (volatile uint32_t *)strip;
	uint32_t seen = 0;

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

		s->sample[i][which] = oly_rd32(gm_st.picture + row * GM_ROW + x);
		if (which == 2)
			s->sample[i][1] = oly_rd32(gm_st.picture + GM_PICTURE +
				gm_st.start[row / GM_MIX_ROWS] + row % GM_MIX_ROWS * GM_ROW + x);
	}
}

/* Develop, texture, mix. 0, or the step that failed, with its status. */
static unsigned int gm_make(uint32_t *ctrl, struct gm_shot *s, unsigned int weight, unsigned int *status)
{
	uint32_t strip = gm_st.picture + GM_PICTURE, source = strip + GM_STRIP;
	uint32_t flash = GM_TEXTURE + gm_random((GM_TEXTURE_SIZE - GM_SOURCE) / 512u + 1) * 512u;
	uint32_t t = OLY_TIMER_NOW(), t1;
	struct gm_mix *m = &gm_st.mix;
	bool ok;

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

	for (unsigned int i = 0; i < GM_PASSES; i++) {
		/* in steps of 0x100 bytes: the camera's own second inputs are aligned well */
		gm_st.start[i] = gm_random((GM_STRIP_ROWS - GM_MIX_ROWS) * GM_ROW / 0x100u + 1) * 0x100u;
		m->in1 = m->out = gm_st.picture + i * GM_MIX_ROWS * GM_ROW;
		m->in2 = strip + gm_st.start[i];
		m->cancel = ctrl[0x38 / 4];
		m->w = m->w2 = 4032;
		m->h = m->h2 = GM_MIX_ROWS;
		m->weight1 = 0x100;
		m->weight2 = (uint16_t)weight;
		m->code = 0x10;
		m->kind = 0;
		*status = (uint16_t)fw_img_mix(m);
		if (*status)
			return GM_MIX;
	}
	t1 = OLY_TIMER_NOW();
	if (s)
		s->mix_us = OLY_TIMER_ELAPSED(t, t1);
	gm_sample(s, 2);
	return 0;
}

static void gm_begin(uint32_t *ctrl, struct gm_shot *s)
{
	static const uint16_t weights[4] = { 0, 0x20, 0x40, 0x80 };
	uint32_t heap = gm_heap_map();
	unsigned int status = 0, step = 0, weight = 0;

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
		weight = weights[gm_st.seen++ % 4];
		if (weight) {
			gm_st.route = GM_NO_ROOM;
			gm_st.picture = gm_take();
		}
		if (gm_st.picture) {
			step = gm_make(ctrl, s, weight, &status);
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

		oly_log("shot %u %s weight %02x", i, route[s->route], s->weight);
		oly_log("  develop %u us load %u us widen %u us", s->develop_us, s->load_us, s->widen_us);
		oly_log("  mix %u us encode %u us in all %u us", s->mix_us, s->encode_us, s->wall_us);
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
