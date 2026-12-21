/*
 * grain: film grain on E-P2 stills, a card diagnostic (FILMDEV.BIN), not in the firmware image.
 * It times the grain pass of kern.S on the camera.
 *
 * A still is developed and JPEG-encoded by one image pass (img_exec, ucMode 1) straight from the
 * raw image at ctrl+0, and again with ucMode 0 (docs/ep2-port.md, the grain hook point), so the
 * grain goes into the raw image before the mode 1 pass.
 *
 * FILMFX.CFG `grain.strength`: 0 (the default) is a dry run, which does all the work and writes
 * every word back unchanged; 1..64 writes the grain (24 was the first draft's choice).
 *
 * A buffer that already has its grain is known by a checksum of some of its words, so a second
 * mode 1 pass over it adds none; a new exposure in the same buffer changes the words.
 *
 * FILMFX.LOG is written only after 15 s without a still pass: the camera's own card writes are not
 * safe against ours (camera test 25). Wait for that before switching off.
 */
#include <oly.h>
#include <cfg.h>
#include <log.h>

#include "grain.h"

#define GR_MAX_US 10000000u	/* a pass stops after this long (timer counts, 1 MHz) */
#define GR_CHUNK 16u		/* row pairs between two looks at the clock */
#define GR_QUIET_US 15000000u
#define GR_PASSES 32u	/* the latest passes are listed */
#define GR_BYTES ((GRAIN_H - 1) * GRAIN_ROW_BYTES + GRAIN_GROUPS * 16)
#define GR_SPIN 1000000u
#define GR_BOOT_TICKS 3000	/* about 3 s */
#define GR_CHCTR 0x8070u /* the cache control register (docs/ep2-port.md) */
#define GR_SET_MAX 0x4000u	/* words: the largest set gr_cache reads */
#define GR_SET_READS 0x40000u	/* words read for each set size */
#define GR_DRAM 0x60000000u /* the cached DRAM window (uncached alias 0xA0000000) */
#define GR_DRAM_SIZE 0x10000000u

static OLY_CFG_INT(gr_strength, "grain.strength", 0, 0, GRAIN_STRENGTH_MAX);

struct gr_pass {
	uint32_t in, us, status;
	uint8_t mode;
};

static struct {
	struct gr_pass pass[GR_PASSES];
	volatile uint32_t passes;		/* since the last report */
	volatile bool still;			/* a mode 0/1 pass among them */
	volatile uint32_t shots, retries, skipped, cut;
	volatile uint32_t pairs, us, flush_us, rw_us, skip_frame;
	volatile uint32_t last_still;		/* timer at the last mode 0/1 pass */
	uint32_t done_in, done_sum;		/* the buffer that has its grain */
	uint32_t seed;
} gr_st;

/* 64 words spread over the image, read from DRAM */
static uint32_t gr_sum(uint32_t in)
{
	uint32_t a = (uint32_t)OLY_UNCACHED(in), sum = 0;

	for (unsigned int i = 0; i < 64; i++)
		sum = (sum << 5 | sum >> 27) ^ oly_rd32(a + i * ((GR_BYTES / 64) & ~15u) + 16 * i);
	return sum;
}

/* Every word of the image read and written back as it was: what the memory alone costs. */
static void gr_read_write(uint8_t *base)
{
	volatile uint32_t *p = (volatile uint32_t *)base, *end = p + GR_BYTES / 4;

	while (p < end) {
		uint32_t a = p[0], b = p[1], c = p[2], d = p[3];

		p[0] = a;
		p[1] = b;
		p[2] = c;
		p[3] = d;
		p += 4;
	}
}

static void gr_apply(uint32_t c)
{
	uint32_t in = oly_rd32(c), frame = oly_rd32(c + 0x48), offset, base, t0, t1, done = 0;

	/* the raw image through its cached alias (0x6F.. for the 0xAF.. the camera hands over) */
	offset = in - (uint32_t)OLY_UNCACHED(GR_DRAM);
	base = offset < GR_DRAM_SIZE ? GR_DRAM + offset : in;
	if (frame != (GRAIN_W | GRAIN_H << 16) || (base & 15) ||
	    base - GR_DRAM > GR_DRAM_SIZE - GR_BYTES) {
		gr_st.skipped++;
		gr_st.skip_frame = frame;
		return;
	}
	if (in == gr_st.done_in && gr_sum(base) == gr_st.done_sum) {
		gr_st.retries++;
		return;
	}
	t0 = OLY_TIMER_NOW();
	gr_st.seed ^= t0 | 1;
	oly_dcache_flush(); /* fresh lines: the raw image was written by DMA */
	while (done < GRAIN_PAIRS) {
		uint32_t n = GRAIN_PAIRS - done < GR_CHUNK ? GRAIN_PAIRS - done : GR_CHUNK;

		grain_pairs((uint8_t *)base, done, n, &gr_st.seed);
		done += n;
		if (OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW()) > GR_MAX_US) {
			gr_st.cut++;
			break;
		}
	}
	t1 = OLY_TIMER_NOW();
	oly_dcache_flush(); /* the image processor reads DRAM */
	gr_st.flush_us = OLY_TIMER_ELAPSED(t1, OLY_TIMER_NOW());
	gr_st.us = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	gr_st.pairs = done;
	gr_st.shots++;
	if (!gr_strength && !gr_st.rw_us) { /* once, in the dry run: it lengthens the shot */
		t0 = OLY_TIMER_NOW();
		gr_read_write((uint8_t *)base);
		oly_dcache_flush();
		gr_st.rw_us = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW()) | 1;
	}
	gr_st.done_in = in;
	gr_st.done_sum = gr_sum(base);
}

static unsigned int gr_exec(void *ctrl)
{
	uint32_t c = (uint32_t)ctrl, t0;
	uint8_t mode = (uint8_t)oly_rd8(c + 0x9B);
	struct gr_pass *p;
	unsigned int r;

	if (mode == 8 || mode == 9) /* live view */
		return OLY_ORIG(img_exec)(ctrl);
	if (mode <= 1) {
		gr_st.last_still = OLY_TIMER_NOW();
		gr_st.still = true;
	}
	p = &gr_st.pass[gr_st.passes++ % GR_PASSES];
	p->mode = mode;
	p->in = oly_rd32(c);
	if (mode == 1)
		gr_apply(c);
	t0 = OLY_TIMER_NOW();
	r = OLY_ORIG(img_exec)(ctrl);
	p->us = OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
	p->status = r;
	if (mode <= 1)
		gr_st.last_still = OLY_TIMER_NOW();
	return r;
}
OLY_HOOK(img_exec, gr_exec);

/* The CPU alone: GR_SPIN times two instructions. */
static uint32_t gr_spin(void)
{
	uint32_t n = GR_SPIN, t0 = OLY_TIMER_NOW();

	__asm__ volatile("1:\tadd -1,%0\n\tbne 1b" : "+d"(n));
	return OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW());
}

/* The D-cache's size and what a miss costs: the same number of word reads over 1 to 64 KB. */
static void gr_cache(void)
{
	static uint32_t set[GR_SET_MAX];

	for (uint32_t words = 0x100; words <= GR_SET_MAX; words *= 2) {
		const volatile uint32_t *p = set;
		uint32_t t0, i = 0;

		oly_task_sleep(1);
		oly_dcache_flush();
		t0 = OLY_TIMER_NOW();
		for (uint32_t n = 0; n < GR_SET_READS; n += 4) {
			(void)p[i];
			(void)p[i + 1];
			(void)p[i + 2];
			(void)p[i + 3];
			i = (i + 4) & (words - 1);
		}
		oly_log("%u reads over %u bytes took %u us", GR_SET_READS, 4 * words,
			  OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW()));
	}
}

static void gr_report(void)
{
	uint32_t n = gr_st.passes;

	for (uint32_t i = n > GR_PASSES ? n - GR_PASSES : 0; i < n; i++) {
		const struct gr_pass *p = &gr_st.pass[i % GR_PASSES];

		oly_log("pass mode %u in %08x status %04x us %u", p->mode, p->in, p->status, p->us);
	}
	oly_log("shots %u, retries %u, skipped %u (frame %08x)", gr_st.shots, gr_st.retries,
		  gr_st.skipped, gr_st.skip_frame);
	oly_log("last: %u of %u row pairs in %u us (flush %u us)", gr_st.pairs, GRAIN_PAIRS, gr_st.us,
		  gr_st.flush_us);
	oly_log("passes %u, cut short %u, read+write of the image %u us", n, gr_st.cut,
		  gr_st.rw_us);
	gr_st.passes = 0;
	gr_st.still = false;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int cfg = oly_cfg_init(), r;

	grain_init((uint32_t)gr_strength, OLY_TIMER_NOW());
	oly_log_start();
	oly_log("grain: loaded at %08x, %u bytes, cfg %d, strength %d", load_base, image_size, cfg,
		  gr_strength);
	oly_task_sleep(GR_BOOT_TICKS); /* the camera starts up first; plugin_main must not busy-wait */
	oly_log("%u x 2 instructions took %u us", GR_SPIN, gr_spin());
	oly_log("cache control %04x", oly_rd16(GR_CHCTR));
	gr_cache();
	r = oly_hook_install(&oly_hook_img_exec);
	oly_log("hook img_exec install %d", r);
	oly_log_flush();
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (gr_st.still &&
		    OLY_TIMER_ELAPSED(gr_st.last_still, OLY_TIMER_NOW()) > GR_QUIET_US)
			gr_report();
	}
}
