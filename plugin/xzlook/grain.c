/*
 * The camera's own grain texture (the one its Grainy Film filter adds) on the XZ-1's stills: plugin/filmlook/grain.c, the
 * E-P2's, with the XZ-1's sizes and addresses (docs/notes/xz1/README.md, Grain). For a still with grain, the hook on img_exec
 *   1. takes 7 blocks of the JPEG heap without waiting, or, when there is no such run (RAW + JPEG taken fast, camera test 10),
 *      two raw frames side by side that no shot is using;
 *   2. develops the raw frame there (ucMode 4);
 *   3. reads 241,152 bytes of the texture from flash into the space left before the picture, and makes a strip of 84
 *      picture rows from it, each row from a random place;
 *   4. mixes the strip into the picture in place, 72 rows a pass (img_mix, the camera's ucMode 24), starting each pass at a
 *      random place in the strip, so that no repeat shows;
 *   5. runs the picture through the camera's convert pass (ucMode 23) in 6 bands from the top, each written GR_SHIFT
 *      bytes lower, over the strip; the hook on img_block_convert gives these passes a curve that takes the texture's mean
 *      brightness off again;
 *   6. encodes the picture for each call of the camera's retry loop (ucMode 21), then frees.
 * Whatever does not fit (no room; other sizes; ISO above 800; a step that fails) is the camera's own shot: the raw frame is
 * untouched.
 *
 * Not as on the E-P2: the stills IMG_CTRL is on the task's stack, so a still is known by its mode and size (the preview in a
 * RAW is made in the same modes, 3200 x 2400); and the camera counts the free raw frames, not the taken ones.
 */
#include <oly.h>
#include "log.h"
#include "grain.h"

#define GR_WH (GR_H << 16 | GR_W)
#define GR_FLAGS_OK 0x00800000u		/* the one flag plain P shots have; 0x80000000 above ISO 800 */
#define GR_TOO_BIG 0x2D70u		/* and 0x2D71: FUN_6ed3657e runs the pass again */
#define GR_HEAP_SEM 0x6ECF7ABCu		/* s16, as FUN_6ed4d573 reads it */
#define GR_IMG_SEM 0x6ECF7ABEu		/* s16, as img_exec reads it: one pass at a time */
#define GR_HEAP_USED 0x60874E24u	/* 16 bytes, one per block */
#define GR_HEAP_LOW 0xA8D1DD00u
#define GR_HEAP_END (GR_HEAP_LOW + 16u * GR_HEAP_BLOCK)
/* The sensor's raw frames: class 0 of the camera's buffers (FUN_6ed4cdbe). FUN_6ed4da59 takes the lowest free one,
   FUN_6ed4e407 gives it back; the shutter's calls (FUN_6ed64939, FUN_6ed64a74) hold the semaphore. */
#define GR_FRAME_SEM 0x6ECF7AD2u	/* s16 */
#define GR_FRAMES 8u
#define GR_FRAME_LOW 0xA1121D00u
#define GR_FRAME_SIZE 0xF7F800u
#define GR_FRAME_USED 0x60874608u	/* 8 bytes, one per frame */
#define GR_FRAME_FREE 0x60874610u	/* u8, how many are free */
#define GR_FRAMES_OURS 4u		/* only of the first four: the art filters' pool lies in the others and marks them itself */
#define GR_FRAMES_LEFT 5u		/* with fewer free than this, the shutter needs them */
_Static_assert(GR_BLOCKS <= 2 * GR_FRAME_SIZE, "the picture and its texture fit two frames");
#define GR_QUIET_US 30000000u
#define GR_QUIET_MAX_US 60000000u

struct grain_state gr_st;

#include "../filmlook/grain_curves.h"

static uint32_t gr_heap_map(void)
{
	uint32_t map = 0;

	for (unsigned int i = 0; i < 16; i++)
		if (oly_rd8(GR_HEAP_USED + i))
			map |= 1u << i;
	return map;
}

/* FUN_6ed4d573 without its wait: 0 when there is no run of blocks long enough. */
static uint32_t gr_take(void)
{
	int sem = *(volatile int16_t *)GR_HEAP_SEM;
	uint32_t a;

	if (fw_sem_wait(sem, -1))
		return 0;
	a = fw_jpeg_heap_find(GR_BLOCKS);
	fw_sem_signal(sem);
	if (a && (a < GR_HEAP_LOW || a > GR_HEAP_END - GR_BLOCKS)) {
		fw_jpeg_heap_free(a);
		return 0;
	}
	return a;
}

static unsigned int gr_frame_map(void)
{
	unsigned int map = 0;

	for (unsigned int i = 0; i < GR_FRAMES; i++)
		if (oly_rd8(GR_FRAME_USED + i))
			map |= 1u << i;
	return map;
}

/* Marks our pair taken or free, as the camera's own two functions do; the frame semaphore is held. */
static void gr_mark(unsigned int first, unsigned int taken)
{
	uint32_t psw = oly_irq_save();

	*(volatile uint8_t *)(GR_FRAME_USED + first) = (uint8_t)taken;
	*(volatile uint8_t *)(GR_FRAME_USED + first + 1) = (uint8_t)taken;
	*(volatile uint8_t *)GR_FRAME_FREE += taken ? -2 : 2;
	oly_irq_restore(psw);
}

/* The same memory has other names (classes 2, 4, 8, 0xA, 0xB, 0xC and 0x16, for other modes) with free counts of their
   own: a bit for each that is in use. */
static uint8_t gr_other_classes(void)
{
	static const struct { uint32_t at; uint8_t all; } c[] = {
		{ 0x60874825u, 0x43 }, { 0x60874A07u, 1 }, { 0x60874A25u, 3 }, { 0x60874A55u, 3 },
		{ 0x60874A6Du, 3 }, { 0x60874AACu, 4 }, { 0x60874B15u, 3 },
	};
	unsigned int map = 0;

	for (unsigned int i = 0; i < sizeof(c) / sizeof(c[0]); i++)
		if (oly_rd8(c[i].at) != c[i].all)
			map |= 1u << i;
	return (uint8_t)map;
}

/*
 * Two raw frames side by side, marked taken so that the shutter goes round them; never waits for one. Only while this
 * still's raw is itself a marked frame and nobody uses the memory by another name do the 8 marks tell who is where.
 */
static uint32_t gr_take_frames(uint32_t raw)
{
	int sem = *(volatile int16_t *)GR_FRAME_SEM;
	unsigned int own = (raw - GR_FRAME_LOW) / GR_FRAME_SIZE, map, i;

	if (own >= GR_FRAMES || raw != GR_FRAME_LOW + own * GR_FRAME_SIZE || fw_sem_wait(sem, -1))
		return 0;
	map = gr_frame_map();
	gr_st.frames = (uint8_t)map;
	gr_st.others = gr_other_classes();
	if ((map >> own & 1) && !gr_st.others && oly_rd8(GR_FRAME_FREE) >= GR_FRAMES_LEFT)
		for (i = 0; i + 1 < GR_FRAMES_OURS; i++)
			if (!(map >> i & 3)) {
				gr_mark(i, 1);
				gr_st.frame = (uint8_t)(i + 1);
				break;
			}
	gr_st.frames_held = (uint8_t)gr_frame_map();
	fw_sem_signal(sem);
	return gr_st.frame ? GR_FRAME_LOW + (gr_st.frame - 1u) * GR_FRAME_SIZE : 0;
}

static void gr_drop(void)
{
	uint32_t a = gr_st.picture;
	unsigned int frame = gr_st.frame;

	gr_st.picture = 0;
	gr_st.frame = 0;
	if (frame) {
		int sem = *(volatile int16_t *)GR_FRAME_SEM;
		int r = fw_sem_wait(sem, -1);

		gr_mark(frame - 1, 0);
		if (!r)
			fw_sem_signal(sem);
	} else if (a) {
		fw_jpeg_heap_free(a);
	}
}

static void gr_set8(uint8_t *c, unsigned int at, unsigned int v)
{
	c[at] = (uint8_t)v;
}

static void gr_set16(uint8_t *c, unsigned int at, unsigned int v)
{
	*(uint16_t *)(c + at) = (uint16_t)v;
}

/*
 * Our short passes in a row. Through img_exec each one also waited about 15 ms, most likely for a live view
 * pass that was let in between (tests 83 and 84). So the semaphore is held over several, and given up after
 * GR_HOLD_US, less than the camera's own stills passes take.
 */
static unsigned int gr_hold(void)
{
	if (gr_st.held)
		return 0;
	if (fw_sem_wait(*(volatile int16_t *)GR_IMG_SEM, -1))
		return 0xFFFE;
	gr_st.held = 1;
	gr_st.held_since = OLY_TIMER_NOW();
	return 0;
}

static void gr_release(void)
{
	if (gr_st.held) {
		gr_st.held = 0;
		fw_sem_signal(*(volatile int16_t *)GR_IMG_SEM);
	}
}

/* img_exec, for a pass of ours while we hold its semaphore */
static unsigned int gr_pass(void *ctrl)
{
	const volatile uint32_t *cancel = ((const volatile uint32_t **)ctrl)[0x38 / 4];

	if (cancel && *cancel)
		return 0x2D10;
	return (uint16_t)fw_img_pass(ctrl);
}

static void gr_breathe(void)
{
	if (OLY_TIMER_ELAPSED(gr_st.held_since, OLY_TIMER_NOW()) > GR_HOLD_US)
		gr_release();
}

bool grain_own(const void *ctrl)
{
	return ctrl == gr_st.sub;
}

static unsigned int gr_develop(const uint32_t *ctrl)
{
	uint32_t *w = gr_st.sub;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = ctrl[i];
	w[0x10 / 4] = gr_st.image;
	gr_set8((uint8_t *)w, 0x9B, 4);
	return OLY_ORIG(img_exec)(w);
}

static unsigned int gr_encode(uint32_t *ctrl)
{
	uint32_t *w = gr_st.sub, had_size, had_status;
	uint8_t *c = (uint8_t *)w;
	unsigned int r;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = gr_st.image;
	w[0x1C / 4] = ctrl[0x1C / 4];
	w[0x2C / 4] = had_size = ctrl[0x2C / 4];	/* the budget; the JPEG's size after the pass */
	w[0x38 / 4] = ctrl[0x38 / 4];			/* points at the cancel word */
	w[0x3C / 4] = ctrl[0x3C / 4];
	had_status = w[0x44 / 4] = ctrl[0x44 / 4];
	gr_set16(c, 0x46, GR_W);
	gr_set16(c, 0x48, GR_W);
	gr_set16(c, 0x4A, GR_H);
	gr_set16(c, 0x4E, GR_W);
	gr_set16(c, 0x50, GR_H);
	gr_set16(c, 0x52, GR_W / 2);
	gr_set16(c, 0x54, GR_H / 2);
	w[0x68 / 4] = GR_WH;
	w[0x74 / 4] = GR_WH;
	gr_set16(c, 0x8A, 100);
	gr_set16(c, 0x8C, *(uint16_t *)((uint8_t *)ctrl + 0x8C));
	/* 3 on a normal still's first call, which only measures and returns 0x2D70, then 1 */
	gr_set8(c, 0x8E, ((uint8_t *)ctrl)[0x8E]);
	gr_set8(c, 0x8F, 4);
	gr_set8(c, 0x9B, 21);
	r = OLY_ORIG(img_exec)(w);
	if (w[0x2C / 4] != had_size)
		ctrl[0x2C / 4] = w[0x2C / 4];
	/* the status half only: +0x46 beside it is the input's width */
	if ((uint16_t)w[0x44 / 4] != (uint16_t)had_status)
		*(uint16_t *)((uint8_t *)ctrl + 0x44) = (uint16_t)w[0x44 / 4];
	return r;
}

/* One band through the camera's convert pass, in the size it has: FUN_6f08a777's ctrl for a colour picture. */
static unsigned int gr_convert(const uint32_t *ctrl, uint32_t in, uint32_t out, unsigned int rows)
{
	uint32_t *w = gr_st.sub;
	uint8_t *c = (uint8_t *)w;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = in;
	w[0x10 / 4] = out;
	w[0x34 / 4] = 0x20000000u;	/* puts the colour unit, and so the curve, in the route */
	w[0x38 / 4] = ctrl[0x38 / 4];
	w[0x3C / 4] = ctrl[0x3C / 4];
	gr_set16(c, 0x46, GR_W);
	gr_set16(c, 0x48, GR_W);
	gr_set16(c, 0x4A, rows);
	gr_set16(c, 0x4E, GR_W);
	gr_set16(c, 0x50, rows);
	gr_set16(c, 0x52, GR_W / 2);
	gr_set16(c, 0x54, rows / 2);
	w[0x68 / 4] = w[0x74 / 4] = (uint32_t)rows << 16 | GR_W;
	gr_set16(c, 0x8A, 100);
	gr_set8(c, 0x9B, 23);
	return gr_pass(w);
}

/* Our curve, in our convert passes only (img_exec hands the caller's ctrl on), and no sharpening of the
   grain: the block still has the develop's. */
static void gr_block(void *blk, void *ctrl)
{
	uint32_t *b = blk;

	OLY_ORIG(img_block_convert)(blk, ctrl);
	if (!grain_own(ctrl) || ((uint8_t *)ctrl)[0x9B] != 23)
		return;
	gr_st.bands++;
	b[0x4C / 4] = 0;
	b[0xE0 / 4] = (uint32_t)gr_curve[gr_st.level - 1];
}
OLY_HOOK(img_block_convert, gr_block);

static unsigned int gr_random(unsigned int below)
{
	gr_st.random = gr_st.random * 1664525u + 1013904223u;
	return (gr_st.random >> 8) % below;
}

/*
 * The strip: brightness from the texture, colour 0, because the mix adds plain bytes (test 80). Whole
 * words, as FUN_6f085ba3 does it: the memory is uncached. Only the source is read by way of the cache
 * (twice as fast, test 32): flushed first, for the last shot's lines are still there, and never written.
 * False when a byte is not the texture's.
 */
static bool gr_widen(uint32_t source, uint32_t strip)
{
	volatile uint32_t *to = (volatile uint32_t *)strip;
	uint32_t seen = 0;

	source -= 0x40000000u;		/* 0xA... to its cached address, 0x6... */
	oly_dcache_flush();
	for (unsigned int row = 0; row < GR_STRIP_ROWS; row++) {
		const volatile uint32_t *from =
			(const volatile uint32_t *)source + gr_random((GR_SOURCE - GR_W) / 4 + 1);

		for (unsigned int i = 0; i < GR_W / 4; i++) {
			uint32_t v = *from++;

			seen |= v;
			*to++ = (v & 0xFF) | (v & 0xFF00) << 8;
			*to++ = (v >> 16 & 0xFF) | (v >> 24) << 16;
		}
	}
	return !(seen & 0xC0C0C0C0u);
}

static void gr_time(unsigned int step, uint32_t *since)
{
	uint32_t now = OLY_TIMER_NOW();

	gr_st.us[step] = OLY_TIMER_ELAPSED(*since, now);
	*since = now;
}

/* Develop, texture, mix, curve. 0, or the step that failed, with its status. */
static unsigned int gr_make(uint32_t *ctrl, unsigned int *status)
{
	uint32_t strip = gr_st.picture, source = strip + GR_STRIP, t = OLY_TIMER_NOW(), flash;
	struct gr_mix *m = &gr_st.mix;

	gr_st.random += t;		/* another grain after each switching on */
	gr_st.seed = gr_st.random;
	flash = GR_TEXTURE + gr_random((GR_TEXTURE_SIZE - GR_SOURCE) / 512u + 1) * 512u;
	gr_st.image = gr_st.picture + GR_SHIFT;
	*status = gr_develop(ctrl);
	gr_time(GR_DEVELOP, &t);
	if (*status)
		return GR_DEVELOP;

	*status = (uint16_t)fw_flash_read(source, flash, GR_SOURCE, 0x101);
	gr_time(GR_LOAD, &t);
	if (*status)
		return GR_LOAD;
	if (!gr_widen(source, strip))
		return GR_CHECK;
	gr_time(GR_CHECK, &t);

	for (unsigned int i = 0; i < GR_PASSES; i++) {
		m->in1 = m->out = gr_st.image + i * GR_MIX_ROWS * GR_ROW;
		/* in steps of 0x100 bytes: the camera's own second inputs are aligned well */
		m->in2 = strip + gr_random((GR_STRIP_ROWS - GR_MIX_ROWS) * GR_ROW / 0x100u + 1) * 0x100u;
		m->cancel = ctrl[0x38 / 4];
		m->w = m->w2 = GR_W;
		m->h = m->h2 = GR_MIX_ROWS;
		m->weight1 = 0x100;
		m->weight2 = gr_weight[gr_st.level];
		m->code = 0x10;
		m->kind = 0;		/* plain bytes; 1 turns white black (test 84) */
		*status = gr_hold();
		if (!*status)
			*status = (uint16_t)fw_img_mix(m);	/* comes back to gr_exec */
		if (*status)
			return GR_MIX;
		gr_breathe();
	}
	gr_release();
	gr_time(GR_MIX, &t);

	gr_st.bands = 0;
	for (unsigned int i = 0; i < GR_CURVES; i++) {
		uint32_t band = i * GR_CURVE_ROWS * GR_ROW;

		*status = gr_hold();
		if (!*status)
			*status = gr_convert(ctrl, gr_st.image + band, gr_st.picture + band,
					     GR_CURVE_ROWS);
		if (!*status && gr_st.bands != i + 1)
			*status = 0xFFFF;	/* the route had no curve */
		if (*status)
			return GR_CURVE;
		gr_breathe();
	}
	gr_release();
	gr_st.image = gr_st.picture;
	gr_time(GR_CURVE, &t);
	return 0;
}

static void gr_begin(uint32_t *ctrl)
{
	unsigned int status = 0, step;

	gr_drop();		/* never held here; a leaked buffer would starve the camera */
	gr_st.began = OLY_TIMER_NOW();
	gr_st.calls = 0;
	gr_st.still = ctrl;
	gr_st.active = 1;
	gr_st.heap = gr_heap_map();
	gr_st.level = 0;
	gr_st.route = GR_OTHER;
	if (ctrl[0x74 / 4] != GR_WH || (ctrl[0x34 / 4] & ~GR_FLAGS_OK))
		return;
	gr_st.level = (uint8_t)grain_level(ctrl);
	if (gr_st.level > GRAIN_LEVELS)
		gr_st.level = 0;
	gr_st.route = GR_OFF;
	if (!gr_st.level)
		return;
	gr_st.route = GR_NO_ROOM;
	gr_st.frames = gr_st.frames_held = gr_st.others = 0;
	gr_st.picture = gr_take();
	if (!gr_st.picture)
		gr_st.picture = gr_take_frames(ctrl[0]);
	if (!gr_st.picture)
		return;
	step = gr_make(ctrl, &status);
	gr_release();		/* a step that failed */
	gr_st.route = step ? GR_FAILED : GR_GRAIN;
	if (step) {
		gr_drop();
		oly_log("grain: step %u failed, status %04x", step, status);
	}
}

static void gr_log(const uint32_t *ctrl)
{
	static const char *const route[] = { "off", "texture", "no room", "failed", "other" };

	oly_log("still: grain %u/3, %s, %u us, heap %04x", gr_st.level, route[gr_st.route],
		OLY_TIMER_ELAPSED(gr_st.began, OLY_TIMER_NOW()), gr_st.heap);
	oly_log("  %u bytes, quality %u, calls %u", ctrl[0x2C / 4],
		*(const uint16_t *)((const uint8_t *)ctrl + 0x8C), gr_st.calls);
	oly_log("  raw %08x flags %08x ctrl %08x", ctrl[0], ctrl[0x34 / 4], (uint32_t)ctrl);
	if (gr_st.frames)
		oly_log("  frames %02x, with ours %02x, now %02x, other classes %02x", gr_st.frames, gr_st.frames_held,
			gr_frame_map(), gr_st.others);
	if (gr_st.route != GR_GRAIN)
		return;
	oly_log("  seed %08x, develop %u us, load %u us", gr_st.seed, gr_st.us[GR_DEVELOP],
		gr_st.us[GR_LOAD]);
	oly_log("  widen %u us, mix %u us, curve %u us", gr_st.us[GR_CHECK], gr_st.us[GR_MIX],
		gr_st.us[GR_CURVE]);
}

static unsigned int gr_exec(void *p)
{
	uint32_t *ctrl = p;
	uint8_t mode = ((uint8_t *)p)[0x9B];
	unsigned int r;

	/* our mix, on its way through img_mix */
	if (gr_st.held && mode == 24 && ctrl[0] - gr_st.image < GR_PICTURE)
		return gr_pass(p);
	if (mode > 1)
		return OLY_ORIG(img_exec)(p);
	gr_st.any = 1;
	gr_st.last = OLY_TIMER_NOW();
	if (ctrl[0x68 / 4] != GR_WH) {		/* a RAW's preview, another size */
		r = OLY_ORIG(img_exec)(p);
		gr_st.last = OLY_TIMER_NOW();
		return r;
	}

	/* one task makes the stills, one at a time: no lock */
	if (!gr_st.active || gr_st.still != ctrl)
		gr_begin(ctrl);
	r = gr_st.route == GR_GRAIN ? gr_encode(ctrl) : OLY_ORIG(img_exec)(p);
	gr_st.calls++;
	/* FUN_6ed3657e: again after 0x2D70 or 0x2D71 on the first call, after 0x2D71 on any, 10 calls in all */
	if (!(r == GR_TOO_BIG + 1 || (r == GR_TOO_BIG && gr_st.calls == 1)) ||
	    gr_st.calls >= GR_CALLS_MAX) {
		gr_drop();
		gr_log(ctrl);
		gr_st.active = 0;
	}
	gr_st.last = OLY_TIMER_NOW();
	return r;
}
OLY_HOOK(img_exec, gr_exec);

bool grain_quiet(void)
{
	uint32_t since;

	if (!gr_st.any && !gr_st.active)
		return true;
	since = OLY_TIMER_ELAPSED(gr_st.last, OLY_TIMER_NOW());
	return !gr_st.active && (since > GR_QUIET_MAX_US || (since > GR_QUIET_US && !gr_heap_map()));
}

int grain_start(void)
{
	int r = oly_hook_install(&oly_hook_img_block_convert);

	if (r)
		return r;
	r = oly_hook_install(&oly_hook_img_exec);
	if (r)
		oly_hook_remove(&oly_hook_img_block_convert);
	return r;
}
