/*
 * RAW Data Edit's dialog with the photo in the picked look. LEFT and RIGHT step the pick (main.c); from the first
 * step on, the photo behind the dialog is developed from its ORF with that look, as Execute would, and put in its
 * place on screen. Recolouring the JPEG on screen would not do: it has the look it was shot with.
 *
 * The route is the camera's own for its Image Overlay preview (FUN_6f5827ee), and our hooks give the look:
 *   1. once per dialog, raw_load reads the ORF into one of the sensor's raw frames;
 *   2. per pick, raw_develop develops it (ucMode 4) at the size of the photo on screen, into our buffer;
 *      a photo the camera shows turned is turned by image_turn, as the camera does it;
 *   3. image_convert puts that into the display frame on screen, where the camera's last pass put the photo:
 *      preview_note, in the hook on img_exec, has noted that pass.
 * The photo as it was is kept, and put back when the dialog goes. An OK during any of this is kept from the camera
 * until our task has finished its step and given all memory back (preview_hold): the camera itself never loads or
 * develops two at a time, and Execute needs the memory (its grain takes 10 of the heap's 16 blocks). Nothing here
 * waits in a hook: a task of its own does all of it.
 *
 * What does not fit is left as it was, with the look's name alone: no pass into the frame seen, a photo
 * not 4:3, no raw frame or heap blocks free, a step that fails.
 * Not in the preview: the grain. Execute itself never comes through here.
 */
#include <oly.h>
#include "log.h"
#include "osdname.h"
#include "osdtext.h"
#include "preview.h"

#define PV_TICK_MS 60
#define PV_STACK 0x2000u	/* the camera's file reading runs on it */
#define PV_VSC_PICTURE 0x9BE00028u	/* the frame shown, less 0x80000000 (test 44's dumps) */
#define PV_LIST_INFO 34u	/* setting: the picture list in playback */
#define PV_FILE_RAW_SIZE 0x40u
#define PV_CANCEL_LOAD 0x60472FC8u	/* u32, set: raw_load, like the camera's other loads, gives up */
#define PV_HEAP_SEM 0x6F1AC6ECu	/* s16; the heap as in grain.c */
#define PV_HEAP_USED 0x603F7C84u
#define PV_HEAP_BLOCKS 16u
#define PV_HEAP_LOW 0xAA53BAE0u
#define PV_HEAP_END (PV_HEAP_LOW + PV_HEAP_BLOCKS * PV_BLOCK)
#define PV_LOAD_RUN 8u		/* raw_load takes 1 block, then 8 in a row, and waits for them */
#define PV_RAW_COUNT 0x603F7968u	/* u8: raw frames taken, of 8 */
#define PV_RAW_MOST 6u		/* one for us, one for Execute */
#define PV_RAW_KIND 5u		/* the overlay preview's */
#define PV_LOAD_KIND 6u
#define PV_SLACK 32u		/* pixels a decoded JPEG may be off 4:3 by */
#define PV_CACHED(a) ((a) - 0x40000000u)
#define PV_CHECK_ROWS 16u
#define PV_KEY_OK 0x04u
#define PV_KEY_PRESS 0x0200u
#define PV_KEY_RELEASE 0x0201u
#define PV_STACK_MARK 0x5AFE57ACu

struct preview_state pv;
static uint32_t pv_stack[PV_STACK / 4];

struct pv_picture {		/* image_convert's src and dst */
	uint32_t at;
	uint16_t pitch, rows, cx, cy, w, h;
};
_Static_assert(sizeof(struct pv_picture) == 0x10, "request");
struct pv_load {
	void *file;
	uint16_t kind, raw;
};
struct pv_develop {
	uint32_t raw;
	uint16_t buffer, pitch, rows, w, h, colour;
};
_Static_assert(sizeof(struct pv_develop) == 0x10, "request");

static const char *const pv_whys[PV_WHYS] = {
	"OK", "NO FRAME", "NO PASS", "NO SIZE", "NO RATIO", "NO CARD", "NO RAW", "NO FRAMES", "NO HEAP",
	"NO LOAD", "NO DEVELOP", "NO TURN", "NO CONVERT", "REDRAWN"
};

static uint32_t pv_in(const void *ctrl)
{
	return ((const uint32_t *)ctrl)[0];
}

static uint32_t pv_out(const void *ctrl)
{
	return ((const uint32_t *)ctrl)[0x10 / 4];
}

bool preview_convert(const void *ctrl)
{
	uint32_t buf = pv.buf;

	return buf && pv_in(ctrl) - buf < PV_BLOCKS * PV_BLOCK;
}

bool preview_own(const void *ctrl)
{
	uint32_t buf = pv.buf;

	return buf && (pv_out(ctrl) - buf < PV_BLOCKS * PV_BLOCK || preview_convert(ctrl));
}

bool preview_busy(void)
{
	return pv.up || pv.busy || pv.held || pv.after;
}

const char *preview_status(void)
{
	const char *step = pv.step;

	if (step)
		return step;
	return pv.state == PV_SKIP && pv.why ? pv_whys[pv.why] : 0;
}

/* Playback turns a photo in memory (image_turn), then puts the result on screen with a pass of its own. */
static unsigned int pv_turn_of(const void *ctrl)
{
	uint32_t flags = ((const uint32_t *)ctrl)[0x34 / 4];

	switch (((const uint8_t *)ctrl)[0x9B]) {
	case 0x1D:
		return flags & 0x200u ? 8 : 6;
	case 0x17:
		return flags == 0x400u ? 3 : 0;
	}
	return 0;
}

static void pv_note_turn(const void *ctrl)
{
	unsigned int turn = pv_turn_of(ctrl), i;
	uint32_t at = pv_out(ctrl);

	for (i = 0; i < PV_TURNS && pv.turned[i].at != at; i++)
		;
	if (i == PV_TURNS) {
		if (!turn)
			return;
		i = pv.turns++ % PV_TURNS;
	}
	pv.turned[i].turn = 0;
	pv.turned[i].at = at;
	pv.turned[i].turn = (uint8_t)turn;
}

static uint8_t pv_turned_at(uint32_t at)
{
	for (unsigned int i = 0; i < PV_TURNS; i++)
		if (pv.turned[i].at == at)
			return pv.turned[i].turn;
	return 0;
}

void preview_note(const void *ctrl)
{
	const uint16_t *h = ctrl;
	uint32_t off = pv_out(ctrl) - PV_FRAME_LOW;
	struct pv_pass *p;

	uint8_t turn;

	if (preview_own(ctrl))
		return;
	turn = pv_turned_at(pv_in(ctrl));
	pv_note_turn(ctrl);		/* also in a frame: playback decodes there too */
	if (off >= PV_FRAMES * PV_FRAME_SIZE)
		return;
	{
		struct pv_note *n = &pv.note[pv.notes++ % PV_NOTES];

		n->out = pv_out(ctrl);
		n->at = ((const uint32_t *)ctrl)[0x70 / 4];
		n->size = ((const uint32_t *)ctrl)[0x74 / 4];
		n->mode = ((const uint8_t *)ctrl)[0x9B];
	}
	p = &pv.pass[off / PV_FRAME_SIZE];
	p->n = p->n + 1;
	p->flags = ((const uint32_t *)ctrl)[0x34 / 4];
	p->mode = ((const uint8_t *)ctrl)[0x9B];
	p->turn = turn;
	p->src_w = h[0x48 / 2];
	p->src_h = h[0x4A / 2];
	p->box_w = h[0x4E / 2];
	p->box_h = h[0x50 / 2];
	p->x = h[0x70 / 2];
	p->y = h[0x72 / 2];
	/* 0: a pass that does not start at a frame, so not the photo */
	p->w = off % PV_FRAME_SIZE ? 0 : h[0x74 / 2];
	p->h = h[0x76 / 2];
	__asm__ volatile("" : : : "memory");
	p->n = p->n + 1;
}

bool preview_hold(const uint32_t key[3], unsigned int timeout)
{
	uint32_t cls = key[1] >> 16;

	if ((key[1] & 0xFFFFu) != PV_KEY_OK)
		return false;
	if (cls == PV_KEY_RELEASE && pv.held) {
		for (unsigned int i = 0; i < 3; i++)
			pv.key[1][i] = key[i];
		pv.released = true;
		return true;
	}
	if (cls != PV_KEY_PRESS || !pv.up)
		return false;
	pv.leave = true;	/* before busy is read: pv_show sets busy, then looks at leave */
	__asm__ volatile("" : : : "memory");
	if (pv.held)
		return true;
	if (!pv.busy)
		return false;
	for (unsigned int i = 0; i < 3; i++)
		pv.key[0][i] = key[i];
	pv.timeout = timeout;
	pv.released = false;
	pv.held = true;
	return true;
}

/* The held OK to the camera, once its dialog is seen; not if that is gone: it would press something else. */
static void pv_post(bool dialog)
{
	if (!pv.held || (pv.up && !dialog))
		return;
	oly_log("preview: OK %u", dialog);
	if (dialog)
		panel_post(pv.key[0], pv.timeout);
	pv.held = false;	/* a release from now on takes the usual way */
	__asm__ volatile("" : : : "memory");
	if (pv.released && dialog)
		panel_post(pv.key[1], pv.timeout);
	pv.released = false;
}

/* Bytes of our stack never used. */
static unsigned int pv_stack_left(void)
{
	unsigned int n = 0;

	while (n < PV_STACK / 4 && pv_stack[n] == PV_STACK_MARK)
		n++;
	return n * 4u;
}

/* The dialog is still ours to draw behind. */
static bool pv_on(void)
{
	return !pv.leave && pv.live == fl_live_builds();
}

/* The frame we draw in is on screen and no pass of the camera's went into it. */
static bool pv_same(void)
{
	return pv.shown_at && (oly_rd32(PV_VSC_PICTURE) | 0x80000000u) == pv.shown_at &&
	       pv.pass[(pv.shown_at - PV_FRAME_LOW) / PV_FRAME_SIZE].n == pv.on.n;
}

static bool pv_ratio(unsigned int w, unsigned int h, unsigned int rw, unsigned int rh, unsigned int slack)
{
	unsigned int a = w * rh, b = h * rw;

	return (a > b ? a - b : b - a) <= slack;
}

static bool pv_four_thirds(unsigned int w, unsigned int h)
{
	return pv_ratio(w, h, 4, 3, 4u * PV_SLACK);
}

/* A 4:3 photo's place on screen, turned: the camera has scaled it for the screen's pixels already, so its source does
   not tell. The screen's are 1:3 (a photo is 960 x 240 there); a television's are square. */
static bool pv_turned_shape(const struct pv_pass *p)
{
	if (p->turn == 3)
		return pv_ratio(p->w, p->h, 4, 1, 64) || pv_ratio(p->w, p->h, 4, 3, 64);
	return pv_ratio(p->w, p->h, 9, 4, 64) || pv_ratio(p->w, p->h, 3, 4, 64);
}

/* Where the photo is on screen, and the size to develop it at. */
static unsigned int pv_find(void)
{
	uint32_t at = oly_rd32(PV_VSC_PICTURE) | 0x80000000u, off = at - PV_FRAME_LOW;
	const struct pv_pass *p;

	if (off >= PV_FRAMES * PV_FRAME_SIZE || off % PV_FRAME_SIZE)
		return PV_NO_FRAME;
	p = &pv.pass[off / PV_FRAME_SIZE];
	pv.on = *p;
	pv.shown_at = at;
	pv.have = false;
	__asm__ volatile("" : : : "memory");
	if (!pv.on.n || (pv.on.n & 1u) || p->n != pv.on.n)
		return PV_NO_PASS;
	p = &pv.on;
	/* The camera's pass is image_convert too (camera test 90, FUN_6f57a9d0 and its like): its rotation flags are the
	   display's, and ours get the same. An upright photo is turned before, so its place is upright. */
	if (((p->x | p->w | p->h) & 1u) || p->w < 64u || p->h < 64u ||
	    (p->w <= p->h && !p->turn) || p->x + p->w > PV_PITCH || p->y + p->h > PV_ROWS)
		return PV_SHAPE;
	/* the part of the source shown; src_w and src_h are its buffer's, which may be larger than the photo */
	if (p->turn ? !pv_turned_shape(p) : !pv_four_thirds(p->box_w, p->box_h))
		return PV_RATIO;
	if (p->turn) {
		if (p->w * p->h * 2u > PV_BLOCK)	/* the turned picture takes the last block */
			return PV_SHAPE;
		pv.dw = PV_TURN_W;
		pv.dh = PV_TURN_H;
		return PV_OK;
	}
	if (p->w <= PV_W && p->h <= PV_H && pv_four_thirds(p->w, p->h)) {
		pv.dw = p->w;
		pv.dh = p->h;
	} else {		/* larger, or pixels that are not square */
		pv.dw = (p->w < PV_W ? p->w : PV_W) & ~15u;
		pv.dh = (uint16_t)(pv.dw * 3u / 4u);
	}
	return PV_OK;
}

/* After one more block is taken, from either end, is there still a run for raw_load? */
static bool pv_heap_room(void)
{
	unsigned int free = 0;

	for (unsigned int i = 0; i < PV_HEAP_BLOCKS; i++)
		if (!oly_rd8(PV_HEAP_USED + i))
			free |= 1u << i;
	for (unsigned int end = 0; end < 2; end++) {
		unsigned int left = free, run = 0, most = 0;

		if (!end)
			left &= left - 1u;
		else
			for (unsigned int i = PV_HEAP_BLOCKS; i--;)
				if (left >> i & 1u) {
					left &= ~(1u << i);
					break;
				}
		for (unsigned int i = 0; i < PV_HEAP_BLOCKS; i++) {
			run = left >> i & 1u ? run + 1u : 0;
			if (run > most)
				most = run;
		}
		if (most < PV_LOAD_RUN)
			return false;
	}
	return true;
}

/* As grain.c's: never waits for blocks. */
static uint32_t pv_take(void)
{
	int sem = *(volatile int16_t *)PV_HEAP_SEM;
	uint32_t a;

	if (fw_sem_wait(sem, -1))
		return 0;
	a = fw_jpeg_heap_find(PV_BLOCKS * PV_BLOCK);
	fw_sem_signal(sem);
	if (a && (a < PV_HEAP_LOW || a > PV_HEAP_END - PV_BLOCKS * PV_BLOCK)) {
		fw_jpeg_heap_free(a);
		return 0;
	}
	return a;
}

static void pv_free(void)
{
	uint32_t a = pv.buf;

	if (pv.raw)
		fw_raw_frame_give(pv.raw);
	pv.raw = 0;
	pv.buf = 0;
	pv.have = false;
	if (a)
		fw_jpeg_heap_free(a);
	pv.busy = false;
}

static uint32_t pv_took(uint32_t since)
{
	return OLY_TIMER_ELAPSED(since, OLY_TIMER_NOW());
}

static unsigned int pv_read(unsigned int *status)
{
	struct pv_load load;
	unsigned int raw;
	uint32_t from;
	void *file;

	pv.step = "FILE";

	if (!oly_card_io_allowed())
		return PV_CARD;
	file = fw_play_file((unsigned int)fw_camera_info_get(PV_LIST_INFO) & 0xFFFF,
			    fw_play_number());
	if ((uint32_t)file >> 28 != 6 || ((uint32_t)file & 3u))
		return PV_NO_RAW;
	*status = fw_play_file_check(file) & 0xFFFF;
	if (*status || !oly_rd32((uint32_t)file + PV_FILE_RAW_SIZE))
		return PV_NO_RAW;
	if (oly_rd8(PV_RAW_COUNT) > PV_RAW_MOST)
		return PV_NO_FRAMES;
	pv.step = "HEAP";
	pv.buf = pv_take();
	if (!pv.buf || !pv_heap_room())
		return PV_NO_HEAP;
	pv.step = "FRAME";
	raw = fw_raw_frame_take(PV_RAW_KIND) & 0xFFFF;
	if (!raw || raw == 0xFF)
		return PV_NO_FRAMES;
	pv.raw = (uint16_t)raw;
	load.file = file;
	load.kind = PV_LOAD_KIND;
	load.raw = pv.raw;
	from = OLY_TIMER_NOW();
	pv.step = "LOADING";
	*status = fw_raw_load(&load) & 0xFFFF;
	pv.us[0] = pv_took(from);
	return *status ? PV_LOAD : PV_OK;
}

/* The develop, and the picture turned as the camera showed it. */
static struct pv_picture pv_picture_at(uint32_t at, unsigned int w, unsigned int h)
{
	return (struct pv_picture){ at, (uint16_t)((w + 15u) & ~15u), (uint16_t)h, (uint16_t)(w / 2u),
				    (uint16_t)(h / 2u), (uint16_t)w, (uint16_t)h };
}

static struct pv_picture pv_turned_picture(void)
{
	uint32_t at = pv.buf + 2u * PV_BLOCK;

	return pv.on.turn == 3 ? pv_picture_at(at, pv.dw, pv.dh) : pv_picture_at(at, pv.dh, pv.dw);
}

static unsigned int pv_turn(void)
{
	struct pv_picture src = pv_picture_at(pv.buf, pv.dw, pv.dh), dst = pv_turned_picture();
	struct {
		struct pv_picture *src, *dst;
		uint32_t cancel;
		uint8_t turn;
	} r = { &src, &dst, (uint32_t)&pv.cancel, pv.on.turn };

	pv.cancel = 0;
	pv.step = "TURNING";
	return fw_image_turn(&r) & 0xFFFF;
}

static unsigned int pv_make(unsigned int *status)
{
	struct pv_develop d;
	unsigned short id = 0;
	uint32_t from = OLY_TIMER_NOW();

	*status = fw_image_buffer_add(&id, pv.buf) & 0xFFFF;
	if (*status)
		return PV_DEVELOP;
	d.raw = pv.raw;
	d.buffer = id;
	d.pitch = (uint16_t)((pv.dw + 15u) & ~15u);
	d.rows = d.h = pv.dh;
	d.w = pv.dw;
	d.colour = 1;
	pv.step = "DEVELOPING";
	*status = fw_raw_develop(&d) & 0xFFFF;
	fw_image_buffer_remove(id);
	if (*status)
		return PV_DEVELOP;
	if (pv.on.turn)
		*status = pv_turn();
	pv.us[1] = pv_took(from);
	return *status ? PV_TURN : PV_OK;
}

/*
 * The photo's part of the frame into our buffer, or back. By hand, for the camera's convert may change colours.
 * Reads go by way of the cache (as in grain.c), flushed before, and after, so that no line of a frame stays.
 * False if the camera drew in the frame meanwhile.
 */
static bool pv_copy(bool back)
{
	uint32_t kept = pv.buf + PV_BLOCK, bytes = pv.on.w * 2u;
	uint32_t frame = pv.shown_at + (pv.on.y * PV_PITCH + pv.on.x) * 2u;
	bool same = true;

	oly_dcache_flush();
	for (unsigned int r = 0; r < pv.on.h && same; r++) {
		uint32_t f = frame + r * PV_PITCH * 2u, k = kept + r * bytes;
		const volatile uint32_t *from = (const volatile uint32_t *)PV_CACHED(back ? k : f);
		volatile uint32_t *to = (volatile uint32_t *)(back ? f : k);

		if (r % PV_CHECK_ROWS == 0)
			same = pv_same();
		for (unsigned int i = 0; i < bytes / 4u && same; i++)
			to[i] = from[i];
	}
	oly_dcache_flush();
	return same && pv_same();
}

static unsigned int pv_put(unsigned int *status)
{
	struct pv_picture src = pv.on.turn ? pv_turned_picture() : pv_picture_at(pv.buf, pv.dw, pv.dh);
	struct pv_picture dst = { pv.shown_at, PV_PITCH, PV_ROWS, (uint16_t)(pv.on.x + pv.on.w / 2u),
				  (uint16_t)(pv.on.y + pv.on.h / 2u), pv.on.w, pv.on.h };
	uint32_t from = OLY_TIMER_NOW();

	pv.cancel = 0;
	pv.step = "CONVERTING";
	*status = fw_image_convert(&src, &dst, 0, (uint32_t)&pv.cancel) & 0xFFFF;
	pv.us[3] = pv_took(from);
	return *status ? PV_CONVERT : PV_OK;
}

/* The photo as it was, if what is on screen is still ours. */
static void pv_back(void)
{
	uint32_t from = OLY_TIMER_NOW();
	bool put = pv.have && pv.live == fl_live_builds() && pv_same() && pv_copy(true);

	oly_log("preview: %s, photo put back %u, %u us", pv.leave ? "OK" : "left", put, pv_took(from));
}

static void pv_skip(unsigned int why, unsigned int status)
{
	pv.why = (uint8_t)why;
	pv.state = PV_SKIP;
	oly_log("preview: none: %s, status %04x", pv_whys[why], status);
	oly_log("  picture %08x, pass %u, mode %u, flags %08x", oly_rd32(PV_VSC_PICTURE), pv.on.n / 2u,
		pv.on.mode, pv.on.flags);
	oly_log("  at %u %u, size %u %u", pv.on.x, pv.on.y, pv.on.w, pv.on.h);
	oly_log("  turned %u", pv.on.turn);
	oly_log("  of %u %u, whole %u %u", pv.on.box_w, pv.on.box_h, pv.on.src_w, pv.on.src_h);
	oly_log("  raw frames taken %u, stack left %u", oly_rd8(PV_RAW_COUNT), pv_stack_left());
	{
		unsigned int map = 0;

		for (unsigned int i = 0; i < PV_HEAP_BLOCKS; i++)
			map |= oly_rd8(PV_HEAP_USED + i) ? 1u << i : 0;
		oly_log("  heap %04x, with our blocks at %08x", map, pv.buf);
	}
	for (uint32_t i = pv.notes < PV_NOTES ? 0 : pv.notes - PV_NOTES; i != pv.notes; i++) {
		const struct pv_note *n = &pv.note[i % PV_NOTES];

		oly_log("  pass to %08x mode %u at %08x size %08x", n->out, n->mode, n->at, n->size);
	}
	if (pv.have)
		pv_back();
	pv_free();
}

/*
 * Leafing through the photos sets the stop flag (FUN_6f578f5e), and only the camera's next load clears it, as its first
 * step (FUN_6f5815a4): with none after it, it is still set here (camera test 92). So clear it as that does, once a
 * load that was to stop has had the time. True while waiting.
 */
static bool pv_stopping(void)
{
	if (!oly_rd32(PV_CANCEL_LOAD)) {
		pv.stopping = false;
		return false;
	}
	if (!pv.stopping) {
		pv.stopping = true;
		pv.stop_at = OLY_TIMER_NOW();
	}
	if (pv_took(pv.stop_at) < PV_STOP_US)
		return true;
	pv.stopping = false;
	*(volatile uint32_t *)PV_CANCEL_LOAD = 0;
	oly_log("preview: stop flag cleared");
	return false;
}

static void pv_show(unsigned int pick)
{
	unsigned int status = 0, why = PV_OK;

	if (pv.state == PV_IDLE || !pv_same()) {
		why = pv_find();
		if (why) {
			pv_skip(why, 0);
			return;
		}
	}
	if (pv.state == PV_IDLE) {
		pv.busy = true;
		__asm__ volatile("" : : : "memory");
		if (!pv_on()) {		/* an OK that came before busy: Execute runs */
			pv.busy = false;
			return;
		}
		why = pv_read(&status);
		if (why) {
			pv_skip(why, status);
			return;
		}
		pv.state = PV_LOADED;
		oly_log("preview: raw %u loaded in %u us, picture %08x", pv.raw, pv.us[0], pv.shown_at);
		oly_log("  at %u %u, size %u %u", pv.on.x, pv.on.y, pv.on.w, pv.on.h);
		oly_log("  mode %u, flags %08x, raw frames taken %u, turned %u", pv.on.mode, pv.on.flags,
			oly_rd8(PV_RAW_COUNT), pv.on.turn);
	}
	if (!pv_on())
		return;
	why = pv_make(&status);
	if (why) {
		pv_skip(why, status);
		return;
	}
	/* another pick meanwhile, or the camera drew: the next turn does it again */
	if (!pv_on() || fl_raw_pick() != pick || !pv_same())
		return;
	if (!pv.have) {
		uint32_t from = OLY_TIMER_NOW();

		if (!pv_copy(false))
			return;
		pv.us[2] = pv_took(from);
		pv.have = true;
	}
	why = pv_put(&status);
	if (why) {
		pv_skip(why, status);
		return;
	}
	pv.shown = (uint8_t)pick;
	oly_log("preview: pick %u, develop %u us, convert %u us", pick, pv.us[1], pv.us[3]);
	oly_log("  save %u us, stack left %u", pv.us[2], pv_stack_left());
}

void preview_tick(void)
{
	bool seen = fl_raw_allowed() && osdname_dialog_seen() == OSDNAME_DIALOG;
	unsigned int pick;

	if (seen) {
		pv.missed = 0;
		if (!pv.up) {
			pv.state = PV_IDLE;
			pv.shown = pv.redraws = 0;	/* the photo itself stands for CURRENT */
			pv.shown_at = 0;
			pv.have = false;
			pv.live = fl_live_builds();
			pv.leave = false;
			pv.why = PV_OK;
			pv.stopping = false;
			pv.up = true;
		}
	} else if (pv.up && ++pv.missed >= PV_GONE) {
		pv.up = false;
	}
	if (pv.up) {
		pv.last = OLY_TIMER_NOW();
		pv.after = true;
	} else if (pv.after && pv_took(pv.last) > (pv.leave ? PV_QUIET_US : PV_LEFT_US)) {
		pv.after = false;
	}
	if (!pv.up || !pv_on()) {
		if (pv.busy) {
			pv_back();
			pv_free();
		}
		pv_post(seen);
		pv.state = PV_SKIP;	/* until the next dialog */
		return;
	}
	if (pv.state == PV_SKIP || !seen)
		return;
	if (pv.state == PV_LOADED && pv.shown_at && !pv_same()) {	/* the camera drew the photo again */
		pv.shown = 0;
		pv.shown_at = 0;
		if (++pv.redraws > PV_REDRAWS) {
			pv_skip(PV_REDRAWN, 0);
			return;
		}
	}
	pick = fl_raw_pick();
	if (pick != pv.shown) {
		if (pv.state == PV_IDLE && pv_stopping())
			return;
		pv_show(pick);
		pv.step = 0;
	}
}

OLY_TASK(flpreview);
void flpreview(void)
{
	for (;;) {
		preview_tick();
		oly_task_sleep(PV_TICK_MS);
	}
}

int preview_start(void)
{
	for (unsigned int i = 0; i < PV_STACK / 4; i++)
		pv_stack[i] = PV_STACK_MARK;
	return oly_task_start("FLPREV", flpreview_task, OLY_LIB_TASK_PRIO, PV_STACK, pv_stack);
}
