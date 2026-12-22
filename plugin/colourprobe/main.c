/*
 * colourprobe: which colour matrix, curves and sharpening does the camera itself use? A card diagnostic (FILMDEV.BIN)
 * for a new camera, not in the firmware image. It changes no picture: after the camera's own builder has filled the
 * curve block, the hooks only read it.
 *
 *   - a still pass (img_curve_build) is recorded when it is not the same as the last one of its ucMode;
 *   - a live view pass (img_curve_build89) once per set of settings, after 30 passes with them. ISO, white balance and
 *     the matrix that follows it change by themselves, so they do not count as a new setting.
 *
 * A curve that is not in the firmware's image is kept whole; for the others the address is enough. decode.py makes tables
 * of the log.
 *
 * FILMFX.LOG is written after 60 s without a still pass: the camera's own card writes are not safe against ours (E-P2
 * camera test 25). Live view and movie frames look the same from here, so no movies with this plugin. Leave the camera
 * alone for 2 minutes at the end, then switch off.
 */
#include <stdbool.h>
#include <oly.h>
#include <log.h>

#include "colourprobe.h"

#ifndef OLY_WORK_ISO		/* the E-P2's places; other cameras' are in their oly_target.h */
#define OLY_WORK_ISO 0x18u
#define OLY_WORK_SHARP 0x1Du
#define OLY_WORK_PICMODE 0x25u
#define OLY_WORK_TCP 0x2Bu
#define OLY_PARAM_FLAGS 0x0Cu
#define OLY_PARAM_MATRIX 0x10u
#endif

#define CP_QUIET_US 60000000u
#define CP_BATCH 40u		/* events between two writes: the log holds 512 lines */
#define CP_CURVE_BATCH 4u

struct cp_state cp_st;

static bool cp_ram(uint32_t p)
{
	return (p >> 28 == 0x6 || p >> 28 == 0xA) && !(p & 1);
}

static bool cp_in_image(uint32_t p)
{
	return p >= FW_MAIN_CODE_START && p < FW_MAIN_CODE_END;
}

static uint32_t cp_sum(uint32_t p)
{
	uint32_t sum = 0;

	if (cp_ram(p))
		for (unsigned int i = 0; i < CP_CURVE_N; i++)
			sum = sum * 31u + oly_rd16(p + 2 * i);
	return sum;
}

static void cp_keep(uint32_t p, uint32_t sum)
{
	uint32_t n = cp_st.curves;

	if (!cp_ram(p) || cp_in_image(p))
		return;
	for (uint32_t i = 0; i < n; i++)
		if (cp_st.curve_sum[i] == sum)
			return;
	if (n == CP_CURVES) {
		cp_st.curves_lost++;
		return;
	}
	for (unsigned int i = 0; i < CP_CURVE_N; i++)
		cp_st.curve[n][i] = (uint16_t)oly_rd16(p + 2 * i);
	cp_st.curve_at[n] = p;
	cp_st.curve_sum[n] = sum;
	cp_st.curves = n + 1;
}

static void cp_read(struct cp_pass *p, uint32_t blk, uint32_t ctrl, uint32_t work, bool live)
{
	uint32_t param = oly_rd32(ctrl + 0x3C);

	memset(p, 0, sizeof(*p));
	p->mode = (uint8_t)oly_rd8(ctrl + 0x9B);
	p->live = live;
	p->sharp[0] = (uint16_t)oly_rd16(blk + 0x4C);
	p->sharp[1] = (uint16_t)oly_rd16(blk + 0x4E);
	p->iso = (int16_t)oly_rd16(work + OLY_WORK_ISO);
	for (unsigned int i = 0; i < 7; i++)
		p->set[i] = (uint8_t)oly_rd8(work + OLY_WORK_SHARP + i);
	p->picmode = (uint8_t)oly_rd8(work + OLY_WORK_PICMODE);
	p->func = (uint8_t)oly_rd8(work + OLY_WORK_PICMODE + 1);
	p->tcp = (uint8_t)oly_rd8(work + OLY_WORK_TCP);
	p->flags = oly_rd32(ctrl + 0x34);
	p->param_flags = oly_rd32(param + OLY_PARAM_FLAGS);
	for (unsigned int i = 0; i < 9; i++) {
		p->matrix[i] = (int16_t)oly_rd16(blk + 0x38 + 2 * i);
		p->base[i] = (int16_t)oly_rd16(param + OLY_PARAM_MATRIX + 2 * i);
	}
	for (unsigned int i = 0; i < 2; i++) {
		p->wb[i] = oly_rd32(blk + 0x24 + 4 * i);
		p->curve[i] = oly_rd32(blk + 0xE0 + 4 * i);
	}
}

static void cp_add(const struct cp_pass *p)
{
	uint32_t n = cp_st.events;

	for (unsigned int i = 0; i < 2; i++)
		cp_keep(p->curve[i], p->sum[i]);
	cp_st.event[n].second = cp_st.second;
	cp_st.event[n].pass = *p;
	cp_st.events = n + 1;
}

static void cp_sums(struct cp_pass *p)
{
	for (unsigned int i = 0; i < 2; i++)
		p->sum[i] = cp_sum(p->curve[i]);
}

static void cp_still(struct cp_pass *p)
{
	unsigned int m = p->mode % CP_MODES;

	cp_sums(p);
	if (!memcmp(&cp_st.last[m], p, sizeof(*p)))
		return;
	if (cp_st.stills == CP_STILLS || cp_st.per_mode[m] == CP_PER_MODE) {
		cp_st.lost++;
		return;
	}
	cp_st.last[m] = *p;
	cp_st.stills++;
	cp_st.per_mode[m]++;
	cp_add(p);
}

static void cp_live(struct cp_pass *p)
{
	struct cp_key k;
	uint32_t i;

	memset(&k, 0, sizeof(k));
	k.mode = p->mode;
	k.picmode = p->picmode;
	k.func = p->func;
	k.tcp = p->tcp;
	memcpy(k.set, p->set, sizeof(k.set));
	k.flags = p->flags;
	for (i = 0; i < cp_st.keys; i++)
		if (!memcmp(&cp_st.key[i], &k, sizeof(k)))
			break;
	if (i == CP_KEYS)
		return;
	if (i == cp_st.keys) {
		cp_st.key[i] = k;
		cp_st.keys++;
	}
	if (cp_st.seen[i] == CP_STEADY || ++cp_st.seen[i] < CP_STEADY)
		return;
	if (cp_st.lives == CP_LIVES) {
		cp_st.lost++;
		return;
	}
	cp_sums(p);
	cp_st.lives++;
	cp_add(p);
}

static void cp_busy(void)
{
	cp_st.still_at = OLY_TIMER_NOW();
	cp_st.busy = 1;
}

static void cp_hook(void *blk, void *ctrl, unsigned int work, bool live)
{
	uint32_t from = OLY_TIMER_NOW(), took;
	struct cp_pass p;

	cp_read(&p, (uint32_t)blk, (uint32_t)ctrl, work, live);
	if (live) {
		cp_st.live_passes++;
		cp_live(&p);
	} else {
		cp_st.still_passes++;
		cp_busy();
		cp_still(&p);
	}
	took = OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());
	if (took > cp_st.slowest_us)
		cp_st.slowest_us = took;
}

static unsigned int cp_build(void *blk, void *ctrl, unsigned int work)
{
	unsigned int r = OLY_ORIG(img_curve_build)(blk, ctrl, work);

	cp_hook(blk, ctrl, work, false);
	return r;
}
OLY_HOOK(img_curve_build, cp_build);

static unsigned int cp_build89(void *blk, void *ctrl, unsigned int work)
{
	unsigned int r = OLY_ORIG(img_curve_build89)(blk, ctrl, work);

	cp_hook(blk, ctrl, work, true);
	return r;
}
OLY_HOOK(img_curve_build89, cp_build89);

/* No photo for a while: the card is ours. Also asked before each write of the log. */
bool cp_quiet(void)
{
	if (cp_st.busy && OLY_TIMER_ELAPSED(cp_st.still_at, OLY_TIMER_NOW()) > CP_QUIET_US)
		cp_st.busy = 0;
	return !cp_st.busy || cp_st.still_passes > CP_STREAM;
}

static uint32_t cp_pair(const int16_t *v)
{
	return (uint32_t)(uint16_t)v[0] << 16 | (uint16_t)v[1];
}

static uint32_t cp_bytes(const uint8_t *b)
{
	return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
}

/* Seven short lines, read by decode.py. */
static void cp_log(uint32_t n, const struct cp_event *e)
{
	const struct cp_pass *p = &e->pass;

	oly_log("#%u t%u m%u l%u", n, e->second, p->mode, p->live);
	oly_log("s %08x %08x %08x %08x", (uint32_t)(int32_t)p->iso, cp_bytes(p->set), cp_bytes(p->set + 4),
		  (uint32_t)p->picmode << 24 | (uint32_t)p->func << 16 | (uint32_t)p->tcp << 8);
	oly_log("w %08x %08x %04x %04x", p->wb[0], p->wb[1], p->sharp[0], p->sharp[1]);
	oly_log("m %08x %08x %08x %08x", cp_pair(p->matrix), cp_pair(p->matrix + 2), cp_pair(p->matrix + 4),
		  cp_pair(p->matrix + 6));
	oly_log("b %08x %08x %08x %08x", cp_pair(p->base), cp_pair(p->base + 2), cp_pair(p->base + 4),
		  cp_pair(p->base + 6));
	oly_log("n %04x %04x %08x %08x", (uint16_t)p->matrix[8], (uint16_t)p->base[8], p->flags, p->param_flags);
	oly_log("c %08x %08x %08x %08x", p->curve[0], p->sum[0], p->curve[1], p->sum[1]);
}

static void cp_log_curve(uint32_t n)
{
	const int16_t *v = (const int16_t *)cp_st.curve[n];

	oly_log("curve %u at %08x sum %08x", n, cp_st.curve_at[n], cp_st.curve_sum[n]);
	for (unsigned int i = 0; i < CP_CURVE_N; i += 8)
		oly_log("v %08x %08x %08x %08x", cp_pair(v + i), cp_pair(v + i + 2), cp_pair(v + i + 4),
			  cp_pair(v + i + 6));
}

/* Logs what fits between two writes: true while there is more. */
bool cp_report(void)
{
	uint32_t n = cp_st.events, c = cp_st.curves;

	if (cp_st.curves_logged < c) {
		for (unsigned int k = 0; k < CP_CURVE_BATCH && cp_st.curves_logged < c; k++)
			cp_log_curve(cp_st.curves_logged++);
		return true;
	}
	for (unsigned int k = 0; k < CP_BATCH && cp_st.logged < n; k++, cp_st.logged++)
		cp_log(cp_st.logged, &cp_st.event[cp_st.logged]);
	if (cp_st.logged < n)
		return true;
	oly_log("passes: still %u, live %u, slowest %u us", cp_st.still_passes, cp_st.live_passes, cp_st.slowest_us);
	oly_log("events %u, lost %u, live settings %u, curves lost %u", n, cp_st.lost, cp_st.keys, cp_st.curves_lost);
	return false;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	struct oly_icache_stats ic;
	int still, live;
	uint32_t from, us = 0;

	oly_log_start();
	oly_log("colourprobe: loaded at %08x, %u bytes", load_base, image_size);
	still = oly_hook_install(&oly_hook_img_curve_build);
	live = oly_hook_install(&oly_hook_img_curve_build89);
	oly_icache_get_stats(&ic);
	oly_log("hooks: still %d, live %d (0 = in place)", still, live);
	oly_log("icache: runs %u, timeouts %u, polls %u, chctr %04x", ic.runs, ic.timeouts, ic.polls_max, ic.chctr[3]);
	oly_log_flush();
	oly_log_gate(cp_quiet);
	cp_busy();
	from = OLY_TIMER_NOW();
	for (;;) {
		uint32_t now;

		oly_task_sleep(1000);
		now = OLY_TIMER_NOW();
		us += OLY_TIMER_ELAPSED(from, now);
		from = now;
		cp_st.second += us / 1000000u;
		us %= 1000000u;
		if (cp_quiet() && (cp_st.logged != cp_st.events || cp_st.curves_logged != cp_st.curves)) {
			oly_log_flush();	/* what a photo in between kept back */
			cp_report();
			oly_log_flush();
		}
	}
}
