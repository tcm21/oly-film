/*
 * toneprobe: does the per-channel curve stage work outside Cross Process? A card diagnostic
 * (FILMDEV.BIN) for split toning, not in the firmware image (the project's docs/notes/ep2/19-toning.md).
 *
 * The camera sends its gamma curve (curve block +0xE4) to 0x9B612800 and Cross Process's three
 * curves to 0x9B610400, 0800 and 0C00. The disassembly says the first most likely fills all three
 * tables; this checks it. The hook on the upload, after the camera's own:
 *
 *   - reads the four back and compares them with the curve the pass should have (step 2a);
 *   - with the tint on, writes the gamma curve to the three tables with red lowered by 15 % where
 *     the curve is under half (step 2b), reads them back, and clears the camera's "already
 *     uploaded" mark, so the next pass sends the stock curve again.
 *
 * A table's line gives the entries unlike the expected curve, then what it holds at 16, 64 and 128.
 *
 * The tint is off at boot; Fn switches it (the button's own function still runs), or FILMFX.CFG
 * `toneprobe.tint=on`. `toneprobe.read=off` leaves out the reads, in case a read of a table stops
 * the camera. FILMFX.LOG gets one block each time what a ucMode finds changes. It is written after
 * 30 s without a still pass, a press of Fn or the switch-on: the camera's own card writes are not
 * safe against ours (camera test 25). Wait for that before switching off.
 */
#include <oly.h>
#include <cfg.h>
#include <log.h>

#include "toneprobe.h"

#define TP_N 256u
#define TP_HALF 512u		/* of the curve's 0..1023 */
#define TP_QUIET_US 30000000u
#define TP_EXPOSE 0x5Bu		/* IMG_PARAM: ucExpose */
#define TP_ART 0x20000000u	/* ctrl +0x34: an art filter pass */

static OLY_CFG_BOOL(tp_tint_opt, "toneprobe.tint", 0);
static OLY_CFG_BOOL(tp_read_opt, "toneprobe.read", 1);

struct tp_probe tp_st;
int32_t tp_tint, tp_read;	/* the live values: Fn changes tp_tint */

static const uint16_t tp_at[TP_POINTS] = { 16, 64, 128 };

static volatile uint32_t *tp_table(unsigned int c)
{
	return (volatile uint32_t *)(c < 3 ? FW_CURVE_TABLES + 0x400u * c : FW_CURVE_TABLES_ALL);
}

static uint16_t tp_red(uint16_t v)
{
	return v < TP_HALF ? (uint16_t)(v - v * 15u / 100u) : v;
}

static bool tp_cross(const void *ctrl)
{
	uint32_t param, code;

	if (!(oly_rd32((uint32_t)ctrl + 0x34) & TP_ART))
		return false;
	param = oly_rd32((uint32_t)ctrl + 0x3C);
	code = oly_rd8(param + TP_EXPOSE);
	return code == 0x55 || code == 0x57;
}

static void tp_record(const struct tp_state *s)
{
	struct tp_state *last = &tp_st.last[s->mode % TP_MODES];

	if (!memcmp(last, s, sizeof(*s)) || tp_st.added[s->mode % TP_MODES] >= TP_PER_MODE)
		return;
	*last = *s;
	tp_st.added[s->mode % TP_MODES]++;	/* bounded: a read that never settles fills the log */
	tp_st.event[tp_st.events % TP_EVENTS] = *s;
	tp_st.events++;
}

static void tp_pass(void *ctrl)
{
	struct tp_state s;
	const uint16_t *want[3];
	bool cross = tp_cross(ctrl);

	memset(&s, 0, sizeof(s));
	s.mode = (uint8_t)oly_rd8((uint32_t)ctrl + 0x9B);
	s.cross = cross;
	s.tint = tp_tint != 0;
	s.e4 = oly_rd32(FW_CURVE_E4);
	if (s.e4)
		tp_st.g = (const uint16_t *)s.e4;
	for (unsigned int c = 0; c < 3; c++)
		want[c] = cross ? (const uint16_t *)oly_rd32(FW_CURVE_CROSS + 4 * c) : tp_st.g;
	if (!want[0] || !want[1] || !want[2])
		return;

	if (tp_read)
		for (unsigned int c = 0; c < 4; c++) {
			const uint16_t *w = want[c < 3 ? c : 1];
			volatile uint32_t *t = tp_table(c);

			for (unsigned int i = 0; i < TP_N; i++)
				s.diff[c] += t[i] != w[i];
			for (unsigned int p = 0; p < TP_POINTS; p++)
				s.at[c][p] = t[tp_at[p]];
		}
	for (unsigned int c = 0; c < 3; c++)
		for (unsigned int p = 0; p < TP_POINTS; p++)
			s.want[c][p] = want[c][tp_at[p]];

	/* No curve of its own (modes 16, 21-23): the camera sends none, and neither do we. */
	if (s.tint && !cross && s.e4) {
		for (unsigned int c = 0; c < 3; c++) {
			volatile uint32_t *t = tp_table(c);

			for (unsigned int i = 0; i < TP_N; i++)
				t[i] = c ? tp_st.g[i] : tp_red(tp_st.g[i]);
		}
		*(volatile uint32_t *)FW_CURVE_MARK = 0;
		s.wrote = 1;
		tp_st.writes++;
		if (tp_read)
			for (unsigned int c = 0; c < 3; c++) {
				volatile uint32_t *t = tp_table(c);

				for (unsigned int i = 0; i < TP_N; i++)
					s.wrong[c] += t[i] != (c ? tp_st.g[i] : tp_red(tp_st.g[i]));
			}
	}
	tp_record(&s);
}

static unsigned int tp_upload(void *ctrl)
{
	unsigned int r = OLY_ORIG(img_curve_upload)(ctrl);
	uint32_t from = OLY_TIMER_NOW(), took;
	uint8_t mode = (uint8_t)oly_rd8((uint32_t)ctrl + 0x9B);

	tp_pass(ctrl);
	tp_st.passes++;
	if (mode != 8 && mode != 9) {
		tp_st.still_at = OLY_TIMER_NOW();
		tp_st.stills = 1;
	}
	took = OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());
	if (took > tp_st.slowest_us)
		tp_st.slowest_us = took;
	return r;
}
OLY_HOOK(img_curve_upload, tp_upload);

/* No log write for a while: a photo is likely to follow. */
static void tp_busy(void)
{
	tp_st.still_at = OLY_TIMER_NOW();
	tp_st.stills = 1;
}

static int tp_fn(void)
{
	tp_busy();
	tp_tint = !tp_tint;
	for (unsigned int i = 0; i < TP_MODES; i++)
		tp_st.added[i] = 0;
	return OLY_ORIG(fn_release)();
}
OLY_HOOK(fn_release, tp_fn);

/* Ten lines an event at most: the log file is started over past 64 KiB (OLY_FILE_MAX). */
static void tp_log(unsigned int n, const struct tp_state *s)
{
	static const char *const unlike[4] = { "r unlike %u: %u %u %u", "g unlike %u: %u %u %u",
					       "b unlike %u: %u %u %u", "all unlike %u: %u %u %u" };
	static const char *const want[3] = { "want r %u %u %u", "want g %u %u %u", "want b %u %u %u" };

	oly_log("#%u mode %u, tint %u, cross %u", n, s->mode, s->tint, s->cross);
	oly_log("e4 %08x, wrote %u", s->e4, s->wrote);
	for (unsigned int c = 0; c < 4; c++)
		oly_log(unlike[c], s->diff[c], s->at[c][0], s->at[c][1], s->at[c][2]);
	for (unsigned int c = 0; c < 3; c++)
		oly_log(want[c], s->want[c][0], s->want[c][1], s->want[c][2]);
	if (s->wrote)
		oly_log("read back wrong: %u %u %u", s->wrong[0], s->wrong[1], s->wrong[2]);
}

/* One event's lines at a time: the log holds 512 between two writes of its own task. */
void tp_report(void)
{
	uint32_t n = tp_st.events;

	if (n - tp_st.logged > TP_EVENTS) {
		oly_log("%u events lost", n - TP_EVENTS - tp_st.logged);
		tp_st.logged = n - TP_EVENTS;
	}
	for (unsigned int k = 0; k < 8 && tp_st.logged < n; k++, tp_st.logged++)
		tp_log(tp_st.logged, &tp_st.event[tp_st.logged % TP_EVENTS]);
	oly_log("passes %u, writes %u, events %u, slowest %u us", tp_st.passes, tp_st.writes, n,
		  tp_st.slowest_us);
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int cfg = oly_cfg_init(), r, fn;

	tp_tint = tp_tint_opt;
	tp_read = tp_read_opt;
	oly_log_start();
	oly_log("toneprobe: loaded at %08x, %u bytes, cfg %d", load_base, image_size, cfg);
	oly_log("tint %d, read %d", tp_tint, tp_read);
	r = oly_hook_install(&oly_hook_img_curve_upload);
	fn = oly_hook_install(&oly_hook_fn_release);
	oly_log("hook img_curve_upload %d, fn_release %d", r, fn);
	oly_log_flush();
	if (r)
		return;
	tp_busy();
	for (;;) {
		oly_task_sleep(1000);
		if (tp_st.stills &&
		    OLY_TIMER_ELAPSED(tp_st.still_at, OLY_TIMER_NOW()) <= TP_QUIET_US)
			continue;
		tp_st.stills = 0;
		if (tp_st.logged != tp_st.events)
			tp_report();
	}
}
