/*
 * poolprobe: which picture memory is in use when the XZ-1 makes a JPEG? A card diagnostic (FILMDEV.BIN), not in the
 * firmware image. It changes no picture and takes no memory: it only reads the camera's marks.
 *
 * A look with the camera's own grain texture needs room for a full picture and a strip of texture while the JPEG is made:
 * 7 blocks in a row in the JPEG heap, or a run in the pool the art filters use, or two raw frames side by side
 * (docs/notes/xz1/README.md, Grain). On the E-P2, RAW + JPEG left no room in the heap. The hook on img_exec keeps, for each
 * pass of a still, the marks just before it, its buffers and sizes, the gap since the pass before and its own time.
 * decode.py makes a table of the log.
 *
 * Live view runs passes all the time. A pass is kept when its input or output is as wide as a full picture; a few small ones
 * after each. Modes 8 and 9 (live view, movies) are only counted.
 *
 * FILMFX.LOG is written after 60 s without a big pass: the camera's own card writes are not safe against ours (E-P2 camera
 * test 25).
 */
#include <oly.h>
#include <log.h>

#include "poolprobe.h"

#define PP_QUIET_US 60000000u
#define PP_BATCH 40u		/* passes between two writes: the log holds 512 lines */

struct pp_state pp_st;

/* The camera's free counts of the classes whose buffers lie in the raw frames' memory, and their value with none taken
   (FUN_6ed4cdbe). Classes 2, 4, 8, 0xA, 0xB, 0xC and 0x16. */
static const struct { uint32_t at; uint8_t all; } pp_class[] = {
	{ 0x60874825u, 0x43 }, { 0x60874A07u, 1 }, { 0x60874A25u, 3 }, { 0x60874A55u, 3 },
	{ 0x60874A6Du, 3 }, { 0x60874AACu, 4 }, { 0x60874B15u, 3 },
};

/* Without the camera's semaphores: a block taken or given back at this moment may be seen either way. */
void pp_memory(struct pp_memory *m)
{
	unsigned int i, run = 0;

	m->heap = 0;
	m->pool_run = 0;
	m->frames = m->others = 0;
	for (i = 0; i < 16; i++)
		if (oly_rd8(PP_HEAP_USED + i))
			m->heap |= 1u << i;
	for (i = 0; i < 8; i++)
		if (oly_rd8(PP_FRAME_USED + i))
			m->frames |= 1u << i;
	for (i = 0; i < PP_POOL_BLOCKS; i++) {
		run = oly_rd8(PP_POOL_USED + i) ? 0 : run + 1;
		if (run > m->pool_run)
			m->pool_run = (uint16_t)run;
	}
	for (i = 0; i < sizeof(pp_class) / sizeof(pp_class[0]); i++)
		if (oly_rd8(pp_class[i].at) != pp_class[i].all)
			m->others |= 1u << i;
	m->frames_free = (uint8_t)oly_rd8(PP_FRAMES_FREE);
	m->pool_free = (uint16_t)oly_rd16(PP_POOL_FREE);
}

/* IMG_PARAM of a pass, or 0. Only in modes whose handler always reads it: other callers leave what their stack held in
   ctrl +0x3C, and following that froze the E-P2 (its camera test 79). */
static uint32_t pp_param(uint32_t ctrl, uint8_t mode)
{
	uint32_t a;

	if (mode > 5 && mode != 24)
		return 0;
	a = oly_rd32(ctrl + 0x3C);
	if ((a & 3) || ((a >> 28) != 6 && (a >> 28) != 0xA) || (a & 0x0FFFFFFF) > 0x0FFFFF00)
		return 0;
	return a;
}

static struct pp_pass *pp_keep(bool big)
{
	struct pp_pass *p = 0;
	uint32_t psw = oly_irq_save();

	if (big) {
		pp_st.small = 0;
		pp_st.busy = 1;
		pp_st.running++;
	}
	if (big || (pp_st.passes && pp_st.small++ < PP_SMALL)) {
		if (pp_st.passes < PP_PASSES)
			p = &pp_st.pass[pp_st.passes++];
		else
			pp_st.dropped++;
	}
	oly_irq_restore(psw);
	return p;
}

static void pp_done(bool big, bool kept)
{
	uint32_t psw = oly_irq_save(), now = OLY_TIMER_NOW();

	if (kept)
		pp_st.ended = now;
	if (big) {
		pp_st.last_big = now;
		pp_st.running--;
	}
	oly_irq_restore(psw);
}

static unsigned int pp_exec(void *ctrl)
{
	uint32_t c = (uint32_t)ctrl, param, t0, took;
	uint32_t in_wh = oly_rd32(c + 0x48), out_wh = oly_rd32(c + 0x68);
	uint8_t mode = (uint8_t)oly_rd8(c + 0x9B);
	bool big = (in_wh & 0xFFFF) >= PP_BIG || (out_wh & 0xFFFF) >= PP_BIG;
	struct pp_pass *p;
	unsigned int r;

	pp_st.count[mode % PP_MODES]++;
	if (mode == 8 || mode == 9)
		return OLY_ORIG(img_exec)(ctrl);
	p = pp_keep(big);
	if (p) {
		p->mode = mode;
		p->ctrl = c;
		p->in = oly_rd32(c);
		p->out = oly_rd32(c + 0x10);
		p->jpeg = oly_rd32(c + 0x1C);
		p->budget = oly_rd32(c + 0x2C);
		p->flags = oly_rd32(c + 0x34);
		p->in_wh = in_wh;
		p->out_wh = out_wh;
		param = pp_param(c, mode);
		if (param && mode == 24)
			p->weights = oly_rd16(param + 0x5A) << 16 | oly_rd16(param + 0x5C);
		else if (param)
			p->code = (uint8_t)oly_rd8(param + 0x63);
		pp_memory(&p->mem);
	}
	t0 = OLY_TIMER_NOW();
	if (p)
		p->gap = p == pp_st.pass ? 0 : OLY_TIMER_ELAPSED(pp_st.ended, t0);
	r = OLY_ORIG(img_exec)(ctrl);
	took = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	if (p) {
		p->us = took;
		p->status = (uint16_t)r;
	}
	pp_done(big, p != 0);
	return r;
}
OLY_HOOK(img_exec, pp_exec);

/* No photo for a while: the card is ours. Also asked before each write of the log. */
bool pp_quiet(void)
{
	uint32_t psw = oly_irq_save();

	if (pp_st.busy && !pp_st.running && OLY_TIMER_ELAPSED(pp_st.last_big, OLY_TIMER_NOW()) > PP_QUIET_US)
		pp_st.busy = 0;
	oly_irq_restore(psw);
	return !pp_st.busy;
}

static uint32_t pp_marks(const struct pp_memory *m)
{
	return (uint32_t)m->heap << 16 | (uint32_t)m->frames << 8 | m->frames_free;
}

static uint32_t pp_pool(const struct pp_memory *m)
{
	return (uint32_t)m->others << 24 | (uint32_t)(m->pool_free & 0xFFF) << 12 | m->pool_run;
}

/* Four short lines, read by decode.py. */
static void pp_log(uint32_t n, const struct pp_pass *p)
{
	oly_log("p %08x %08x %08x %08x", n << 16 | (uint32_t)p->mode << 8 | p->code, p->gap, p->us, p->status);
	oly_log("m %08x %08x %08x %08x", pp_marks(&p->mem), pp_pool(&p->mem), p->ctrl, p->weights);
	oly_log("a %08x %08x %08x %08x", p->in, p->out, p->jpeg, p->budget);
	oly_log("z %08x %08x %08x", p->in_wh, p->out_wh, p->flags);
}

/* Logs what fits between two writes: true while there is more. */
bool pp_report(void)
{
	struct pp_memory m;
	uint32_t n = pp_st.passes;

	for (unsigned int k = 0; k < PP_BATCH && pp_st.logged < n; k++, pp_st.logged++)
		pp_log(pp_st.logged, &pp_st.pass[pp_st.logged]);
	if (pp_st.logged < n)
		return true;
	pp_memory(&m);
	oly_log("idle %08x %08x", pp_marks(&m), pp_pool(&m));
	oly_log("passes: %u kept, %u dropped, live view %u and %u", n, pp_st.dropped, pp_st.count[8], pp_st.count[9]);
	return false;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int r;

	oly_log_start();
	oly_log("poolprobe: loaded at %08x, %u bytes", load_base, image_size);
	r = oly_hook_install(&oly_hook_img_exec);
	oly_log("hook img_exec install %d", r);
	oly_log_flush();
	oly_log_gate(pp_quiet);
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (pp_quiet() && pp_st.logged != pp_st.passes) {
			oly_log_flush();	/* what a photo in between kept back */
			pp_report();
			oly_log_flush();
		}
	}
}
