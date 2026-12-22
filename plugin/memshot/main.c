/*
 * memshot: every second colour still developed to memory and encoded from there, instead of in the
 * camera's one pass. A card diagnostic (FILMDEV.BIN), not in the firmware image.
 *
 * The camera's grain texture can only be mixed into a picture in memory, and a normal still never
 * is one: ucMode 1 (then 0) develops the raw frame and encodes it in the same pass
 * (docs/ep2-port.md, A normal colour still by way of memory). This tests that route without any
 * grain: is the picture the same, and what does it cost?
 *
 * FUN_6f1ede17 calls img_exec with the stills ctrl (0x6047D0B0), up to 10 times until the JPEG fits
 * its budget. For a shot that goes through memory, the hook on img_exec
 *   1. takes 10 blocks of the JPEG heap, without waiting: the JPEG's own buffer is already held, and
 *      waiting then could hang the camera. No room: the shot is the camera's own;
 *   2. runs the camera's pass with ucMode 4 and the picture as its output (a copy of the ctrl: the
 *      camera sets up its own mode 4 pass with the same values, FUN_6f5a0b0a);
 *   3. for this and each further call, encodes the picture (ucMode 21, the ctrl of FUN_6f59bf4b) to
 *      the camera's JPEG buffer and hands the size and status back, so the camera's retry loop
 *      works as before;
 *   4. frees the blocks after the last call.
 * The first shot after switching on is the camera's own, the second goes through memory, and so on.
 * Only 4032 x 3024, no art filter, no extra flags (up to ISO 2304): everything else is stock.
 *
 * FILMFX.LOG is written after 15 s without a still, once the JPEG heap is empty (the card writes are
 * done; at the latest after 40 s): the camera's own card writes are not safe against ours (camera
 * test 25). Wait for that before switching off.
 */
#include <oly.h>
#include <log.h>

#include "memshot.h"

#define MS_CTRL 0x6047D0B0u		/* the stills JPEG's IMG_CTRL (FUN_6f59f239) */
#define MS_WH (3024u << 16 | 4032u)
#define MS_FLAGS_OK 0x00800000u		/* the one flag plain P shots have */
#define MS_TOO_BIG 0x2D70u		/* and 0x2D71: FUN_6f1ede17 runs the pass again */
#define MS_HEAP_SEM 0x6F1AC6ECu		/* s16, as FUN_6f204720 reads it */
#define MS_HEAP_USED 0x603F7C84u	/* 16 bytes, one per block */
#define MS_HEAP_LOW 0xAA53BAE0u
#define MS_HEAP_END (MS_HEAP_LOW + 16u * 0x278C00u)
#define MS_QUIET_US 15000000u
#define MS_QUIET_MAX_US 40000000u

struct ms_state ms_st;

static uint32_t ms_heap_map(void)
{
	uint32_t map = 0;

	for (unsigned int i = 0; i < 16; i++)
		if (oly_rd8(MS_HEAP_USED + i))
			map |= 1u << i;
	return map;
}

bool ms_heap_idle(void)
{
	return ms_heap_map() == 0;
}

/* FUN_6f204720 without its wait: 0 when there is no run of blocks long enough. */
static uint32_t ms_take(void)
{
	int sem = *(volatile int16_t *)MS_HEAP_SEM;
	uint32_t a;

	if (fw_sem_wait(sem, -1))
		return 0;
	a = fw_jpeg_heap_find(MS_PICTURE);
	fw_sem_signal(sem);
	if (a && (a < MS_HEAP_LOW || a > MS_HEAP_END - MS_PICTURE)) {
		fw_jpeg_heap_free(a);
		return 0;
	}
	return a;
}

static void ms_drop(void)
{
	uint32_t a = ms_st.picture;

	ms_st.picture = 0;
	if (a)
		fw_jpeg_heap_free(a);
}

static void ms_set8(uint8_t *c, unsigned int at, unsigned int v)
{
	c[at] = (uint8_t)v;
}

static void ms_set16(uint8_t *c, unsigned int at, unsigned int v)
{
	*(uint16_t *)(c + at) = (uint16_t)v;
}

static unsigned int ms_develop(const uint32_t *ctrl)
{
	uint32_t *w = ms_st.sub;

	for (unsigned int i = 0; i < MS_CTRL_WORDS; i++)
		w[i] = ctrl[i];
	w[0x10 / 4] = ms_st.picture;
	ms_set8((uint8_t *)w, 0x9B, 4);
	return OLY_ORIG(img_exec)(w);
}

static unsigned int ms_encode(uint32_t *ctrl)
{
	uint32_t *w = ms_st.sub, had_size, had_status;
	uint8_t *c = (uint8_t *)w;
	unsigned int r;

	for (unsigned int i = 0; i < MS_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = ms_st.picture;
	w[0x1C / 4] = ctrl[0x1C / 4];
	w[0x2C / 4] = had_size = ctrl[0x2C / 4];	/* the budget; the JPEG's size after the pass */
	w[0x38 / 4] = ctrl[0x38 / 4];			/* points at the cancel word */
	w[0x3C / 4] = ctrl[0x3C / 4];
	had_status = w[0x44 / 4] = ctrl[0x44 / 4];
	ms_set16(c, 0x46, 4032);
	ms_set16(c, 0x48, 4032);
	ms_set16(c, 0x4A, 3024);
	ms_set16(c, 0x4E, 4032);
	ms_set16(c, 0x50, 3024);
	ms_set16(c, 0x52, 2016);
	ms_set16(c, 0x54, 1512);
	w[0x68 / 4] = MS_WH;
	w[0x74 / 4] = MS_WH;
	ms_set16(c, 0x8A, 100);
	ms_set16(c, 0x8C, *(uint16_t *)((uint8_t *)ctrl + 0x8C));
	/* 3 on a normal still's first call, which only measures and returns 0x2D70, then 1 */
	ms_set8(c, 0x8E, ((uint8_t *)ctrl)[0x8E]);
	ms_set8(c, 0x8F, 4);
	ms_set8(c, 0x9B, 21);
	r = OLY_ORIG(img_exec)(w);
	if (w[0x2C / 4] != had_size)
		ctrl[0x2C / 4] = w[0x2C / 4];
	/* the status half only: +0x46 beside it is the input's width */
	if ((uint16_t)w[0x44 / 4] != (uint16_t)had_status)
		*(uint16_t *)((uint8_t *)ctrl + 0x44) = (uint16_t)w[0x44 / 4];
	return r;
}

static void ms_begin(uint32_t *ctrl, struct ms_shot *s)
{
	uint32_t t0, heap = ms_heap_map(), us = 0;
	unsigned int status = 0;

	ms_drop();		/* never held here; a leaked buffer would starve the camera */
	ms_st.began = OLY_TIMER_NOW();
	ms_st.calls = 0;
	ms_st.active = 1;
	ms_st.route = MS_STOCK;
	if (ctrl[0x68 / 4] != MS_WH || ctrl[0x74 / 4] != MS_WH || (ctrl[0x34 / 4] & ~MS_FLAGS_OK)) {
		ms_st.route = MS_OTHER;
	} else if (++ms_st.seen % 2 == 0) {
		ms_st.route = MS_NO_ROOM;
		ms_st.picture = ms_take();
		if (ms_st.picture) {
			t0 = OLY_TIMER_NOW();
			status = ms_develop(ctrl);
			us = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
			ms_st.route = status ? MS_FAILED : MS_MEMORY;
		}
	}
	if (s) {
		s->in = ctrl[0];
		s->jpeg = ctrl[0x1C / 4];
		s->picture = ms_st.picture;
		s->flags = ctrl[0x34 / 4];
		s->wh = ctrl[0x68 / 4];
		s->heap = heap;
		s->develop_us = us;
		s->encode_us = 0;
		s->develop_status = (uint16_t)status;
		s->route = ms_st.route;
		s->first_mode = ((uint8_t *)ctrl)[0x9B];
	}
	if (ms_st.route == MS_FAILED)
		ms_drop();
}

static unsigned int ms_exec(void *p)
{
	uint32_t *ctrl = p, t0, took;
	uint8_t mode = ((uint8_t *)p)[0x9B];
	struct ms_shot *s = 0;
	unsigned int r;

	if ((uint32_t)p != MS_CTRL || mode > 1)
		return OLY_ORIG(img_exec)(p);

	/* one task makes the stills, one at a time: no lock */
	if (!ms_st.active) {
		if (ms_st.shots < MS_SHOTS)
			s = &ms_st.shot[ms_st.shots];
		else
			ms_st.dropped++;
		ms_begin(ctrl, s);
	} else if (ms_st.shots < MS_SHOTS) {
		s = &ms_st.shot[ms_st.shots];
	}

	t0 = OLY_TIMER_NOW();
	r = ms_st.route == MS_MEMORY ? ms_encode(ctrl) : OLY_ORIG(img_exec)(p);
	took = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	if (s) {
		s->encode_us += took;
		if (ms_st.calls < MS_CALLS_MAX)
			s->status[ms_st.calls] = (uint16_t)r;
		s->calls = ms_st.calls + 1;
		s->bytes = ctrl[0x2C / 4];
		s->quality = *(uint16_t *)((uint8_t *)p + 0x8C);
		s->wall_us = OLY_TIMER_ELAPSED(ms_st.began, OLY_TIMER_NOW());
	}
	ms_st.calls++;
	/* FUN_6f1ede17: again after 0x2D70 on the first call, after 0x2D71 on any, 10 calls in all */
	if (!(r == MS_TOO_BIG + 1 || (r == MS_TOO_BIG && ms_st.calls == 1)) ||
	    ms_st.calls >= MS_CALLS_MAX) {
		ms_drop();
		ms_st.active = 0;
		if (s)
			ms_st.shots++;
	}
	ms_st.last = OLY_TIMER_NOW();
	return r;
}
OLY_HOOK(img_exec, ms_exec);

void ms_report(void)
{
	static const char *const route[] = { "stock", "memory", "no room", "develop failed", "other" };

	for (uint32_t i = 0; i < ms_st.shots; i++) {
		const struct ms_shot *s = &ms_st.shot[i];

		oly_log("shot %u %s", i, route[s->route]);
		oly_log("  develop %u us encode %u us in all %u us", s->develop_us, s->encode_us,
			s->wall_us);
		oly_log("  raw %08x picture %08x heap %04x mode %u", s->in, s->picture, s->heap,
			s->first_mode);
		oly_log("  jpeg %08x %u bytes quality %u calls %u", s->jpeg, s->bytes, s->quality,
			s->calls);
		oly_log("  size %08x flags %08x develop status %04x", s->wh, s->flags, s->develop_status);
		for (unsigned int k = 0; k < s->calls && k < MS_CALLS_MAX; k++)
			if (s->status[k])
				oly_log("  call %u status %04x", k, s->status[k]);
	}
	oly_log("report done: %u shots, %u dropped, heap now %04x", ms_st.shots, ms_st.dropped,
		ms_heap_map());
	ms_st.shots = ms_st.dropped = 0;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	uint32_t quiet;
	int r;

	oly_log_start();
	oly_log("memshot: loaded at %08x, %u bytes", load_base, image_size);
	r = oly_hook_install(&oly_hook_img_exec);
	oly_log("hook img_exec install %d", r);
	oly_log_flush();
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (!ms_st.shots || ms_st.active)
			continue;
		quiet = OLY_TIMER_ELAPSED(ms_st.last, OLY_TIMER_NOW());
		if (quiet > MS_QUIET_MAX_US || (quiet > MS_QUIET_US && ms_heap_idle()))
			ms_report();
	}
}
