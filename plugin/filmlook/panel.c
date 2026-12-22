/*
 * The look panel: Fn in live view opens three lines over the histogram's place,
 *
 *    <Portra 400>       the marked line takes LEFT and RIGHT
 *     STRENGTH 100%
 *    *     GRAIN LOW           OFF, LOW, STANDARD, HIGH
 *
 * UP and DOWN pick the line, LEFT and RIGHT change it, OK or Fn closes. So do any other button
 * (which the camera also gets), a menu on screen, ART or SCN and PANEL_IDLE_US without a key.
 *
 * Keys: the key driver posts {u16 flag, u32 event, u32 param} to its own queue through queue_send
 * (camera test 22: press 0x0200cccc, release 0x0201cccc; OK 4, Up 5, Down 6, Left 7, Right 8, Fn
 * 0xD). While the panel is open the hook keeps OK and the arrows from the camera, and everything
 * else of a key it has kept until its release, also if the panel has closed meanwhile. A held key
 * sends no repeats, so it is one step. The dial is left to the camera.
 *
 * The hook only notes keys; the panel's task applies them (the settings change only in a task) and draws
 * through osdname.c. The same hook takes LEFT and RIGHT on RAW Data Edit's dialog (fl_raw_key),
 * panel or not. Fn's release handler opens and closes it: that handler runs on shooting
 * screens and menus, not in playback or RAW Data Edit (test 22), and main.c leaves menus out.
 */
#include <oly.h>
#include "log.h"
#include "osdname.h"
#include "osdtext.h"
#include "panel.h"
#include "preview.h"

#define PANEL_KEY_QUEUE 0x603E60F0u	/* the key driver's queue id (its post, 0x6F1C2CA7) */
#define PANEL_MSG_SIZE 12u
#define PANEL_PRESS 0x0200u
#define PANEL_RELEASE 0x0201u
#define PANEL_OK 0x04u
#define PANEL_UP 0x05u
#define PANEL_DOWN 0x06u
#define PANEL_LEFT 0x07u
#define PANEL_RIGHT 0x08u
#define PANEL_FN 0x0Du
#define PANEL_IDLE_US 10000000u
#define PANEL_TICK_MS 20
#define PANEL_RING 16u
#define PANEL_STACK 0x1000u
#define PANEL_LINES 3u
enum { PANEL_LOOK, PANEL_STRENGTH, PANEL_GRAIN };

enum { PANEL_WHY_FN, PANEL_WHY_OK, PANEL_WHY_KEY, PANEL_WHY_MENU, PANEL_WHY_IDLE, PANEL_WHY_MODE };
static const char *const panel_why[] = { "Fn", "OK", "another button", "menu", "idle", "mode" };

static struct {
	bool installed;
	volatile bool open;	/* the hook claims while set */
	volatile uint8_t why;	/* of the last close */
	volatile uint8_t code;	/* of the button that closed it */
	volatile uint32_t opens;
	/* written at head by the hook, taken at tail by the task */
	volatile uint8_t q[PANEL_RING];
	volatile uint32_t head, tail;
	uint32_t held;		/* kept codes not yet released, one bit each (hook only) */
	/* the task's */
	bool up;
	unsigned int sel;	/* the marked line, kept between openings */
	uint32_t seen, idle_from, covers;
	char text[2][PANEL_LINES][OSDTEXT_MAX + 1];	/* drawn from one while the other is built */
	unsigned int buf;
} pn;

static uint32_t panel_stack[PANEL_STACK / 4];

bool panel_ready(void)
{
	return pn.installed;
}

bool panel_open(void)
{
	return pn.open;
}

static void panel_close(unsigned int why)
{
	if (!pn.open)
		return;
	pn.why = (uint8_t)why;
	pn.open = false;
	osdname_hide();
}

void panel_toggle(void)
{
	if (pn.open) {
		panel_close(PANEL_WHY_FN);
	} else if (pn.installed && osdname_ready()) {
		pn.opens++;
		pn.open = true;
	}
}

/* The key driver's task: true if the camera is not to get this event. */
static bool panel_key(uint32_t event)
{
	uint32_t cls = event >> 16, code = event & 0xFFFFu;
	uint32_t bit = code >= PANEL_OK && code <= PANEL_RIGHT ? 1u << code : 0;

	if (pn.held & bit) {
		if (cls == PANEL_RELEASE)
			pn.held &= ~bit;
		if (cls != PANEL_PRESS)	/* a press again: the release was lost */
			return true;
		pn.held &= ~bit;
	}
	/* before the camera: on RAW Data Edit's dialog its RIGHT would run Execute */
	if (cls == PANEL_PRESS && (code == PANEL_LEFT || code == PANEL_RIGHT) &&
	    fl_raw_key(code == PANEL_LEFT ? -1 : 1)) {
		pn.held |= bit;
		return true;
	}
	if (cls != PANEL_PRESS || !pn.open || code == PANEL_FN)
		return false;
	if (!bit) {
		pn.code = (uint8_t)code;
		panel_close(PANEL_WHY_KEY);
		return false;
	}
	pn.held |= bit;
	if (pn.head - pn.tail < PANEL_RING) {
		pn.q[pn.head & (PANEL_RING - 1u)] = (uint8_t)code;
		pn.head = pn.head + 1u;
	}
	return true;
}

/* Every message any task posts comes through here: one load and compare for all but the key
   driver's queue. msg is {const void *data; u32 size}. */
static int panel_send(unsigned int queue, unsigned int timeout, const unsigned int *msg)
{
	uint32_t keys = oly_rd32(PANEL_KEY_QUEUE);

	if (queue == keys && keys && msg[1] == PANEL_MSG_SIZE && msg[0] && !(msg[0] & 3u) &&
	    (preview_hold((const uint32_t *)msg[0], timeout) ||
	     panel_key(((const uint32_t *)msg[0])[1])))
		return 0;
	return OLY_ORIG(queue_send)(queue, timeout, msg);
}
OLY_HOOK(queue_send, panel_send);

void panel_post(const uint32_t key[3], unsigned int timeout)
{
	const unsigned int msg[2] = { (unsigned int)key, PANEL_MSG_SIZE };

	OLY_ORIG(queue_send)(oly_rd32(PANEL_KEY_QUEUE), timeout, msg);
}

static char *panel_put(char *d, const char *end, const char *s)
{
	while (*s && d < end)
		*d++ = *s++;
	return d;
}

static const char *const panel_grain[] = { "OFF", "LOW", "STANDARD", "HIGH" };	/* as the menu */

static void panel_draw(void)
{
	char (*text)[OSDTEXT_MAX + 1] = pn.text[pn.buf ^= 1];
	unsigned int row = fl_row_get();
	int amount = fl_amount_get();
	char num[5];
	char *d, *end;
	unsigned int n = sizeof(num) - 1;

	d = text[0];
	end = d + OSDTEXT_MAX;
	d = panel_put(d, end, pn.sel == 0 ? "<" : " ");
	d = panel_put(d, end - 1, fl_row_label(row));
	d = panel_put(d, end, pn.sel == 0 ? ">" : " ");
	*d = 0;

	num[n] = 0;
	{
		unsigned int v = (unsigned int)amount;

		do {
			num[--n] = (char)('0' + v % 10);
			v /= 10;
		} while (v && n);
	}
	d = text[1];
	end = d + OSDTEXT_MAX;
	d = panel_put(d, end, pn.sel == 1 ? "<STRENGTH " : " STRENGTH ");
	d = panel_put(d, end, amount ? num + n : "OFF");	/* 0%: as the menu */
	d = panel_put(d, end, amount ? "%" : "");
	d = panel_put(d, end, pn.sel == 1 ? ">" : " ");
	*d = 0;

	amount = fl_grain_get();
	d = text[2];
	end = d + OSDTEXT_MAX;
	d = panel_put(d, end, pn.sel == PANEL_GRAIN ? "<GRAIN " : " GRAIN ");
	d = panel_put(d, end, panel_grain[amount]);
	d = panel_put(d, end, pn.sel == PANEL_GRAIN ? ">" : " ");
	*d = 0;
	osdname_pin(text[0], text[1], text[2]);
}

static void panel_change(int dir)
{
	unsigned int row = fl_row_get(), count = fl_row_count();

	if (pn.sel == PANEL_LOOK) {
		row = (row + count + (unsigned int)dir) % count;
		fl_row_set(row);
		oly_log("panel: row %u: %s", row, fl_row_label(row));
	} else if (pn.sel == PANEL_GRAIN) {
		fl_grain_step(dir);
		oly_log("panel: grain %d", fl_grain_get());
	} else {
		fl_amount_step(dir);
		oly_log("panel: strength %d", fl_amount_get());
	}
}

static void panel_closed(void)
{
	pn.up = false;
	oly_log("panel: closed: %s (%x)", panel_why[pn.why],
		       (unsigned int)(pn.why == PANEL_WHY_KEY ? pn.code : 0));
}

void panel_tick(void)
{
	struct osdname_screen screen;
	bool changed = false;

	if (pn.up && (!pn.open || pn.seen != pn.opens))
		panel_closed();
	if (!pn.open) {
		pn.tail = pn.head;
		return;
	}
	if (!pn.up) {
		pn.up = true;
		pn.seen = pn.opens;
		pn.idle_from = OLY_TIMER_NOW();
		pn.covers = osdname_covers();
		oly_log("panel: opened");
		changed = true;
	}
	while (pn.open && pn.tail != pn.head) {
		unsigned int code = pn.q[pn.tail & (PANEL_RING - 1u)];

		pn.tail = pn.tail + 1u;
		pn.idle_from = OLY_TIMER_NOW();
		if (code == PANEL_OK) {
			panel_close(PANEL_WHY_OK);
		} else if (code == PANEL_UP || code == PANEL_DOWN) {
			pn.sel = (pn.sel + (code == PANEL_UP ? PANEL_LINES - 1u : 1u)) % PANEL_LINES;
			changed = true;
		} else {
			panel_change(code == PANEL_LEFT ? -1 : 1);
			changed = true;
		}
	}
	if (pn.open && (fl_menu_up(&screen) || osdname_covers() != pn.covers))
		panel_close(PANEL_WHY_MENU);
	if (pn.open && fl_mode_locked())
		panel_close(PANEL_WHY_MODE);
	if (pn.open && OLY_TIMER_ELAPSED(pn.idle_from, OLY_TIMER_NOW()) >= PANEL_IDLE_US)
		panel_close(PANEL_WHY_IDLE);
	if (!pn.open) {
		panel_closed();
		return;
	}
	if (changed) {
		panel_draw();
		if (!pn.open)	/* a button closed it while it was drawn */
			osdname_hide();
	}
}

OLY_TASK(flpanel);
void flpanel(void)
{
	for (;;) {
		panel_tick();
		oly_task_sleep(PANEL_TICK_MS);
	}
}

int panel_start(void)
{
	int r = oly_hook_install(&oly_hook_queue_send);

	if (r)
		return r;
	r = oly_task_start("FLPANL", flpanel_task, OLY_LIB_TASK_PRIO, PANEL_STACK,
			     panel_stack);
	if (r < 0) {
		oly_hook_remove(&oly_hook_queue_send);
		return r;
	}
	pn.installed = true;
	return 0;
}
