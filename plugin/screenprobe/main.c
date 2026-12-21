/*
 * screenprobe: what is on each screen, for the look tag (docs/notes/ep2/17-look-tag.md). A diagnostic, not
 * part of the firmware image: it goes on the card as FILMDEV.BIN, which the FLASH loader runs
 * instead of the flashed plugin, so there are no film looks while it is on the card. It draws nothing.
 *
 * Each release of Fn (Fn FUNCTION at OFF) takes a snapshot: the visible part (320 x 240) of both
 * buffers of the three GUI layers and the display registers, into C:\SCRNnnPp.BIN, and a few lines in
 * C:\FILMFX.LOG. The
 * release is seen in the key driver's queue, so also on screens that never call Fn's handler
 * (playback); whether that handler ran is logged.
 *
 *    p = 0, 1   OSD16 buffers, 4 bits a pixel, 160 bytes a line, 240 lines
 *    p = 2, 3   OSD8 buffers, the same
 *    p = 4, 5   OSD256 first buffer, 8 bits: lines 0..119 and 120..239, 320 bytes a line
 *    p = 6, 7   OSD256 second buffer, the same
 *    p = 8      the display registers 0x000..0x267, 1 KB (0x010, the interrupt status, as 0)
 *
 * It writes to the card, which is not safe while the camera saves a photo (camera test 25): no file
 * is written within SP_SAVE_MS of a still's tone curve build, and there is to be no shooting while
 * a snapshot is being written. A later start continues the numbering.
 */
#include <oly.h>
#include "log.h"

#define SP_KEY_QUEUE 0x603E60F0u	/* the key driver's queue id */
#define SP_MSG_SIZE 12u			/* {u16 flag, u32 event, u32 param} */
#define SP_FN_RELEASE 0x0201000Du
#define SP_VSC_OSD8 0x9BE00034u		/* display registers: buffer addresses less 0x80000000 */
#define SP_VSC_OSD16 0x9BE00038u
#define SP_VSC_OSD256 0x9BE0003Cu
#define SP_SHOOT_INFO 266u		/* the FILM LOOK row's setting */
#define SP_FN_INFO 71u			/* Custom Menu B > Fn FUNCTION */
#define SP_SHOTS 40u
#define SP_PARTS 8u
#define SP_REGS_PART 8u
#define SP_VSC 0x9BE00000u
#define SP_VSC_INTST 0x10u	/* interrupt status: not read */
#define SP_VSC_END 0x268u
#define SP_REG_WORDS 256u
#define SP_SAVE_MS 5000u	/* for the camera to save a photo */
#define SP_LINES 240u
#define SP_SETTLE_MS 500		/* after the release: the screen and the Fn handler */
#define SP_POLL_MS 50
#define SP_LAYERS 3u

struct sp_layer {
	uint32_t table;		/* the firmware's u32[2] of buffer addresses */
	uint32_t buf[2];
};

static const struct sp_layer sp_layers[SP_LAYERS] = {
	{ 0x603F7AE8u, { 0xAF010000u, 0xAF064600u } },	/* OSD16 */
	{ 0x603F7AD8u, { 0xAF0B8C00u, 0xAF10D200u } },	/* OSD8 */
	{ 0x603F7AF8u, { 0xAEEBE800u, 0xAEF67400u } },	/* OSD256 */
};

static struct {
	volatile uint32_t releases;	/* of Fn, in the key queue */
	volatile uint32_t age;		/* ms since a live view build, at the last one */
	volatile uint32_t handled;	/* calls of fn_release */
	volatile uint32_t built_at;
	volatile uint32_t builds;
	volatile uint32_t still_at;	/* timer at the last still's build */
	volatile uint32_t stills;
} st;

static uint32_t sp_regs[SP_REG_WORDS];

/* Set by the simulator test to end the task. */
volatile uint32_t sp_stop;

static uint32_t sp_age(void)
{
	return st.builds ? OLY_TIMER_ELAPSED(st.built_at, OLY_TIMER_NOW()) / 1000u : 999999u;
}

/* Every message any task posts comes through here; msg is {const void *data; u32 size}. */
static int sp_send(unsigned int queue, unsigned int timeout, const unsigned int *msg)
{
	uint32_t keys = oly_rd32(SP_KEY_QUEUE);

	if (queue == keys && keys && msg[1] == SP_MSG_SIZE && msg[0] && !(msg[0] & 3u) &&
	    ((const uint32_t *)msg[0])[1] == SP_FN_RELEASE) {
		st.age = sp_age();
		st.releases = st.releases + 1u;
	}
	return OLY_ORIG(queue_send)(queue, timeout, msg);
}
OLY_HOOK(queue_send, sp_send);

static int sp_fn(void)
{
	st.handled = st.handled + 1u;
	return OLY_ORIG(fn_release)();
}
OLY_HOOK(fn_release, sp_fn);

/* Live view builds: only their time is noted. */
static unsigned int sp_build(void *blk, void *ctrl, unsigned int work)
{
	st.built_at = OLY_TIMER_NOW();
	st.builds = st.builds + 1u;
	return OLY_ORIG(img_curve_build89)(blk, ctrl, work);
}
OLY_HOOK(img_curve_build89, sp_build);

/* Still builds, modes 0 to 5: a photo is about to be saved. */
static unsigned int sp_still(void *blk, void *ctrl, unsigned int work)
{
	st.still_at = OLY_TIMER_NOW();
	st.stills = st.stills + 1u;
	return OLY_ORIG(img_curve_build)(blk, ctrl, work);
}
OLY_HOOK(img_curve_build, sp_still);

/* Until SP_SAVE_MS have passed since the last still. */
static void sp_wait_for_save(void)
{
	bool waited = false;

	while (st.stills &&
	       OLY_TIMER_ELAPSED(st.still_at, OLY_TIMER_NOW()) < SP_SAVE_MS * 1000u) {
		waited = true;
		oly_task_sleep(SP_POLL_MS);
	}
	if (waited)
		oly_log("waited for a photo to be saved");
}

/* "C:\SCRNnnPp.BIN": the loader's file read needs hex digits in characters 5 and 6. */
static void sp_name(char name[16], unsigned int shot, unsigned int part)
{
	static const char form[16] = "C:\\SCRN00P0.BIN";

	for (unsigned int i = 0; i < 16; i++)
		name[i] = form[i];
	name[7] = (char)('0' + shot / 10);
	name[8] = (char)('0' + shot % 10);
	name[10] = (char)('0' + part);
}

/* The first number without a file, SP_SHOTS + 1 if none. */
static unsigned int sp_first_free(void)
{
	unsigned int shot;

	for (shot = 1; shot <= SP_SHOTS; shot++) {
		char name[16];
		void *fp;

		sp_name(name, shot, 0);
		fp = oly_fopen(name, "r");
		if (!fp)
			break;
		oly_fclose(fp);
	}
	return shot;
}

static bool sp_tables_match(void)
{
	for (unsigned int l = 0; l < SP_LAYERS; l++)
		for (unsigned int b = 0; b < 2; b++)
			if (oly_rd32(sp_layers[l].table + 4 * b) != sp_layers[l].buf[b])
				return false;
	return true;
}

/* `lines` lines of `bytes` each from a layer, `pitch` apart: true if the file is written. */
static bool sp_write(unsigned int shot, unsigned int part, uintptr_t from, uint32_t pitch,
		     uint32_t bytes, uint32_t lines)
{
	char name[16];
	bool ok = true;
	void *fp;

	sp_wait_for_save();
	if (!oly_card_io_allowed())
		return false;
	sp_name(name, shot, part);
	fp = oly_fopen(name, "w");
	if (!fp)
		return false;
	for (uint32_t y = 0; y < lines; y++)
		ok &= oly_fwrite((const void *)(from + y * pitch), 1, bytes, fp) == (int)bytes;
	return !oly_fclose(fp) && ok;
}

static void sp_snapshot(unsigned int shot)
{
	unsigned int bad = 0;

	/* before the writes, which take a while */
	for (uint32_t i = 0; i < SP_REG_WORDS; i++)
		sp_regs[i] = i * 4 < SP_VSC_END && i * 4 != SP_VSC_INTST ? oly_rd32(SP_VSC + i * 4) : 0;
	oly_log("shot %u: registers OSD16 %08x, OSD8 %08x, OSD256 %08x", shot,
		  oly_rd32(SP_VSC_OSD16), oly_rd32(SP_VSC_OSD8), oly_rd32(SP_VSC_OSD256));
	oly_log("  build age %u ms at Fn, %u now, builds %u", st.age, sp_age(), st.builds);
	oly_log("  look row %u, Fn FUNCTION %u",
		  (unsigned int)fw_camera_info_get(SP_SHOOT_INFO) & 0xFFFF,
		  (unsigned int)fw_camera_info_get(SP_FN_INFO) & 0xFFFF);
	for (unsigned int p = 0; p < 4; p++) {
		const struct sp_layer *l = &sp_layers[p / 2];

		bad += !sp_write(shot, p, l->buf[p % 2], 480, 160, SP_LINES);
	}
	for (unsigned int p = 4; p < SP_PARTS; p++) {
		uint32_t from = sp_layers[2].buf[(p - 4) / 2] + (p % 2) * (SP_LINES / 2) * 960;

		bad += !sp_write(shot, p, from, 960, 320, SP_LINES / 2);
	}
	bad += !sp_write(shot, SP_REGS_PART, (uintptr_t)sp_regs, 0, sizeof(sp_regs), 1);
	oly_log("shot %u: done, %u files failed", shot, bad);
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int init = oly_log_start();
	int send, fn, build, still;
	uint32_t seen = 0, handled = 0;
	unsigned int shot;
	bool match;

	oly_log("screenprobe: loaded at %08x, %u bytes, log %d", load_base, image_size, init);
	send = oly_hook_install(&oly_hook_queue_send);
	fn = oly_hook_install(&oly_hook_fn_release);
	build = oly_hook_install(&oly_hook_img_curve_build89);
	still = oly_hook_install(&oly_hook_img_curve_build);
	oly_log("hook queue_send %d, fn_release %d, img_curve_build89 %d", send, fn, build);
	oly_log("hook img_curve_build %d", still);
	shot = sp_first_free();
	match = sp_tables_match();
	oly_log("first shot %u, layer addresses match %u", shot, (unsigned int)match);
	oly_log_flush();
	while (!sp_stop) {
		uint32_t n;

		oly_task_sleep(SP_POLL_MS);
		n = st.releases;
		if (n == seen)
			continue;
		oly_task_sleep(SP_SETTLE_MS);
		oly_log("Fn %u: handler ran %u", n, st.handled - handled);
		handled = st.handled;
		if (match && shot <= SP_SHOTS)
			sp_snapshot(shot++);
		oly_log_flush();
		seen = st.releases;	/* a press during a snapshot takes none */
	}
}
