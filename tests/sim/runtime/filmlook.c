/* plugin/filmlook under the E-P2 runtime simulator test (test_ep2.c, sim_filmlook). */
#define plugin_main filmlook_main
/* test_ep2.c dispatches the curve builders to the plugin under test (sim_curve_wrap) */
#define oly_hookwrap_img_curve_build filmlook_hookwrap_img_curve_build
#define oly_hookwrap_img_curve_build89 filmlook_hookwrap_img_curve_build89
#define oly_hookwrap_queue_send filmlook_hookwrap_queue_send
#define oly_hookwrap_exif_serialize filmlook_hookwrap_exif_serialize
#include "../../../plugin/filmlook/main.c"
#include "../../../plugin/filmlook/grain.c"
#include "../../../plugin/filmlook/kept.c"
#include "../../../plugin/filmlook/lookfile.c"
#include "../../../plugin/filmlook/tonecurve.c"
#include "../../../plugin/filmlook/toning.c"
#include "../../../plugin/filmlook/osdtext.c"
#include "../../../plugin/filmlook/osdname.c"
#include "../../../plugin/filmlook/panel.c"

/* pages.c needs the camera's menu, which tests/test_pages.py has: here its tables are not as it expects, and there is no room */
int pages_start(const char *const *names, unsigned int n) { (void)names, (void)n; return PAGES_ETABLE; }
unsigned int pages_names(void) { return 0; }

/* preview.c has a test of its own (tests/test_preview.py), and its stack does not fit here */
unsigned int sim_preview_keys;
uint32_t sim_preview_last;
bool sim_preview_holds, sim_preview_owns, sim_preview_converts;
int preview_start(void) { return 1; }
void preview_note(const void *ctrl) { (void)ctrl; }
bool preview_hold(const uint32_t key[3], unsigned int timeout)
{
	(void)timeout;
	sim_preview_keys++;
	sim_preview_last = key[1];
	return sim_preview_holds;
}
bool preview_own(const void *ctrl) { (void)ctrl; return sim_preview_owns; }
bool preview_convert(const void *ctrl) { (void)ctrl; return sim_preview_converts; }
uint32_t sim_build_age(void) { return fl_build_age(); }
const char *preview_status(void) { return 0; }
bool preview_busy(void) { return false; }

/* osdname.c's display job wrapper, entered as the firmware enters it (`calls`, A0 = the parameter
   block, D2, D3, A2 and A3 live in the caller) with a stand-in for the stock job at its address. The
   stand-in notes A0 and ends like the stock one, in `retf`, which returns through MDR. */
uint32_t sim_job_block;
extern const uint8_t sim_job[], sim_job_end[];
int sim_calls(void (*fn)(void), const uint32_t *block);
__asm__(
	"	.section .text.sim_job,\"ax\"\n"
	"	.global _sim_job, _sim_job_end, _sim_calls\n"
	"_sim_job:\n"
	"	mov a0,(_sim_job_block)\n"
	"	retf [],0\n"
	"_sim_job_end:\n"
	"_sim_calls:\n"
	"	movm [d2,d3,a2,a3],(sp)\n"
	"	add -16,sp\n"
	"	mov d0,a1\n"
	"	mov d1,a0\n"
	"	mov 0x1111,d2\n"
	"	mov 0x2222,d3\n"
	"	mov 0x3333,a2\n"
	"	mov 0x4444,a3\n"
	"	calls (a1)\n"
	"	clr d0\n"
	"	cmp 0x1111,d2\n"
	"	bne 1f\n"
	"	cmp 0x2222,d3\n"
	"	bne 1f\n"
	"	cmp 0x3333,a2\n"
	"	bne 1f\n"
	"	cmp 0x4444,a3\n"
	"	bne 1f\n"
	"	mov 1,d0\n"
	"1:	add 16,sp\n"
	"	movm (sp),[d2,d3,a2,a3]\n"
	"	rets\n"
	"	.previous\n");

static unsigned int sim_painted(unsigned int b)
{
	unsigned int n = 0;

	for (unsigned int i = OSD_Y * OSD_PITCH; i < (OSD_Y + OSDTEXT_H) * OSD_PITCH; i++)
		n += osd_layer(b)[i] != 0;
	return n;
}

void sim_fl_read(void)
{
	fl_settings_read();
}

unsigned int sim_names_sync(void)
{
	return fl_names_sync();
}

/* The list a card file with these eight slot lines gives. */
static void sim_list(void)
{
	fl_slot1 = 1, fl_slot2 = 8, fl_slot3 = 22, fl_slot4 = 3;
	fl_slot5 = 5, fl_slot6 = 12, fl_slot7 = 13, fl_slot8 = 24;
	fl_list_make();
}

/* The menu's rows as plugin_main found them and look v of the list picked for the current mode: a later scenario's
   sim_boot cleared both, and without them a build takes filmlook.look. */
void sim_row(unsigned int v)
{
	fl_has_row = 1;
	if (fl_list_n < 2)
		sim_list();
	fl_mode_read();
	fl_row_set(v);
}

void sim_grain_pick(unsigned int thirds)
{
	fl_choose_grain(fl_mode, thirds);
	fl_rows_show();
}

/* The looks as a boot without FILMFX.LKS leaves them: for scenarios that
   call into the plugin without booting it (sim_boot clears the table). */
void sim_looks(void)
{
	fl_panel = 1;
	fl_looks_load();
	sim_list();
}

int sim_tone_of(unsigned int look)
{
	int t = main_film_tones[look][1];

	return t == 127 ? 0 : t;
}

unsigned int sim_look_count(void)
{
	return fl_list_n - 1u;
}

/* What the tag says now; NULL for no tag. */
const char *sim_tag_label(void)
{
	return fl_tag_text();
}

unsigned int sim_pick(void)
{
	return fl_pick;
}

/* The dialog's line l as it would be drawn; NULL for none. */
const char *sim_dialog_line(unsigned int l)
{
	static const char *line[2];

	fl_raw_text(line);
	return line[l];
}

/* fl_curve on a stand-in curve block, with CineStill 800T (Highlight -3.5, Shadow +0.5): the block
   points at a curve of ours, the same one for the same input, and stays
   the camera's where there is nothing to do. 0, or the number of the first thing wrong. */
int sim_tonecurve(void)
{
	static uint16_t stock[TONECURVE_N] __attribute__((aligned(4)));
	static uint32_t blk[65];
	uint32_t *word = &blk[FL_CURVE / 4], full, again;
	const uint16_t *got;

	sim_looks();
	for (unsigned int i = 0; i < TONECURVE_N; i++)
		stock[i] = (uint16_t)(i * TONECURVE_MAX / (TONECURVE_N - 1u));
	if (fl_tab[13].curve[0] != -35 || fl_tab[13].curve[1] != 5 || fl_tab[1].curve[0] ||
	    fl_tab[1].curve[1])
		return 1;
	*word = (uint32_t)stock;
	fl_curve(blk, 13, 0);
	full = *word;
	got = (const uint16_t *)full;
	if (full == (uint32_t)stock || got[0] || got[TONECURVE_N - 1] != TONECURVE_MAX ||
	    got[192] >= stock[192] || got[64] >= stock[64])
		return 2;
	*word = (uint32_t)stock;
	fl_curve(blk, 13, 1);
	again = *word;
	if (again != full)
		return 3;
	*word = (uint32_t)stock;
	fl_curve(blk, 1, 0);	/* a look with no curve */
	fl_curve(blk, FL_OFF, 0);
	fl_tonecurve = 0;
	fl_curve(blk, 13, 0);
	fl_tonecurve = 1;
	if (*word != (uint32_t)stock)
		return 5;
	*word = 0;
	fl_curve(blk, 13, 0);
	return *word ? 6 : 0;
}

/* The IMG_CTRL of grain.c's own passes. */
void *sim_grain_ctrl(void);
void *sim_grain_ctrl(void)
{
	return gr_st.sub;
}

/* fl_toning with Velvia (shadows +15, -11, +15) on a stand-in gamma curve: the three tables tinted and
   the mark cleared; left alone with no toning, an art filter pass, no curve and the
   option off. 0, or the number of the first thing wrong. */
int sim_toning(void)
{
	static uint16_t g[TONING_N] __attribute__((aligned(4)));
	static uint32_t ctrl[0x40];
	volatile uint32_t *t = (volatile uint32_t *)FW_CURVE_TABLES, *mark = (volatile uint32_t *)FW_CURVE_MARK;
	volatile uint32_t *e4 = (volatile uint32_t *)FW_CURVE_E4;

	sim_looks();
	sim_row(2);	/* slot 2: Velvia */
	fl_locked = 0;
	for (unsigned int i = 0; i < TONING_N; i++)
		g[i] = (uint16_t)(i * TONING_MAX / (TONING_N - 1u));
	*e4 = (uint32_t)g;
	*mark = 1;
	fl_toning(ctrl);
	if (t[64] <= g[64] || t[TONING_N + 64] >= g[64] || t[2 * TONING_N + 64] <= g[64] || *mark)
		return 1;
	*mark = 1;
	for (unsigned int i = 0; i < 3 * TONING_N; i++)
		t[i] = 7;
	ctrl[0x34 / 4] = FL_ART;
	fl_toning(ctrl);
	ctrl[0x34 / 4] = 0;
	*e4 = 0;
	fl_toning(ctrl);
	*e4 = (uint32_t)g;
	fl_toning_on = 0;
	fl_toning(ctrl);
	fl_toning_on = 1;
	/* the preview's convert: the look is in the picture */
	sim_preview_converts = true;
	fl_toning(ctrl);
	sim_preview_converts = false;
	/* the grain texture's passes after its develop, and any pass while they hold the image semaphore */
	gr_st.sub[0x34 / 4] = 0;
	for (unsigned int m = 21; m <= 23; m += 2) {
		((uint8_t *)gr_st.sub)[0x9B] = (uint8_t)m;
		fl_toning(gr_st.sub);
	}
	gr_st.held = 1;
	fl_toning(ctrl);
	gr_st.held = 0;
	if (t[64] != 7 || *mark != 1)
		return 3;
	sim_row(0);	/* look OFF */
	fl_toning(ctrl);
	if (t[64] != 7 || *mark != 1)
		return 2;
	sim_row(2);
	((uint8_t *)gr_st.sub)[0x9B] = 4;	/* the develop is a pass like the camera's */
	fl_toning(gr_st.sub);
	if (t[64] == 7 || *mark)
		return 4;
	/* the pass's own build counts, not what is set by now; another pass goes by the setting */
	for (unsigned int i = 0; i < 3 * TONING_N; i++)
		t[i] = 7;
	*mark = 1;
	fl_built.ctrl = (uint32_t)ctrl;
	fl_built.mode = ((uint8_t *)ctrl)[0x9B];
	fl_built.look = FL_OFF;
	fl_toning(ctrl);
	if (t[64] != 7 || *mark != 1)
		return 5;
	sim_row(0);
	fl_built.look = 8;
	fl_built.mode ^= 1;
	fl_toning(ctrl);
	if (t[64] != 7 || *mark != 1)
		return 6;
	fl_built.mode ^= 1;
	fl_toning(ctrl);
	fl_built.ctrl = 0;
	return t[64] == 7 || *mark ? 7 : 0;
}

void sim_graincap(int on)
{
	fl_graincap = on;
}

/* Every look over the camera matrix m: it composes within FL_LIMIT to rows of 0x80, and its tones are ones
   fl_tone_set knows. 0, or the number of the first thing wrong. */
int sim_every_look(const int16_t *m)
{
	for (unsigned int look = 0; look < MAIN_FILM_N; look++) {
		int16_t out[9];

		for (unsigned int i = 0; i < FL_TONES; i++) {
			int t = main_film_tones[look][i];

			if (t != 127 && (t < FL_TONE_MIN || t > FL_TONE_MAX))
				return 1;
		}
		if (!fl_compose(out, main_film_mat[look], m))
			return 4;
		if (!fl_unit_rows(out))
			return 5;
	}
	return 0;
}

/*
 * osdname.c's task, run for real. It never returns, so the sleep mock (test_ep2.c) calls
 * sim_task_sleep, which plays the camera at that moment and in the end leaves through sim_task_exit.
 */
void sim_run_task(void (*fn)(void));
void sim_task_exit(void);
uint32_t sim_task_sp;
__asm__(
	"	.section .text.sim_task,\"ax\"\n"
	"	.global _sim_run_task, _sim_task_exit\n"
	"_sim_run_task:\n"
	"	movm [d2,d3,a2,a3],(sp)\n"
	"	mov sp,a0\n"
	"	mov a0,(_sim_task_sp)\n"
	"	mov d0,a1\n"
	"	add -16,sp\n"
	"	calls (a1)\n"
	"_sim_task_exit:\n"
	"	mov (_sim_task_sp),a0\n"
	"	mov a0,sp\n"
	"	movm (sp),[d2,d3,a2,a3]\n"
	"	rets\n"
	"	.previous\n");

#define SIM_BAND_TOP (OSD_Y - 48u)	/* the rows looked at: the three lines and some around */
#define SIM_BAND_END (OSD_Y + OSDTEXT_H + 4u)
#define SIM_MENU 0x33u

static struct {
	void (*step)(uint32_t us);	/* at each sleep of the task, us since it started */
	uint32_t start, sleeps, covers;
	int fail;
} tk;

static void sim_want(int n, bool ok)
{
	if (!ok && !tk.fail)
		tk.fail = n;
}

/* The camera's own content under the names: a box, such as the histogram's, part of the way. */
static uint8_t sim_under(unsigned int x)
{
	return x >= 100 && x < 140 ? SIM_MENU : 0;
}

/* Fills the band of buffer b: with a menu, or with live view. */
static void sim_draw(unsigned int b, bool menu)
{
	for (unsigned int y = SIM_BAND_TOP; y < SIM_BAND_END; y++)
		for (unsigned int x = 0; x < OSD_PITCH; x++)
			osd_layer(b)[y * OSD_PITCH + x] = menu ? SIM_MENU : sim_under(x);
}

static void sim_draw_both(bool menu)
{
	sim_draw(0, menu);
	sim_draw(1, menu);
}

/* True if the rows from y, a line high, of buffer b differ from what sim_draw put there. */
static bool sim_named(unsigned int b, unsigned int y, bool menu)
{
	for (unsigned int i = y * OSD_PITCH; i < (y + OSDTEXT_H) * OSD_PITCH; i++)
		if (osd_layer(b)[i] != (menu ? SIM_MENU : sim_under(i % OSD_PITCH)))
			return true;
	return false;
}

/* Both buffers exactly as drawn, the whole band. */
static bool sim_clean(bool menu)
{
	for (unsigned int b = 0; b < OSD_BUFS; b++)
		for (unsigned int y = SIM_BAND_TOP; y < SIM_BAND_END; y++)
			for (unsigned int x = 0; x < OSD_PITCH; x++)
				if (osd_layer(b)[y * OSD_PITCH + x] != (menu ? SIM_MENU : sim_under(x)))
					return false;
	return true;
}

static bool sim_both_named(unsigned int y)
{
	return sim_named(0, y, false) && sim_named(1, y, false);
}

void sim_task_sleep(void)
{
	tk.sleeps++;
	tk.step(OLY_TIMER_ELAPSED(tk.start, OLY_TIMER_NOW()));
	if (tk.sleeps > 4000) {	/* a step that never came */
		sim_want(99, false);
		sim_task_exit();
	}
}

static void sim_run(void (*step)(uint32_t us))
{
	tk.step = step;
	tk.sleeps = 0;
	tk.covers = osdname_covers();
	tk.start = OLY_TIMER_NOW();
	sim_run_task(osdname);
}

/* A name: in both buffers at once, painted again after a redraw, gone after 1.5 s. */
static void sim_step_name(uint32_t us)
{
	if (us == 0) {
		sim_want(1, sim_both_named(OSD_Y));
		sim_want(2, oly_rd32(OSD_FLIP_SLOT) == (uint32_t)osdflip_entry);
	} else if (us == 10000) {
		sim_draw(1, false);	/* the camera redraws a buffer */
	} else if (us == 11000) {
		sim_want(3, sim_both_named(OSD_Y));
	} else if (us == 1499000) {
		sim_want(4, sim_both_named(OSD_Y));
	} else if (us == 1500000) {
		sim_want(5, sim_clean(false) && osdname_covers() == tk.covers);
		sim_task_exit();
	}
}

/* The panel's three lines stay until they are hidden. */
static void sim_step_pin(uint32_t us)
{
	static bool hidden;

	if (tk.sleeps == 1)
		hidden = false;
	if (hidden) {
		sim_want(8, sim_clean(false) && osdname_covers() == tk.covers);
		sim_task_exit();
	} else if (us == 0) {
		sim_want(6, sim_both_named(OSD_Y) && sim_both_named(OSD_Y - OSD_LINE_STEP) &&
				    sim_both_named(OSD_Y - 2 * OSD_LINE_STEP));
	} else if (us >= 3000000) {
		sim_want(7, sim_both_named(OSD_Y) && sim_both_named(OSD_Y - OSD_LINE_STEP) &&
				    sim_both_named(OSD_Y - 2 * OSD_LINE_STEP));
		osdname_hide();
		hidden = true;
	}
}

/* A second name takes the first's place, and its own 1.5 s. */
static void sim_step_next(uint32_t us)
{
	if (us == 5000) {
		osdname_show("Off");	/* the task takes it when it wakes, at 6000 */
	} else if (us == 1505000) {
		sim_want(9, sim_both_named(OSD_Y));
	} else if (us == 1506000) {
		sim_want(10, sim_clean(false));
		sim_task_exit();
	}
}

/* A menu drawn over the panel: the task takes it off and leaves the menu whole. */
static void sim_step_menu(uint32_t us)
{
	if (us == 10000) {
		sim_draw_both(true);
	} else if (us > 10000) {
		sim_want(11, sim_clean(true) && osdname_covers() == tk.covers + 1);
		sim_task_exit();
	}
}

/* The same found by the display job, before the task looks. */
static void sim_step_flip_menu(uint32_t us)
{
	static uint32_t address, block[32];

	if (us == 3000) {
		address = osd_buf[1] & 0x7FFFFFFFu;
		block[OSD_FLIP_OSD16 / 4] = (uint32_t)&address;
		sim_draw(1, true);
		osdflip_paint((const uint8_t *)block);
		sim_want(12, !sim_named(1, OSD_Y, true) && !sim_named(0, OSD_Y, false));
	} else if (us > 3000) {
		sim_want(13, osdname_covers() == tk.covers + 1 && sim_clean(false) == false &&
			 !sim_named(1, OSD_Y, true));
		sim_task_exit();
	}
}

/* The firmware's table does not hold the two buffers: nothing is drawn. */
static void sim_step_table(uint32_t us)
{
	sim_want(14, sim_clean(false));
	if (us >= 100000)
		sim_task_exit();
}

/* With no name asked for, the display job is wrapped after OSD_HOOK_IDLES idle turns. */
static void sim_step_idle(uint32_t us)
{
	(void)us;
	if (tk.sleeps == OSD_HOOK_IDLES - 1) {
		sim_want(15, oly_rd32(OSD_FLIP_SLOT) == OSD_FLIP_JOB);
	} else if (tk.sleeps == OSD_HOOK_IDLES) {
		sim_want(16, oly_rd32(OSD_FLIP_SLOT) == (uint32_t)osdflip_entry);
		sim_task_exit();
	}
}

/* The look tag: the task paints it on a shooting screen in both buffers, leaves alone what is drawn
   over the spot, takes it off without a text and off a screen without the mode box. */
static const char *sim_tag_now;

static const char *sim_tag_text(void)
{
	return sim_tag_now;
}

static void sim_mode_box(unsigned int b, uint8_t v)
{
	osd_layer(b)[OSDTEXT_MODE_Y * OSD_PITCH + OSDTEXT_MODE_X0 / 2] = v;
	osd_layer(b)[OSDTEXT_MODE_Y * OSD_PITCH + OSDTEXT_MODE_X1 / 2] = v;
}

#define SIM_SPOT (OSD_TAG_Y * OSD_PITCH + OSD_TAG_X / 2)
#define SIM_STRIP 0x88u

static unsigned int sim_spot(unsigned int b)
{
	unsigned int n = 0;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < 42; i++)
			n += osd_layer(b)[SIM_SPOT + j * OSD_PITCH + i] != 0;
	return n;
}

static void sim_step_tag(uint32_t us)
{
	static unsigned int at;
	static uint32_t cleared;
	static struct osdname_tag_counts before;

	if (tk.sleeps == 1)
		at = 0;
	if (at == 0) {
		sim_want(20, sim_spot(0) && sim_spot(1));
		osd_layer(1)[SIM_SPOT + 2 * OSD_PITCH] = SIM_STRIP;	/* drawn over */
		at = 1;
	} else if (at == 1 && us >= 60000) {
		sim_want(21, osd_layer(1)[SIM_SPOT + 2 * OSD_PITCH] == SIM_STRIP);
		sim_tag_now = 0;
		at = 2;
	} else if (at == 2 && us >= 120000) {
		/* buffer 0 is clean again, buffer 1 was not ours to touch */
		sim_want(22, !sim_spot(0));
		sim_want(23, osd_layer(1)[SIM_SPOT + 2 * OSD_PITCH] == SIM_STRIP && sim_spot(1) > 1);
		for (unsigned int i = 0; i < OSDTEXT_H * OSD_PITCH; i++)
			osd_layer(1)[OSD_TAG_Y * OSD_PITCH + i] = 0;
		sim_tag_now = "PORTRA";
		at = 3;
	} else if (at == 3 && us >= 180000) {
		sim_want(24, sim_spot(0) && sim_spot(1));
		/* the camera clears the spot on screen: back at the task's next turn */
		for (unsigned int i = 0; i < OSDTEXT_H * OSD_PITCH; i++)
			osd_layer(0)[OSD_TAG_Y * OSD_PITCH + i] = 0;
		osdname_tag_counts(&before);
		at = 4;
		cleared = us;
	} else if (at == 4) {
		struct osdname_tag_counts now;

		osdname_tag_counts(&now);
		sim_want(26, sim_spot(0) && us - cleared <= OSD_TAG_POLL_MS * 1000u);
		sim_want(27, now.shown + now.other == before.shown + before.other + 1);
		/* a moment without the mode box, as in a redraw: the tag stays */
		sim_mode_box(0, 0);
		sim_mode_box(1, 0);
		at = 5;
		cleared = us;
	} else if (at == 5 && us - cleared >= 25000) {
		sim_want(28, sim_spot(0) && sim_spot(1));
		at = 6;
	} else if (at == 6 && us - cleared >= 100000) {
		sim_want(25, !sim_spot(0) && !sim_spot(1));
		sim_task_exit();
	}
}

/* RAW Data Edit's lines: in both buffers left of the buttons, over nothing else, changed with the
   pick and gone with the dialog, without a trace. */
static bool sim_dlg_open;
static const char *sim_dlg_first;

/* RAW Data Edit's dialog in both buffers, as camera test 48 dumped it, and buffer 0 on screen;
   ink is the title's colour (the erase confirm's is 3). ink 0: nothing of it. */
void sim_dialog_screen(unsigned int ink)
{
	static const uint16_t at[10][3] = { { 8, 8, 10 }, { 60, 8, 10 }, { 8, 32, 10 }, { 60, 32, 10 },
		{ 206, 142, 12 }, { 306, 142, 12 }, { 206, 175, 9 }, { 306, 175, 9 },
		{ 8, 213, 14 }, { 310, 213, 14 } };

	*(volatile uint32_t *)OSD_TABLE = osd_buf[0];
	*(volatile uint32_t *)(OSD_TABLE + 4) = osd_buf[1];
	*(volatile uint32_t *)OSD_VSC_SHOWN = osd_buf[0] & 0x7FFFFFFFu;
	for (unsigned int b = 0; b < OSD_BUFS; b++) {
		for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
			osd_layer(b)[i] = 0;
		if (!ink)
			continue;
		for (unsigned int i = 0; i < 10; i++)
			osd_layer(b)[at[i][1] * OSD_PITCH + at[i][0] / 2] = (uint8_t)(at[i][2] * 0x11);
		for (unsigned int j = 0; j < OSDTEXT_RAW_H; j++)
			for (unsigned int i = 0; i < OSDTEXT_RAW_W; i++) {
				unsigned int x = 127 + i;
				volatile uint8_t *p = osd_layer(b) +
						      (OSDTEXT_RAW_Y + j) * OSD_PITCH + x / 2;
				unsigned int c = (osdtext_raw_glyphs[j] >> i) & 1u ? ink : 10u;

				*p = (uint8_t)(x & 1 ? (*p & 0x0F) | c << 4 : (*p & 0xF0) | c);
			}
	}
}

static bool sim_dlg_up(void)
{
	return sim_dlg_open;
}

static void sim_dlg_text(const char *line[2])
{
	line[0] = sim_dlg_first;
	line[1] = "GRAIN LOW";
}

#define SIM_BUTTONS 207u	/* their left edge */
#define SIM_MENU_X 130u		/* the playback menu's, which the dialog goes back to */

/* Ink pixel bytes of buffer b in the rows of dialog line y, left and right of the buttons' edge. */
static unsigned int sim_dlg_ink(unsigned int b, unsigned int y, bool buttons)
{
	unsigned int n = 0;

	for (unsigned int j = y; j < y + OSDTEXT_H; j++)
		for (unsigned int i = 0; i < OSD_SCREEN_W / 2; i++)
			if ((i >= SIM_BUTTONS / 2) == buttons)
				n += osd_layer(b)[j * OSD_PITCH + i] != 0;
	return n;
}

static void sim_step_dialog(uint32_t us)
{
	static unsigned int at, wide;
	static uint32_t changed;

	if (tk.sleeps == 1) {
		at = 0;
		sim_dlg_open = true;
	}
	if (at == 0 && us >= 40000) {
		for (unsigned int b = 0; b < OSD_BUFS; b++) {
			sim_want(30, sim_dlg_ink(b, OSD_DLG_Y0, false) && sim_dlg_ink(b, OSD_DLG_Y1, false));
			sim_want(31, !sim_dlg_ink(b, OSD_DLG_Y0, true) && !sim_dlg_ink(b, OSD_DLG_Y1, true));
		}
		wide = sim_dlg_ink(0, OSD_DLG_Y0, false);
		sim_dlg_first = "<OFF>";
		at = 1;
		changed = us;
	} else if (at == 1 && us - changed >= 20000) {
		sim_want(32, sim_dlg_ink(0, OSD_DLG_Y0, false) && sim_dlg_ink(0, OSD_DLG_Y0, false) < wide);
		sim_dlg_open = false;
		/* the menu comes over the right part of the lines */
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			for (unsigned int j = 40; j < 208; j++)
				for (unsigned int i = SIM_MENU_X / 2; i < 150; i++)
					osd_layer(b)[j * OSD_PITCH + i] = 0x99;
		at = 2;
		changed = us;
	} else if (at == 2 && us - changed >= 40000) {
		for (unsigned int b = 0; b < OSD_BUFS; b++) {
			unsigned int left = 0, menu = 1;

			for (unsigned int j = OSD_DLG_Y0; j < OSD_DLG_Y1 + OSDTEXT_H; j++)
				for (unsigned int i = 0; i < 150; i++) {
					unsigned int v = osd_layer(b)[j * OSD_PITCH + i];

					if (i < SIM_MENU_X / 2)
						left += v != 0;
					else
						menu &= v == 0x99;
				}
			sim_want(33, !left && menu);
		}
		sim_task_exit();
	}
}

/* 0, or the number of the first thing wrong. The caller has cleared .bss. */
int sim_osdtask(void)
{
	*(volatile uint32_t *)OSD_TABLE = osd_buf[0];
	*(volatile uint32_t *)(OSD_TABLE + 4) = osd_buf[1];
	*(volatile uint32_t *)OSD_FLIP_SLOT = OSD_FLIP_JOB;
	osd_flip.current = 0;
	tk.fail = 0;

	sim_draw_both(false);
	osdname_show("Velvia 50");
	sim_run(sim_step_name);

	osdname_pin("<Portra 400>", " MIDDLE ", " GRAIN OFF ");
	sim_run(sim_step_pin);

	osdname_show("Cinestill 800T");
	sim_run(sim_step_next);

	osdname_pin("<Portra 400>", " MIDDLE ", " GRAIN OFF ");
	sim_run(sim_step_menu);

	sim_draw_both(false);
	osdname_show("Velvia 50");
	sim_run(sim_step_flip_menu);

	sim_draw_both(false);
	*(volatile uint32_t *)OSD_TABLE = osd_buf[0] + 4;
	osdname_show("Velvia 50");
	sim_run(sim_step_table);
	*(volatile uint32_t *)OSD_TABLE = osd_buf[0];

	for (unsigned int b = 0; b < OSD_BUFS; b++) {
		for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
			osd_layer(b)[i] = 0;
		sim_mode_box(b, OSDTEXT_BODY * 0x11);
	}
	sim_tag_now = "PORTRA";
	osdname_tag(sim_tag_text);
	sim_run(sim_step_tag);
	osdname_tag(0);

	sim_dialog_screen(OSDTEXT_RAW_INK);
	osdname_hide();	/* the task would show the last name asked for again */
	sim_dlg_first = "<PORTRA 400>";
	osdname_dialog(sim_dlg_up, sim_dlg_text);
	sim_run(sim_step_dialog);
	osdname_dialog(0, 0);
	return tk.fail;
}

/* The idle wrap, on a task that has not wrapped yet: the caller clears .bss first. 0 or wrong. */
int sim_osdidle(void)
{
	*(volatile uint32_t *)OSD_FLIP_SLOT = OSD_FLIP_JOB;
	osd_flip.current = 0;
	tk.fail = 0;
	sim_run(sim_step_idle);
	return tk.fail;
}

/* 0, or the number of the first thing wrong. */
int sim_osdflip(void)
{
	static uint32_t address, block[32];
	volatile uint8_t *job = (volatile uint8_t *)OSD_FLIP_JOB;

	for (unsigned int i = 0; i < (unsigned int)(sim_job_end - sim_job); i++)
		job[i] = sim_job[i];
	block[OSD_FLIP_OSD16 / 4] = (uint32_t)&address;
	osd_new("Velvia 50", 0, 0);
	address = osd_buf[1] & 0x7FFFFFFFu;

	osd_live = false;
	if (!sim_calls(osdflip_entry, block))
		return 1;	/* registers */
	if (sim_job_block != (uint32_t)block)
		return 2;	/* the stock job did not get its block */
	if (sim_painted(1) || osd_flips)
		return 3;
	if (osd_shown != osd_buf[1])
		return 9;	/* noted with no name up */

	osd_live = true;
	sim_job_block = 0;
	if (!sim_calls(osdflip_entry, block) || sim_job_block != (uint32_t)block)
		return 4;
	if (!sim_painted(1) || sim_painted(0) || osd_flips != 1)
		return 5;

	address = 0x2F123400u;
	if (!sim_calls(osdflip_entry, block) || osd_other != address || osd_flips != 1)
		return 6;
	block[OSD_FLIP_OSD16 / 4] = 0;
	if (!sim_calls(osdflip_entry, block) || osd_other != address)
		return 7;
	osd_live = false;
	osd_remove();
	if (sim_painted(1))
		return 8;

	/* the look tag at a flip: into the buffer about to be shown only, not over something else,
	   and out again when the screen is not a shooting screen */
	volatile uint8_t *layer = osd_layer(1);
	volatile uint8_t *spot = layer + OSD_TAG_Y * OSD_PITCH + OSD_TAG_X / 2 + 2 * OSD_PITCH;
	const unsigned int box = OSDTEXT_MODE_Y * OSD_PITCH;
	unsigned int n = 0;

	for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
		osd_layer(0)[i] = layer[i] = 0;
	layer[box + OSDTEXT_MODE_X0 / 2] = OSDTEXT_BODY * 0x11;
	layer[box + OSDTEXT_MODE_X1 / 2] = OSDTEXT_BODY * 0x11;
	osdtext_render(&osd_tag, "PORTRA");
	osd_tag_live = true;
	address = osd_buf[1] & 0x7FFFFFFFu;
	block[OSD_FLIP_OSD16 / 4] = (uint32_t)&address;
	if (!sim_calls(osdflip_entry, block))
		return 10;
	for (unsigned int i = OSD_TAG_Y * OSD_PITCH; i < 240 * OSD_PITCH; i++) {
		n += layer[i] != 0;
		if (osd_layer(0)[i])
			return 11;
	}
	if (!n)
		return 12;
	*spot = SIM_STRIP;
	if (!sim_calls(osdflip_entry, block) || *spot != SIM_STRIP)
		return 13;
	*spot = 0;
	layer[box + OSDTEXT_MODE_X0 / 2] = 0;
	if (!sim_calls(osdflip_entry, block))
		return 14;
	osd_tag_live = false;
	for (unsigned int i = OSD_TAG_Y * OSD_PITCH; i < 240 * OSD_PITCH; i++)
		if (layer[i])
			return 15;
	return 0;
}

/* What the screen holds for the Fn hook: the wrapper in its slot, and buffer 0 on screen, either
   opaque across the name's rows (a menu) or clear (live view). */
void sim_screen(int menu)
{
	/* 0: the plain shooting screen, which the camera has on the second buffer (camera test 74);
	   1: a menu over all the screen; 2: a directional menu (ISO, AF, WB, Drive): about a quarter of the
	   middle box opaque (9 to 28 per cent on the camera), the buffer as on the plain screen;
	   3: the plain screen with the histogram, the whole box opaque but not the edges;
	   4: the crosshair grid, 1 per cent; 5: the level gauge, 55 per cent */
	unsigned int b = menu == 1 ? 0 : 1;

	*(volatile uint32_t *)OSD_FLIP_SLOT = (uint32_t)osdflip_entry;
	osd_shown = osd_buf[b];
	for (unsigned int i = OSD_Y * OSD_PITCH; i < (OSD_Y + OSDTEXT_H) * OSD_PITCH; i++)
		osd_layer(0)[i] = osd_layer(1)[i] = 0;	/* what the last screen left */
	for (unsigned int i = OSD_Y * OSD_PITCH; menu == 1 && i < (OSD_Y + OSDTEXT_H) * OSD_PITCH; i++)
		osd_layer(b)[i] = 0x11;
	/* the middle box starts at byte 50; bytes filled -> share of it opaque (a byte is two of its 120 pixels) */
	static const uint8_t bytes[] = { 0, 0, 15, 60, 1, 33 };	/* 25, 100, 1 and 55 per cent */

	for (unsigned int y = 0; y < OSDTEXT_H; y++)
		for (unsigned int x = 0; x < bytes[menu]; x++)
			osd_layer(b)[(OSD_Y + y) * OSD_PITCH + 50 + x] = 0x11;
}

/* The panel's text as last asked for: the two lines (either may be NULL after a hide). */
const char *sim_panel_line(unsigned int l)
{
	return osd_text[l];
}

/* The panel's three lines through the drawing code: 0, or the number of the first thing wrong. */
int sim_panel_paint(void)
{
	volatile uint8_t *layer = osd_layer(0);

	for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
		layer[i] = 0;
	osd_new("<Portra 400>", " MIDDLE ", "<GRAIN FULL>");
	if (osd_lines != 3 || osd_y(0) != OSD_Y - 2 * OSD_LINE_STEP || osd_y(2) != OSD_Y)
		return 1;
	if (osd_paint(true, true))
		return 2;	/* a clear screen is not a menu */
	for (unsigned int l = 0; l < 3; l++)
		if (!osd_intact(l, 0))
			return 3;
	/* new texts in place, different lines in turn: a line's slot must alternate on its own */
	static const char *const change[4][3] = {
		{ "<PORTRA 400>", " MIDDLE ", "<GRAIN OFF>" },
		{ "<K64>", " MIDDLE ", "<GRAIN OFF>" },
		{ "<K64>", " MIDDLE ", "<GRAIN LOW>" },
		{ "<K64>", " OTHER ", "<GRAIN LOW>" },
	};
	for (unsigned int i = 0; i < 4; i++) {
		const struct osdtext *was[3] = { osd_at[0][0], osd_at[1][0], osd_at[2][0] };
		unsigned int moved = 0;

		osdname_pin(change[i][0], change[i][1], change[i][2]);
		if (!osd_change(0))
			return 5;
		for (unsigned int l = 0; l < 3; l++) {
			if (!osd_intact(l, 0) || !osd_intact(l, 1) || osd_at[l][0] != osd_at[l][1])
				return 6;
			moved += osd_at[l][0] != was[l];
		}
		if (moved != 1)	/* one line differs from the step before */
			return 8;
	}
	/* a flip while line 0 of buffer 0 is being swapped: that one is left alone, the rest painted */
	{
		const struct osdtext *held = osd_at[0][0];

		osd_at[0][0] = 0;
		for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
			layer[i] = 0;
		for (unsigned int l = 0; l < 3; l++)
			osd_put(l, 0, false);
		osd_at[0][0] = held;
		if (osd_intact(0, 0) || !osd_intact(1, 0) || !osd_intact(2, 0))
			return 9;
		osd_put(0, 0, false);
	}
	osdname_show("K64");	/* another number of lines: not in place */
	if (osd_change(0))
		return 7;
	osd_remove();
	for (unsigned int i = 0; i < 240 * OSD_PITCH; i++)
		if (layer[i])
			return 4;
	return 0;
}

/* As the panel's task sees a menu that took the screen. */
void sim_panel_covered(void)
{
	osd_covers++;
}
