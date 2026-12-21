/*
 * rawprobe: a log-only probe, not part of the firmware image (it goes on the card as
 * FILMDEV.BIN). It claims no key, draws nothing and changes no byte of a photo.
 *
 *  - every button press and dial turn in the key driver's queue: what RAW Data Edit's dialog test
 *    (osdtext_raw_dialog) says of both OSD16 buffers, read before the camera gets the key;
 *  - each change of what that test says of the buffer on screen, looked at every RP_POLL_MS;
 *  - every still's tone curve build, with its pass mode;
 *  - every call of the EXIF writer: its file type and ImageDescription;
 *  - each release of Fn: the OSD16 buffers and the display registers into C:\SCRNnnPp.BIN, as
 *    screenprobe does (p = 0, 1, 8).
 *
 * The hooks only note things in RAM. The task writes once nothing has happened for RP_QUIET_MS, as
 * a card write while a photo is being saved breaks it (camera test 25).
 */
#include <oly.h>
#include "log.h"
#include "../filmlook/osdtext.c"

#define RP_KEY_QUEUE 0x603E60F0u	/* the key driver's queue id */
#define RP_MSG_SIZE 12u			/* {u16 flag, u32 event, u32 param} */
#define RP_PRESS 0x0200u
#define RP_DIAL 0x0203u
#define RP_FN_RELEASE 0x0201000Du
#define RP_OSD16_TABLE 0x603F7AE8u
#define RP_OSD16_PITCH 480u
#define RP_VSC 0x9BE00000u
#define RP_VSC_OSD16 0x9BE00038u	/* the address shown, less 0x80000000 */
#define RP_VSC_INTST 0x10u		/* interrupt status: not read */
#define RP_VSC_END 0x268u
#define RP_REG_WORDS 256u
#define RP_REGS_PART 8u
#define RP_LINES 240u
#define RP_EXIF_TEXT 0x568u		/* record: ImageDescription, char[32] */
#define RP_EXIF_TYPE 0x6EB8u		/* record: u16, 2 for an ORF */
#define RP_SHOTS 40u
#define RP_RING 96u
#define RP_TEXTS 16u
#define RP_POLL_MS 50
#define RP_SETTLE_MS 500
#define RP_SAVE_MS 5000u		/* for the camera to save a photo */
#define RP_QUIET_MS 6000u
#define RP_PENDING_MS 20000u		/* from a still build to its EXIF call, at most */

static const uint32_t rp_buf[2] = { 0xAF010000u, 0xAF064600u };	/* OSD16 */

enum { RP_KEY, RP_STILL, RP_EXIF, RP_SCREEN };

struct rp_rec {
	uint32_t ms;
	uint32_t a, b, c, d, e;
	uint8_t kind;
};

static struct {
	uint32_t head, tail, dropped;
	uint32_t timer, us, ms;			/* time since the start */
	uint32_t builds, built_ms;		/* live view (modes 8/9) */
	volatile uint32_t releases;		/* of Fn */
	volatile uint32_t still_ms, exif_ms, key_ms;
	volatile bool stilled, exifed;
	volatile bool pending;			/* a still built, its EXIF not yet written */
	uint32_t seen_dialog;			/* of the buffer on screen, as last noted */
	uint32_t texts;
	struct rp_rec ring[RP_RING];
	char text[RP_TEXTS][33];
} st;

static uint32_t rp_regs[RP_REG_WORDS];

/* Set by the simulator test to end the task. */
volatile uint32_t rp_stop;

/* Milliseconds since the start; the task calls it far more often than the timer wraps. */
static uint32_t rp_now(void)
{
	uint32_t psw = oly_irq_save();
	uint32_t t = OLY_TIMER_NOW(), ms;

	st.us += OLY_TIMER_ELAPSED(st.timer, t);
	st.timer = t;
	st.ms += st.us / 1000u;
	st.us %= 1000u;
	ms = st.ms;
	oly_irq_restore(psw);
	return ms;
}

static void rp_note(uint8_t kind, uint32_t ms, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
		    uint32_t e)
{
	uint32_t psw = oly_irq_save();

	if (st.head - st.tail < RP_RING)
		st.ring[st.head++ % RP_RING] = (struct rp_rec){ ms, a, b, c, d, e, kind };
	else
		st.dropped++;
	oly_irq_restore(psw);
}

static uint32_t rp_dialog(unsigned int b)
{
	return osdtext_raw_dialog((const volatile uint8_t *)rp_buf[b], RP_OSD16_PITCH);
}

static bool rp_tables_match(void)
{
	return oly_rd32(RP_OSD16_TABLE) == rp_buf[0] && oly_rd32(RP_OSD16_TABLE + 4) == rp_buf[1];
}

/* Every message any task posts comes through here; msg is {const void *data; u32 size}. */
static int rp_send(unsigned int queue, unsigned int timeout, const unsigned int *msg)
{
	uint32_t keys = oly_rd32(RP_KEY_QUEUE);

	if (queue == keys && keys && msg[1] == RP_MSG_SIZE && msg[0] && !(msg[0] & 3u)) {
		const uint32_t *ev = (const uint32_t *)msg[0];
		uint32_t cls = ev[1] >> 16, now = rp_now();

		if ((cls == RP_PRESS || cls == RP_DIAL) && rp_tables_match())
			rp_note(RP_KEY, now, ev[1], ev[2], oly_rd32(RP_VSC_OSD16),
				rp_dialog(0) << 4 | rp_dialog(1),
				st.builds ? now - st.built_ms : 999999u);
		if (ev[1] == RP_FN_RELEASE)
			st.releases = st.releases + 1u;
		st.key_ms = now;
	}
	return OLY_ORIG(queue_send)(queue, timeout, msg);
}
OLY_HOOK(queue_send, rp_send);

static unsigned int rp_build(void *blk, void *ctrl, unsigned int work)
{
	st.built_ms = rp_now();
	st.builds++;
	return OLY_ORIG(img_curve_build89)(blk, ctrl, work);
}
OLY_HOOK(img_curve_build89, rp_build);

static unsigned int rp_still(void *blk, void *ctrl, unsigned int work)
{
	uint32_t now = rp_now();

	st.still_ms = now;
	st.stilled = true;
	st.pending = true;
	rp_note(RP_STILL, now, ctrl ? oly_rd8((uint32_t)ctrl + 0x9B) : 0xFF, st.builds, 0, 0, 0);
	return OLY_ORIG(img_curve_build)(blk, ctrl, work);
}
OLY_HOOK(img_curve_build, rp_still);

/* Runs in the task that writes the photo: it only copies. */
static void rp_exif(void *rec, void *out)
{
	uint32_t now = rp_now(), slot = st.texts++ % RP_TEXTS;

	for (unsigned int i = 0; i < 32; i++) {
		uint32_t c = oly_rd8((uint32_t)rec + RP_EXIF_TEXT + i);

		st.text[slot][i] = (char)(c >= 0x20 && c < 0x7F ? c : c ? '?' : '.');
	}
	st.exif_ms = now;
	st.exifed = true;
	rp_note(RP_EXIF, now, oly_rd16((uint32_t)rec + RP_EXIF_TYPE), (uint32_t)rec,
		(uint32_t)out, slot, 0);
	OLY_ORIG(exif_serialize)(rec, out);
	st.exif_ms = rp_now();
	st.pending = false;
}
OLY_HOOK(exif_serialize, rp_exif);

/* A develop can take a while between its build and the EXIF call: that counts as saving too. */
static bool rp_saving(uint32_t now)
{
	return (st.pending && now - st.still_ms < RP_PENDING_MS) || (st.stilled && now - st.still_ms < RP_SAVE_MS) ||
	       (st.exifed && now - st.exif_ms < RP_SAVE_MS);
}

/* "C:\SCRNnnPp.BIN": the loader's file read needs hex digits in characters 5 and 6. */
static void rp_name(char name[16], unsigned int shot, unsigned int part)
{
	static const char form[16] = "C:\\SCRN00P0.BIN";

	for (unsigned int i = 0; i < 16; i++)
		name[i] = form[i];
	name[7] = (char)('0' + shot / 10);
	name[8] = (char)('0' + shot % 10);
	name[10] = (char)('0' + part);
}

/* The first number without a file, RP_SHOTS + 1 if none. */
static unsigned int rp_first_free(void)
{
	unsigned int shot;

	for (shot = 1; shot <= RP_SHOTS; shot++) {
		char name[16];
		void *fp;

		rp_name(name, shot, 0);
		fp = oly_fopen(name, "r");
		if (!fp)
			break;
		oly_fclose(fp);
	}
	return shot;
}

/* `lines` lines of `bytes` each, `pitch` apart: true if the file is written. */
static bool rp_write(unsigned int shot, unsigned int part, uintptr_t from, uint32_t pitch,
		     uint32_t bytes, uint32_t lines)
{
	char name[16];
	bool ok = true;
	void *fp;

	while (rp_saving(rp_now()))
		oly_task_sleep(RP_POLL_MS);
	if (!oly_card_io_allowed())
		return false;
	rp_name(name, shot, part);
	fp = oly_fopen(name, "w");
	if (!fp)
		return false;
	for (uint32_t y = 0; y < lines; y++)
		ok &= oly_fwrite((const void *)(from + y * pitch), 1, bytes, fp) == (int)bytes;
	return !oly_fclose(fp) && ok;
}

static void rp_snapshot(unsigned int shot)
{
	unsigned int bad = 0;

	for (uint32_t i = 0; i < RP_REG_WORDS; i++)
		rp_regs[i] = i * 4 < RP_VSC_END && i * 4 != RP_VSC_INTST ? oly_rd32(RP_VSC + i * 4) : 0;
	oly_log("shot %u: screen %08x, dialog %x %x", shot, oly_rd32(RP_VSC_OSD16),
		  rp_dialog(0), rp_dialog(1));
	for (unsigned int p = 0; p < 2; p++)
		bad += !rp_write(shot, p, rp_buf[p], RP_OSD16_PITCH, 160, RP_LINES);
	bad += !rp_write(shot, RP_REGS_PART, (uintptr_t)rp_regs, 0, sizeof(rp_regs), 1);
	oly_log("shot %u: done, %u files failed", shot, bad);
}

/* Notes each change of what the dialog test says of the buffer on screen, key or no key. */
static void rp_watch(void)
{
	uint32_t shown = oly_rd32(RP_VSC_OSD16), found;

	for (unsigned int b = 0; b < 2; b++) {
		if ((shown | 0x80000000u) != rp_buf[b])
			continue;
		found = rp_dialog(b);
		if (found != st.seen_dialog) {
			st.seen_dialog = found;
			rp_note(RP_SCREEN, rp_now(), shown, found, 0, 0, 0);
		}
	}
}

/* The noted records as log lines, in the order they happened. */
static void rp_report(void)
{
	while (st.tail != st.head) {
		const struct rp_rec *r = &st.ring[st.tail % RP_RING];

		if (r->kind == RP_KEY) {
			oly_log("@%u key %08x param %08x", r->ms, r->a, r->b);
			oly_log("  screen %08x, dialog %02x, live view %u ms ago", r->c, r->d, r->e);
		} else if (r->kind == RP_STILL) {
			oly_log("@%u still build, mode %u (live view builds %u)", r->ms, r->a, r->b);
		} else if (r->kind == RP_SCREEN) {
			oly_log("@%u screen %08x, dialog %x", r->ms, r->a, r->b);
		} else {
			oly_log("@%u exif: type %u, rec %08x, out %08x", r->ms, r->a, r->b, r->c);
			oly_log("  text '%s'", (uint32_t)st.text[r->d]);
		}
		st.tail++;
	}
	if (st.dropped) {
		oly_log("dropped %u records", st.dropped);
		st.dropped = 0;
	}
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int init, send, live, still, exif;
	uint32_t seen = 0;
	unsigned int shot;
	bool match;

	st.timer = OLY_TIMER_NOW();
	init = oly_log_start();
	oly_log("rawprobe: loaded at %08x, %u bytes, log %d", load_base, image_size, init);
	send = oly_hook_install(&oly_hook_queue_send);
	live = oly_hook_install(&oly_hook_img_curve_build89);
	still = oly_hook_install(&oly_hook_img_curve_build);
	exif = oly_hook_install(&oly_hook_exif_serialize);
	oly_log("hook queue_send %d, img_curve_build89 %d, img_curve_build %d, exif %d", send, live,
		  still, exif);
	shot = rp_first_free();
	match = rp_tables_match();
	oly_log("first shot %u, layer addresses match %u", shot, (unsigned int)match);
	oly_log_flush();
	while (!rp_stop) {
		uint32_t n, now;

		oly_task_sleep(RP_POLL_MS);
		if (match)
			rp_watch();
		n = st.releases;
		if (n != seen) {
			oly_task_sleep(RP_SETTLE_MS);
			if (match && shot <= RP_SHOTS)
				rp_snapshot(shot++);
			seen = st.releases;	/* a press during a snapshot takes none */
		}
		now = rp_now();
		if (st.head != st.tail && !rp_saving(now) && now - st.key_ms >= RP_QUIET_MS) {
			rp_report();
			oly_log_flush();
		}
	}
}
