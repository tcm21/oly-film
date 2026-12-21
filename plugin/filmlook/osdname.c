/*
 * The look's name over live view after an Fn step, for OSD_SHOW_MS.
 *
 * The E-P2's GUI keeps its layers in RAM at fixed addresses, 960 pixels a line, and shows their top
 * left 320 x 240 (docs/ep2-port.md, On-screen display). The live view information is on the OSD16
 * layer, 4 bits a pixel, two buffers: an update is drawn into the other buffer, which is then shown.
 * This task paints the name into both, looks every OSD_POLL_MS whether either was drawn over and
 * paints it again if so (and all of it every OSD_REPAINT_MS), then puts back what was under it. When
 * the new content covers the name's place, a menu has taken the screen and the name goes at once.
 * Nothing is drawn if the firmware's address table does not hold the two buffers.
 *
 * Polling alone leaves the name missing between a redraw and the next look, so the task also wraps
 * the display job that gives the controller a new layer address (OSD_FLIP_*): the name goes into
 * that buffer just before it is shown. The job is reached through a pointer in a RAM table, swapped
 * on the first name shown. It runs from the display's job list, taken to be interrupt context: it
 * only paints.
 *
 * The look panel (panel.c) pins three lines here instead: they stay, one above the other, until it
 * hides them or a menu takes the screen. A new text in as many lines takes the old one's place
 * pixel by pixel (osd_change): taking the lines out and drawing them again was seen as a flicker.
 * Only the lines whose text changed are touched. The flip goes on painting the others meanwhile,
 * and leaves alone the one being swapped (its osd_at entry is null). Interrupts stay on: the swap
 * with them off froze the camera (test 67).
 *
 * The same job says which buffer is on screen, and osdname_menu reads that one, so that Fn can
 * leave the look alone while a menu is up. The wrapper goes in OSD_HOOK_IDLES idle turns after the
 * start, or with the first name.
 *
 * The look tag (osdname_tag) is apart from both: it stays at OSD_TAG_X, OSD_TAG_Y for as long as
 * there is a text for it, on the screens that osdtext_tag_screen takes and only where nothing else
 * is drawn (Live Control's choices are). The display job wrapper paints it into the buffer about to
 * be shown. The camera also redraws parts of a layer on screen, so while the tag is up the task looks
 * every OSD_TAG_POLL_MS whether it was drawn over, and every OSD_TAG_US applies all the rules; it
 * takes the tag out only after the screen has failed them for OSD_TAG_GONE_US, as a redraw leaves
 * the mode box away for a moment.
 */
#include <oly.h>
#include "log.h"
#include "osdname.h"
#include "osdtext.h"

#define OSD_SHOW_US 1500000u
#define OSD_REPAINT_US 20000u
#define OSD_POLL_MS 1		/* while a name shows */
#define OSD_PIN_POLL_MS 5	/* while the panel shows: it may be up for long */
#define OSD_IDLE_MS 30
#define OSD_HOOK_IDLES 100u	/* about 3 s */
#define OSD_STACK 0x1000u
#define OSD_TAG_X 8u		/* left of the shutter speed, on its line */
#define OSD_TAG_Y 217u
#define OSD_TAG_US 20000u
#define OSD_TAG_POLL_MS 5
#define OSD_TAG_GONE_US 40000u

#define OSD_DLG_LINES 2u
#define OSD_DLG_X 101u		/* the lines' middle, left of the buttons */
#define OSD_DLG_Y0 145u		/* level with Execute */
#define OSD_DLG_Y1 178u		/* level with Cancel */

#define OSD_TABLE 0x603F7AE8u	/* the firmware's u32[2] of OSD16 buffer addresses */
#define OSD_BUFS 2u
#define OSD_VSC_SHOWN 0x9BE00038u	/* the address shown, less 0x80000000 (test 48) */
#define OSD_PITCH 480u		/* 960 pixels */
#define OSD_SCREEN_W 320u
#define OSD_Y 190u		/* low middle, over the histogram when that is on */
#define OSD_LINES 3u		/* the panel; the name is one, at OSD_Y */
#define OSD_LINE_STEP 18u	/* between two lines */

static const uint32_t osd_buf[OSD_BUFS] = { 0xAF010000u, 0xAF064600u };

static const char *volatile osd_text[OSD_LINES];	/* top first; [0] null: nothing to show */
static volatile bool osd_pinned;
static volatile uint32_t osd_requests;
static volatile uint32_t osd_covers;
static struct osdtext osd_lines_of[2][OSD_LINES];	/* the ones up, and room for the next */
/* the line buffer b holds; null while the task swaps it */
static const struct osdtext *volatile osd_at[OSD_LINES][OSD_BUFS];
static struct osdunder osd_under[OSD_LINES][OSD_BUFS];
static unsigned int osd_lines;				/* rendered */
/* for the log, since the last new or changed text */
static uint32_t osd_redrawn[OSD_BUFS];	/* lines the task found drawn over */
static uint32_t osd_repaint_shown, osd_repaint_other;	/* of those, in the buffer on screen or not */
static volatile uint32_t osd_repaint_flip;	/* lines the flip found drawn over */
static uint32_t osd_stack[OSD_STACK / 4];
static const char *(*osd_tag_of)(void);
static struct osdtext osd_tag;
static const char *osd_tag_text;	/* what osd_tag holds; null: none */
static volatile bool osd_tag_live;	/* the flip may look at it */
static struct osdname_tag_counts osd_tags;
static uint32_t osd_tag_failed[OSD_BUFS];	/* timer when the screen first failed, 0: it has not */

static bool (*osd_dlg_up)(void);
static void (*osd_dlg_text)(const char *line[2]);
static struct osdtext osd_dlg[OSD_DLG_LINES];
static char osd_dlg_str[OSD_DLG_LINES][OSDTEXT_MAX + 1];
static volatile bool osd_dlg_live;	/* the flip may paint them */

static void osd_request(const char *a, const char *b, const char *c, bool pinned)
{
	osd_text[0] = a;
	osd_text[1] = b;
	osd_text[2] = c;
	osd_pinned = pinned;
	osd_requests++;
}

void osdname_show(const char *s)
{
	osd_request(s, 0, 0, false);
}

void osdname_pin(const char *top, const char *middle, const char *bottom)
{
	osd_request(top, middle, bottom, true);
}

uint32_t osdname_covers(void)
{
	return osd_covers;
}

static bool osd_table_matches(void)
{
	for (unsigned int b = 0; b < OSD_BUFS; b++)
		if (oly_rd32(OSD_TABLE + 4 * b) != osd_buf[b])
			return false;
	return true;
}

static volatile uint8_t *osd_layer(unsigned int b)
{
	return (volatile uint8_t *)osd_buf[b];
}

static unsigned int osd_x(const struct osdtext *t)
{
	return (OSD_SCREEN_W - t->w) / 2u;
}

/* The last line is at OSD_Y, any other above it. */
static unsigned int osd_y(unsigned int l)
{
	return OSD_Y - (osd_lines - 1u - l) * OSD_LINE_STEP;
}

static bool osd_tag_intact(unsigned int b)
{
	return osdtext_intact(&osd_tag, osd_layer(b), OSD_PITCH, OSD_TAG_X, OSD_TAG_Y);
}

/* Paints the tag into buffer b if the spot is free; true if it was not there. A spot with something
   else in it is left alone. The caller has found the screen right. */
static bool osd_tag_put(unsigned int b)
{
	volatile uint8_t *layer = osd_layer(b);
	bool missing = !osd_tag_intact(b);

	if (!osdtext_tag_free(&osd_tag, layer, OSD_PITCH, OSD_TAG_X, OSD_TAG_Y))
		return false;
	osdtext_tag_paint(&osd_tag, layer, OSD_PITCH, OSD_TAG_X, OSD_TAG_Y);
	return missing;
}

static void osd_tag_out(unsigned int b)
{
	osdtext_tag_erase(&osd_tag, osd_layer(b), OSD_PITCH, OSD_TAG_X, OSD_TAG_Y);
}

/* The display job (slot 8 of the table at 0x6038BBBC): entered by `calls` with A0 = its parameter
   block, whose word at +108 points to the OSD16 address it writes to the controller (the buffer's
   address without the top bit), or is null. */
#define OSD_FLIP_SLOT 0x6038BBDCu
#define OSD_FLIP_JOB 0x6F5454D3u
#define OSD_FLIP_OSD16 108u

static struct oly_slot osd_flip = { OSD_FLIP_SLOT, OSD_FLIP_JOB, 0 };
static volatile bool osd_live;		/* a name is up: the flip may paint */
static volatile bool osd_menu;		/* the flip found a menu and took the name off */
static volatile uint32_t osd_flips;	/* flips into one of the buffers while a name was up */
static volatile uint32_t osd_other;	/* the last other address flipped to meanwhile */
static volatile uint32_t osd_shown;	/* the address last flipped to, as osd_buf writes it */

extern void osdflip_entry(void);
__asm__(
	"	.section .text.osdflip,\"ax\"\n"
	"	.global _osdflip_entry\n"
	"_osdflip_entry:\n"
	"	add -16,sp\n"
	"	mov a0,(12,sp)\n"
	"	mov a0,d0\n"
	"	call _osdflip_paint,[],0\n"
	"	mov (12,sp),a0\n"
	"	mov 0x6F5454D3,a1\n"
	"	calls (a1)\n"
	"	add 16,sp\n"
	"	rets\n"
	"	.previous\n");

static bool osd_intact(unsigned int l, unsigned int b)
{
	const struct osdtext *t = osd_at[l][b];

	return !t || osdtext_intact(t, osd_layer(b), OSD_PITCH, osd_x(t), osd_y(l));
}

static void osd_remove(void)
{
	for (unsigned int l = 0; l < osd_lines; l++)
		for (unsigned int b = 0; b < OSD_BUFS; b++) {
			const struct osdtext *t = osd_at[l][b];

			if (t)
				osdtext_restore(t, &osd_under[l][b], osd_layer(b), OSD_PITCH, osd_x(t),
						osd_y(l));
		}
}

/* Paints one line into one buffer; true if what is under it is a menu. */
static bool osd_put(unsigned int l, unsigned int b, bool first)
{
	const struct osdtext *t = osd_at[l][b];

	if (!t)
		return false;
	osdtext_paint(t, &osd_under[l][b], osd_layer(b), OSD_PITCH, osd_x(t), osd_y(l), first);
	/* both: the histogram's box can lie under a whole line */
	if (!osdtext_covered(t, &osd_under[l][b]) ||
	    !osdtext_full_screen(osd_layer(b), OSD_PITCH, osd_y(l)))
		return false;
	osdtext_fill(t, &osd_under[l][b]);
	return true;
}

/* The buffer about to be shown: complete, so the rules are applied at once. */
static void osd_tag_flip(unsigned int b)
{
	if (!osdtext_tag_screen(osd_layer(b), OSD_PITCH))
		osd_tag_out(b);
	else if (osd_tag_put(b))
		osd_tags.flip++;
}

/* What of RAW Data Edit's dialog buffer b holds. */
static unsigned int osd_dlg_bits(unsigned int b)
{
	unsigned int found = osdtext_raw_dialog(osd_layer(b), OSD_PITCH);

	/* the letters are only looked for once the rest is there */
	if (found == OSDTEXT_DIALOG_ALL && osdtext_raw_title(osd_layer(b), OSD_PITCH))
		found |= OSDNAME_DIALOG_RAW;
	return found;
}

unsigned int osdname_dialog_seen(void)
{
	uint32_t shown = oly_rd32(OSD_VSC_SHOWN) | 0x80000000u;

	if (!osd_table_matches())
		return 0;
	for (unsigned int b = 0; b < OSD_BUFS; b++)
		if (shown == osd_buf[b])
			return osd_dlg_bits(b);
	return 0;
}

/* The dialog's lines go only where nothing else is, as the tag does, so taking them out needs
   nothing that was under them (column by column: the next screen may cover part of a line): paints them into buffer b, or takes them out. */
static void osd_dlg_put(unsigned int b, bool in)
{
	for (unsigned int l = 0; l < OSD_DLG_LINES; l++) {
		const struct osdtext *t = &osd_dlg[l];
		unsigned int x = OSD_DLG_X - t->w / 2u, y = l ? OSD_DLG_Y1 : OSD_DLG_Y0;
		volatile uint8_t *layer = osd_layer(b);

		if (!t->w)
			continue;
		if (!in)
			osdtext_column_erase(t, layer, OSD_PITCH, x, y);
		else if (osdtext_tag_free(t, layer, OSD_PITCH, x, y))
			osdtext_tag_paint(t, layer, OSD_PITCH, x, y);
	}
}

__attribute__((used)) void osdflip_paint(const uint8_t *job);
void osdflip_paint(const uint8_t *job)
{
	const uint32_t *next = *(const uint32_t *const *)(job + OSD_FLIP_OSD16);

	if (!next)
		return;
	osd_shown = *next | 0x80000000u;
	if (osd_tag_live)
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			if (osd_shown == osd_buf[b])
				osd_tag_flip(b);
	if (osd_dlg_live)
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			if (osd_shown == osd_buf[b])
				/* the buffer about to show, not the one still on screen */
				osd_dlg_put(b, osd_dlg_up() && osd_dlg_bits(b) == OSDNAME_DIALOG);
	if (!osd_live)
		return;
	for (unsigned int b = 0; b < OSD_BUFS; b++) {
		if (osd_shown != osd_buf[b])
			continue;
		bool menu = false;

		osd_flips++;
		for (unsigned int l = 0; l < osd_lines; l++) {
			osd_repaint_flip += !osd_intact(l, b);
			menu |= osd_put(l, b, false);
		}
		if (menu) {
			osd_live = false;
			osd_menu = true;
			osd_remove();
		}
		return;
	}
	osd_other = *next;
}

void osdname_hide(void)
{
	osd_live = false;	/* at once: the flip paints no more */
	osd_request(0, 0, 0, false);
}

bool osdname_ready(void)
{
	return osd_table_matches();
}

bool osdname_menu(struct osdname_screen *s)
{
	s->shown = osd_shown;
	s->opaque = s->edges = 0;
	/* a slot that is not ours: the address may be old */
	if (oly_rd32(OSD_FLIP_SLOT) != (uint32_t)osdflip_entry)
		return false;
	for (unsigned int b = 0; b < OSD_BUFS; b++) {
		if (s->shown != osd_buf[b])
			continue;
		s->opaque = (uint8_t)osdtext_opaque(osd_layer(b), OSD_PITCH, OSD_Y);
		s->edges = (uint8_t)osdtext_full_screen(osd_layer(b), OSD_PITCH, OSD_Y);
		return osdtext_menu(osd_layer(b), OSD_PITCH, OSD_Y);
	}
	return false;
}

bool osdname_dirmenu(void)
{
	/* camera test 74: with the ISO, AF, WB or Drive menu up the last flip was to the first buffer, on the
	   plain screen (also with histogram or level gauge) to the second. A parity of flips, not a menu flag. */
	return oly_rd32(OSD_FLIP_SLOT) == (uint32_t)osdflip_entry && osd_shown == osd_buf[0];
}

/* Puts the wrapper into the display's job table, once. */
static void osd_hook(void)
{
	static bool hooked;
	static int logged = 1;	/* not a result of oly_slot_replace */
	int r;

	if (hooked || !osd_table_matches())
		return;
	r = oly_slot_replace(&osd_flip, (uint32_t)osdflip_entry);
	hooked = r == 0;
	if (r != logged)
		oly_log("osdname: flip wrapper %d", r);
	logged = r;
}

/* Paints the lines and buffers that were drawn over, or all with `all`; true if a menu took the
   screen. */
static bool osd_paint(bool all, bool first)
{
	bool covered = false;

	for (unsigned int l = 0; l < osd_lines; l++)
		for (unsigned int b = 0; b < OSD_BUFS; b++) {
			bool intact = !first && osd_intact(l, b);

			if (intact && !all)
				continue;
			if (!first && !intact) {
				osd_redrawn[b]++;
				if (osd_shown == osd_buf[b])
					osd_repaint_shown++;
				else
					osd_repaint_other++;
			}
			covered |= osd_put(l, b, first);
		}
	return covered;
}

static void osd_counts_clear(void)
{
	for (unsigned int b = 0; b < OSD_BUFS; b++)
		osd_redrawn[b] = 0;
	osd_repaint_shown = osd_repaint_other = 0;
	osd_repaint_flip = 0;
}

static void osd_counts_log(const char *what, uint32_t polls)
{
	oly_log("osdname: %s: polls %u, redrawn %u and %u", what, (unsigned int)polls,
		       (unsigned int)osd_redrawn[0], (unsigned int)osd_redrawn[1]);
	oly_log("osdname: repainted shown %u, other %u, flip %u", (unsigned int)osd_repaint_shown,
		       (unsigned int)osd_repaint_other, (unsigned int)osd_repaint_flip);
}

/* Lines top first; the first null ends them. */
static void osd_new(const char *a, const char *b, const char *c)
{
	const char *text[OSD_LINES] = { a, b, c };

	for (osd_lines = 0; osd_lines < OSD_LINES && text[osd_lines]; osd_lines++) {
		osdtext_render(&osd_lines_of[0][osd_lines], text[osd_lines]);
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			osd_at[osd_lines][b] = &osd_lines_of[0][osd_lines];
	}
	osd_counts_clear();
	osd_flips = 0;
	osd_other = 0;
	osd_menu = false;
}

static bool osd_same(const struct osdtext *a, const struct osdtext *b)
{
	if (a->w != b->w)
		return false;
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < a->w; i++)
			if (a->pix[j][i] != b->pix[j][i])
				return false;
	return true;
}

/* Puts the requested text in place of the lines that are up, if it has as many; false: it was not
   done, and the lines are to be taken out and drawn anew. */
static bool osd_change(uint32_t polls)
{
	const char *text[OSD_LINES] = { osd_text[0], osd_text[1], osd_text[2] };
	unsigned int n = 0, gone = 0, changed = 0;

	while (n < OSD_LINES && text[n])
		n++;
	if (!n || n != osd_lines || !osd_table_matches())
		return false;
	for (unsigned int l = 0; l < n; l++) {
		/* both buffers hold the same one: the last change finished, or osd_new */
		const struct osdtext *was = osd_at[l][0];
		struct osdtext *next = &osd_lines_of[was == &osd_lines_of[0][l]][l];

		/* rendered while the old line is still up and repainted: it is the slow part */
		osdtext_render(next, text[l]);
		if (osd_same(was, next))
			continue;
		changed++;
		for (unsigned int b = 0; b < OSD_BUFS; b++) {
			if (osd_menu)	/* the flip has taken the lines out */
				return false;
			gone += !osd_intact(l, b);
			osd_at[l][b] = 0;	/* the flip leaves it alone */
			osdtext_swap(was, osd_x(was), next, osd_x(next), &osd_under[l][b],
				     osd_layer(b), OSD_PITCH, osd_y(l));
			osd_at[l][b] = next;
		}
	}
	osd_counts_log("changed", polls);
	oly_log("osdname: changed %u lines, gone %u", changed, gone);
	osd_counts_clear();
	return true;
}

static void osd_end(uint32_t polls)
{
	/* before the restore: the flip must not paint behind it */
	osd_live = false;
	/* also after the flip removed it: a paint of the task's may have been under way */
	osd_remove();
	osd_covers += osd_menu;
	osd_counts_log("shown", polls);
	oly_log("osdname: flips %u, other %08x, menu %u", (unsigned int)osd_flips,
		       (unsigned int)osd_other, (unsigned int)osd_menu);
}

void osdname_tag(const char *(*text)(void))
{
	osd_tag_of = text;
}

void osdname_tag_counts(struct osdname_tag_counts *c)
{
	*c = osd_tags;
}

static void osd_tag_count(unsigned int b)
{
	if (osd_shown == osd_buf[b])
		osd_tags.shown++;
	else
		osd_tags.other++;
}

/* Between the ticks: the tag back where it was drawn over. */
static void osd_tag_watch(void)
{
	for (unsigned int b = 0; b < OSD_BUFS; b++)
		if (!osd_tag_intact(b) && osdtext_tag_screen(osd_layer(b), OSD_PITCH) &&
		    osd_tag_put(b))
			osd_tag_count(b);
}

static void osd_tag_tick(void)
{
	const char *text;

	if (!osd_tag_of || !osd_table_matches())
		return;
	text = osd_tag_of();
	if (text != osd_tag_text) {
		osd_tag_live = false;	/* before the line changes under the flip */
		if (osd_tag_text) {
			for (unsigned int b = 0; b < OSD_BUFS; b++)
				osd_tag_out(b);
			osd_tags.lost += !text;
		}
		osd_tag_text = text;
		if (text)
			osdtext_render(&osd_tag, text);
	}
	if (!text)
		return;
	for (unsigned int b = 0; b < OSD_BUFS; b++) {
		if (osdtext_tag_screen(osd_layer(b), OSD_PITCH)) {
			osd_tag_failed[b] = 0;
			/* a new text is not one that went missing */
			if (osd_tag_put(b) && osd_tag_live)
				osd_tag_count(b);
		} else if (!osd_tag_failed[b]) {
			osd_tag_failed[b] = OLY_TIMER_NOW() | 1u;
		} else if (OLY_TIMER_ELAPSED(osd_tag_failed[b], OLY_TIMER_NOW()) >=
			   OSD_TAG_GONE_US) {
			osd_tags.erased += osd_tag_intact(b);
			osd_tag_out(b);
		}
	}
	osd_tag_live = true;
}

void osdname_dialog(bool (*up)(void), void (*text)(const char *line[2]))
{
	osd_dlg_up = up;
	osd_dlg_text = text;
}

static void osd_dlg_tick(void)
{
	const char *line[OSD_DLG_LINES] = { 0, 0 };
	char want[OSD_DLG_LINES][OSDTEXT_MAX + 1];
	bool same = true, any;

	if (!osd_dlg_up)
		return;
	if (!osd_table_matches()) {
		static bool said;

		if (!said && osd_dlg_up()) {
			said = true;
			oly_log("osdname: dialog: layer addresses differ");
		}
		return;
	}
	if (osd_dlg_up() && osdname_dialog_seen() == OSDNAME_DIALOG) {
		osd_hook();
		osd_dlg_text(line);
	}
	for (unsigned int l = 0; l < OSD_DLG_LINES; l++) {
		unsigned int i = 0;

		for (; line[l] && line[l][i] && i < OSDTEXT_MAX; i++)
			want[l][i] = line[l][i];
		for (; i <= OSDTEXT_MAX; i++)
			want[l][i] = 0;
		for (i = 0; i <= OSDTEXT_MAX; i++)
			same &= want[l][i] == osd_dlg_str[l][i];
	}
	if (!same) {
		osd_dlg_live = false;	/* before the lines change under the flip */
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			osd_dlg_put(b, false);
		for (unsigned int l = 0; l < OSD_DLG_LINES; l++) {
			for (unsigned int i = 0; i <= OSDTEXT_MAX; i++)
				osd_dlg_str[l][i] = want[l][i];
			osdtext_render(&osd_dlg[l], osd_dlg_str[l]);
			if (!want[l][0])
				osd_dlg[l].w = 0;
		}
		/* for camera tests: is there room for the first line in each buffer */
		if (want[0][0])
			oly_log("osdname: dialog: width %u, free %d %d, shown %08x", osd_dlg[0].w,
				  osdtext_tag_free(&osd_dlg[0], osd_layer(0), OSD_PITCH,
						   OSD_DLG_X - osd_dlg[0].w / 2u, OSD_DLG_Y0),
				  osdtext_tag_free(&osd_dlg[0], osd_layer(1), OSD_PITCH,
						   OSD_DLG_X - osd_dlg[0].w / 2u, OSD_DLG_Y0),
				  (unsigned int)osd_shown);
	}
	any = osd_dlg_str[0][0] != 0;
	if (any)
		for (unsigned int b = 0; b < OSD_BUFS; b++)
			osd_dlg_put(b, true);
	osd_dlg_live = any;
}

OLY_TASK(osdname);
void osdname(void)
{
	uint32_t seen = 0, start = 0, repaint = 0, polls = 0, idles = 0;
	bool up = false, tagged = false;
	uint32_t tag_at = 0;

	for (;;) {
		bool first = false, changed = false;

		if (!tagged || OLY_TIMER_ELAPSED(tag_at, OLY_TIMER_NOW()) >= OSD_TAG_US) {
			tag_at = OLY_TIMER_NOW();
			tagged = true;
			osd_tag_tick();
		} else if (osd_tag_live) {
			osd_tag_watch();
		}
		osd_dlg_tick();
		bool request = osd_requests != seen;

		if (request) {
			seen = osd_requests;
			changed = up && osd_change(polls);
		}
		if (changed) {
			/* all of it at once, for the menu check */
			start = OLY_TIMER_NOW();
			repaint = start - OSD_REPAINT_US;
			polls = 0;
		} else if (request) {
			if (up)
				osd_end(polls);
			up = false;
			if (!osd_text[0])
				continue;	/* hidden */
			if (!osd_table_matches()) {
				oly_log("osdname: layer addresses differ: not drawn");
				continue;
			}
			osd_hook();
			osd_new(osd_text[0], osd_text[1], osd_text[2]);
			start = repaint = OLY_TIMER_NOW();
			polls = 0;
			up = first = true;
		}
		if (!up) {
			if (++idles % OSD_HOOK_IDLES == 0)
				osd_hook();
			oly_task_sleep(osd_tag_live || osd_dlg_live ? OSD_TAG_POLL_MS : OSD_IDLE_MS);
			continue;
		}
		uint32_t now = OLY_TIMER_NOW();
		bool all = OLY_TIMER_ELAPSED(repaint, now) >= OSD_REPAINT_US;

		if (all)
			repaint = now;
		polls++;
		if (osd_menu || osd_paint(all, first)) {
			osd_menu = true;
			osd_end(polls);
			up = false;
			continue;
		}
		if (first)
			osd_live = true;
		if (!osd_pinned && OLY_TIMER_ELAPSED(start, now) >= OSD_SHOW_US) {
			osd_end(polls);
			up = false;
			continue;
		}
		oly_task_sleep(osd_pinned ? OSD_PIN_POLL_MS : OSD_POLL_MS);
	}
}

void osdname_start(void)
{
	int id = oly_task_start("OSDNAM", osdname_task, OLY_LIB_TASK_PRIO, OSD_STACK, osd_stack);

	oly_log("osdname: task %d", id);
}
