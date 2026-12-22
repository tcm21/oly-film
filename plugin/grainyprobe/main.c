/*
 * grainyprobe: what the image passes of a Grainy Film shot do and how long each takes. A card
 * diagnostic (FILMDEV.BIN), not in the firmware image. It changes no picture.
 *
 * Grainy Film adds a stored grain texture with a hardware pass (ucMode 24, docs/ep2-port.md, Grainy
 * Film). Whether a film look could use it depends on the time of the extra passes and on where their
 * buffers are. The hook on img_exec keeps, for each pass, the gap since the one before (CPU and
 * card work), its own time, its buffers and sizes. Around a full-size mix it reads 16 words of the
 * picture, the texture and the result, and again after the pass that takes the mix as its input:
 * is the mix picture + texture, and what does the last curve make of it?
 *
 * Live view runs passes all the time, with an art filter also modes 23 and 24. So a pass is kept
 * when its input or output is big, and small ones only when they follow a big one, 12 at most.
 * Modes 8 and 9 are only counted.
 *
 * FILMFX.LOG is written after 15 s without a big pass: the camera's own card writes are not safe
 * against ours (camera test 25). Wait for that before switching off.
 */
#include <oly.h>
#include <log.h>

#include "grainyprobe.h"

#define GP_QUIET_US 15000000u
#define GP_ART 0x20000000u	/* ctrl +0x34: an art filter pass */
#define GP_DRAM 0xA0000000u	/* the uncached DRAM window */
#define GP_DRAM_SIZE 0x10000000u
#define GP_MIX_BYTES (GP_MIX_W * GP_MIX_H)

struct gp_probe gp_st;

/* Byte offset of point i: a diagonal through the frame, off its edges, on a whole word. */
static uint32_t gp_at(unsigned int i)
{
	return (100 + i * 187) * GP_MIX_W + ((200 + i * 480) & ~3u);
}

/* False, and nothing read, when a full-size picture at a would leave the DRAM window. */
static bool gp_read(uint32_t *to, uint32_t a)
{
	a = (uint32_t)OLY_UNCACHED(a);
	if ((a & 3) || a - GP_DRAM > GP_DRAM_SIZE - GP_MIX_BYTES)
		return false;
	for (unsigned int i = 0; i < GP_POINTS; i++)
		to[i] = oly_rd32(a + gp_at(i));
	return true;
}

/* IMG_PARAM of a pass, or 0. Only for the passes whose handler reads it: seven callers of the others
   leave what their stack held in ctrl +0x3C (the border fill of live view, FUN_6f562be0, and the
   plane copies), and reading through that froze the camera on entering ART (camera test 79). */
static uint32_t gp_param(uint32_t ctrl, uint8_t mode, uint32_t flags)
{
	uint32_t a;

	if (mode > 5 && mode != 24 && !(mode == 23 && (flags & GP_ART)))
		return 0;
	a = oly_rd32(ctrl + 0x3C);
	/* RAM, cached or not, with room for the structure */
	if ((a & 3) || ((a >> 28) != 6 && (a >> 28) != 0xA) || (a & 0x0FFFFFFF) > 0x0FFFFF00)
		return 0;
	return a;
}

static struct gp_pass *gp_keep(bool big)
{
	struct gp_pass *p = 0;
	uint32_t psw = oly_irq_save();

	if (big)
		gp_st.small = 0;
	if (big || (gp_st.passes && gp_st.small++ < GP_SMALL)) {
		if (gp_st.passes < GP_PASSES)
			p = &gp_st.pass[gp_st.passes++];
		else
			gp_st.dropped++;
	}
	gp_st.busy += big;
	oly_irq_restore(psw);
	return p;
}

static void gp_done(bool big, bool kept)
{
	uint32_t psw = oly_irq_save(), now = OLY_TIMER_NOW();

	if (kept)
		gp_st.ended = now;
	if (big) {
		gp_st.last_big = now;
		gp_st.busy--;
	}
	oly_irq_restore(psw);
}

static unsigned int gp_exec(void *ctrl)
{
	uint32_t c = (uint32_t)ctrl, param, t0, took;
	uint32_t in_wh = oly_rd32(c + 0x48), out_wh = oly_rd32(c + 0x68);
	uint8_t mode = (uint8_t)oly_rd8(c + 0x9B);
	bool big = (in_wh & 0xFFFF) >= GP_BIG || (out_wh & 0xFFFF) >= GP_BIG;
	struct gp_mix *mix = 0, *after = 0;
	struct gp_pass *p;
	unsigned int r;

	gp_st.count[mode % GP_MODES]++;
	if (mode == 8 || mode == 9)
		return OLY_ORIG(img_exec)(ctrl);
	p = gp_keep(big);
	if (p) {
		p->mode = mode;
		p->in = oly_rd32(c);
		p->second = oly_rd32(c + 8);
		p->out = oly_rd32(c + 0x10);
		p->jpeg = oly_rd32(c + 0x1C);
		p->flags = oly_rd32(c + 0x34);
		p->in_wh = in_wh;
		p->out_wh = out_wh;
		param = gp_param(c, mode, p->flags);
		p->code = param ? (uint8_t)oly_rd8(param + 0x5B) : 0;
		p->weights = param ? oly_rd32(param + 0x54) : 0;
		if (mode == 24 && in_wh == (GP_MIX_H << 16 | GP_MIX_W) && gp_st.mixes < GP_MIXES) {
			mix = &gp_st.mix[gp_st.mixes];
			if (!gp_read(mix->picture, p->in) || !gp_read(mix->texture, p->in + p->second))
				mix = 0;
		}
		for (unsigned int i = 0; i < gp_st.mixes; i++)
			if (gp_st.mix[i].out == p->in && !gp_st.mix[i].have_final &&
			    out_wh == (GP_MIX_H << 16 | GP_MIX_W / 2))
				after = &gp_st.mix[i];
	}
	t0 = OLY_TIMER_NOW();
	if (p)
		p->gap = p == gp_st.pass ? 0 : OLY_TIMER_ELAPSED(gp_st.ended, t0);
	r = OLY_ORIG(img_exec)(ctrl);
	took = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	if (p) {
		p->us = took;
		p->status = (uint16_t)r;
		if (mix && !r && gp_read(mix->mixed, p->out)) {
			mix->out = p->out;
			gp_st.mixes++;
		}
		if (after && !r)
			after->have_final = gp_read(after->final, p->out);
	}
	gp_done(big, p != 0);
	return r;
}
OLY_HOOK(img_exec, gp_exec);

void gp_report(void)
{
	uint32_t psw;

	for (uint32_t i = 0; i < gp_st.passes; i++) {
		const struct gp_pass *p = &gp_st.pass[i];

		oly_log("pass %u mode %u gap %u us took %u us", i, p->mode, p->gap, p->us);
		oly_log("  in %08x size %08x out %08x size %08x", p->in, p->in_wh, p->out, p->out_wh);
		oly_log("  second +%08x jpeg %08x flags %08x weights %08x", p->second, p->jpeg, p->flags,
			  p->weights);
		if (p->status)
			oly_log("  status %04x", p->status);
		if (p->code)
			oly_log("  code %02x", p->code);
	}
	for (uint32_t k = 0; k < gp_st.mixes; k++) {
		const struct gp_mix *m = &gp_st.mix[k];

		oly_log("mix %u: picture, texture, mixed, final (final read: %u)", k, m->have_final);
		for (unsigned int i = 0; i < GP_POINTS; i++)
			oly_log("  %08x %08x %08x %08x", m->picture[i], m->texture[i], m->mixed[i],
				  m->final[i]);
	}
	for (unsigned int i = 0; i < GP_MODES; i++)
		if (gp_st.count[i])
			oly_log("mode %u: %u passes since switching on", i, gp_st.count[i]);
	oly_log("report done: %u passes kept, %u dropped", gp_st.passes, gp_st.dropped);
	psw = oly_irq_save();
	gp_st.passes = gp_st.dropped = gp_st.mixes = gp_st.small = 0;
	for (unsigned int k = 0; k < GP_MIXES; k++) {
		gp_st.mix[k].have_final = 0;
		gp_st.mix[k].out = 0;
	}
	oly_irq_restore(psw);
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int r;

	oly_log_start();
	oly_log("grainyprobe: loaded at %08x, %u bytes", load_base, image_size);
	r = oly_hook_install(&oly_hook_img_exec);
	oly_log("hook img_exec install %d", r);
	oly_log_flush();
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (gp_st.passes && !gp_st.busy &&
		    OLY_TIMER_ELAPSED(gp_st.last_big, OLY_TIMER_NOW()) > GP_QUIET_US)
			gp_report();
	}
}
