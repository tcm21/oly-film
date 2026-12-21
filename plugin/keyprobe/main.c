/*
 * keyprobe: what the camera posts when a button is pressed, for the in-camera editor
 * (docs/notes/ep2/15-in-camera-editor.md). A diagnostic, not part of the firmware image: it goes on the card
 * as FILMDEV.BIN, which the FLASH loader runs instead of the flashed plugin.
 *
 * It hooks queue_send, the call under every task's message posts. A 12-byte message whose second
 * word is an input event (classes 0x02xx: 0x0200 press, 0x0201 release, 0x0202 value, any others)
 * goes to C:\FILMFX.LOG with the queue, the time and the posting stack. (Camera test 21 showed
 * that buttons do not go through appevent_post; the key driver has a queue of its own.)
 *
 * With Fn FUNCTION at OFF, Fn starts a claim window of KP_CLAIM_US (Fn again ends it): presses of
 * OK and the arrows are not sent, nor are their releases. The codes are the camera's own (its key
 * name table at 0x6F369164: OK 4, Up 5, Down 6, Left 7, Rigt 8; Cut1, Fn, 0xD). Whether the camera
 * still reacts to them, held or not, is the question. Only the key driver's own queue is claimed
 * from: a message dropped from another could leave its receiver waiting.
 *
 * Each event also records the driver's mode (in mode 1 it sends no arrow presses at all, only
 * their releases) and two words the UI dispatcher reads, which may tell the screens apart.
 *
 * Nothing is drawn and nothing on the card is changed but the log.
 */
#include <oly.h>
#include "log.h"

#define KP_RING 128u		/* events between two polls; a power of two */
#define KP_MSG_SIZE 12u		/* {u16 flag, u32 event, u32 param} */
#define KP_POLL_TICKS 100
#define KP_CLAIM_US 10000000u
#define KP_FN_INFO 71u		/* Custom Menu B > Fn FUNCTION */
#define KP_FN_OFF 2000u
#define KP_KEY_QUEUE 0x603E60F0u	/* the key driver's queue id (read by its post, 0x6F1C2D27) */
#define KP_KEY_MODE 0x6038983Cu		/* 1: the post drops arrow presses (0x6F1C1FCB) */
#define KP_UI_WORD 0x60450600u		/* read by the UI dispatcher 0x6F371C64 */
#define KP_UI_HALF 0x604505FCu
#define KP_CODE_OK 0x04u	/* claimed: OK .. Right */
#define KP_CODE_RIGHT 0x08u

struct kp_event {
	uint32_t event, param, flag, at, sp, queue;
	uint32_t claimed, mode, ui, ui_half;
};

static struct {
	struct kp_event q[KP_RING];
	volatile uint32_t head, tail, dropped;
	volatile uint32_t fn_entry, fn_arg, fn_calls;
	volatile uint32_t fn_claim;	/* the window after the last Fn press */
	uint32_t last;			/* time of the last event logged */
	uint32_t claim_from;
	bool claiming;
	uint32_t held;			/* claimed codes not yet released, one bit each */
} st;

/* Set by the simulator test to end the task. */
volatile uint32_t kp_stop;

/* Interrupts masked by the caller. */
static void kp_record(const uint32_t *data, uint32_t queue, uint32_t sp, uint32_t claimed)
{
	uint32_t h = st.head;
	struct kp_event *e = &st.q[h & (KP_RING - 1u)];

	if (h - st.tail >= KP_RING) {
		st.dropped++;
		return;
	}
	e->flag = data[0] & 0xFFFFu;
	e->event = data[1];
	e->param = data[2];
	e->at = OLY_TIMER_NOW();
	e->sp = sp;
	e->queue = queue;
	e->claimed = claimed;
	e->mode = oly_rd32(KP_KEY_MODE);
	e->ui = oly_rd32(KP_UI_WORD);
	e->ui_half = oly_rd16(KP_UI_HALF);
	st.head = h + 1u;
}

/* The window as it stands now: it lapses by time, with no event needed. */
static bool kp_window(void)
{
	if (st.claiming && OLY_TIMER_ELAPSED(st.claim_from, OLY_TIMER_NOW()) >= KP_CLAIM_US)
		st.claiming = false;
	return st.claiming;
}

/* 1: the event is kept from the camera. Interrupts masked by the caller. */
static uint32_t kp_claim(uint32_t cls, uint32_t code)
{
	uint32_t bit;

	if (code < KP_CODE_OK || code > KP_CODE_RIGHT)
		return 0;
	bit = 1u << code;
	if (cls == 0x0201u) {
		if (!(st.held & bit))
			return 0;
		st.held &= ~bit;
		return 1;
	}
	if (cls != 0x0200u || !kp_window())
		return 0;
	st.held |= bit;
	return 1;
}

/* Every message any task posts comes through here: nothing but a look at the size for most, no
   blocking calls, a small frame. msg is {const void *data; u32 size}. */
static int kp_send(unsigned int queue, unsigned int timeout, const unsigned int *msg)
{
	uint32_t claimed = 0;

	if (msg[1] == KP_MSG_SIZE && msg[0] && !(msg[0] & 3u)) {
		const uint32_t *data = (const uint32_t *)msg[0];
		uint32_t cls = data[1] >> 16;

		if (cls >= 0x0200u && cls <= 0x02FFu) {
			uint32_t psw = oly_irq_save();

			if (queue == oly_rd32(KP_KEY_QUEUE))
				claimed = kp_claim(cls, data[1] & 0xFFFFu);
			kp_record(data, queue, (uint32_t)&psw, claimed);
			oly_irq_restore(psw);
		}
	}
	return claimed ? 0 : OLY_ORIG(queue_send)(queue, timeout, msg);
}
OLY_HOOK(queue_send, kp_send);

/* Fn pressed on a screen whose state table has this handler. The camera (test 21) calls it with
   the table's own entry in A0, which says which table it is, and 1 in D0. */
static int kp_fn(void *entry, unsigned int arg)
{
	st.fn_entry = (uint32_t)entry;
	st.fn_arg = arg;
	st.fn_calls++;
	if (((unsigned int)fw_camera_info_get(KP_FN_INFO) & 0xFFFF) == KP_FN_OFF) {
		uint32_t psw = oly_irq_save();

		st.claiming = !kp_window();
		st.claim_from = OLY_TIMER_NOW();
		oly_irq_restore(psw);
	}
	st.fn_claim = st.claiming;
	return OLY_ORIG(fn_press)(entry, arg);
}
OLY_HOOK(fn_press, kp_fn);

static void kp_drain(void)
{
	static uint32_t fn_logged, dropped_logged;

	if (fn_logged != st.fn_calls) {
		fn_logged = st.fn_calls;
		oly_log("Fn press %u: entry %08x arg %08x, claim %u", fn_logged,
			       st.fn_entry, st.fn_arg, st.fn_claim);
		oly_log("  key queue %u mode %u", oly_rd32(KP_KEY_QUEUE),
			       oly_rd32(KP_KEY_MODE));
	}
	while (st.tail != st.head) {
		const struct kp_event *e = &st.q[st.tail & (KP_RING - 1u)];
		uint32_t ms = OLY_TIMER_ELAPSED(st.last, e->at) / 1000u;

		st.last = e->at;
		oly_log("ev %08x param %08x queue %u claimed %u", e->event, e->param,
			       e->queue, e->claimed);
		oly_log("  +%u ms sp %08x flag %x", ms, e->sp, e->flag);
		oly_log("  mode %u ui %08x %04x", e->mode, e->ui, e->ui_half);
		st.tail++;
	}
	if (dropped_logged != st.dropped) {
		dropped_logged = st.dropped;
		oly_log("dropped %u", dropped_logged);
	}
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int init = oly_log_start();
	int post, fn;

	oly_log("keyprobe: loaded at %08x, %u bytes, log %d", load_base,
		       image_size, init);
	post = oly_hook_install(&oly_hook_queue_send);
	fn = oly_hook_install(&oly_hook_fn_press);
	oly_log("hook queue_send install %d, fn_press install %d", post, fn);
	oly_log_flush();
	st.last = OLY_TIMER_NOW();	/* the first event is timed from here */
	while (!kp_stop) {
		oly_task_sleep(KP_POLL_TICKS);
		kp_drain();
	}
	kp_drain();
	oly_log("keyprobe: done");
	oly_log_flush();
}
