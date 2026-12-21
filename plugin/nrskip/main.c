/*
 * nrskip: stills developed without the noise filter, so that their grain is the sensor's own noise.
 * A card diagnostic (FILMDEV.BIN), not in the firmware image.
 *
 * Grainy Film adds no grain: it skips the noise filter (pass unit 6) and develops with a hard curve
 * (docs/ep2-port.md, Grainy Film). Unit 6's block builder (nr_build) skips the unit for Grainy
 * Film's code in the work block, so for the JPEG passes (ucMode 0 and 1) this puts that code there
 * around the camera's own call and puts the camera's back after. Live view is left alone. The
 * curve and the sharpening stay the camera's.
 *
 * Colour: skipping the unit leaves colour noise, and the JPEG comes out blocky (camera test 33).
 * So FILMFX.CFG `nrskip.cycle=on` instead keeps the unit and weakens part of its block, a
 * different variant for each shot, counted from switching on:
 *   0 stock, 1 brightness filtering at half, 2 brightness filtering off, 3 colour filtering off,
 *   4 the whole unit skipped, then 0 again.
 * The block has two sets of layers: the first, which the camera's Noise Filter setting scales,
 * is brightness, and the second colour (camera test 34).
 * A layer is a threshold and two weights, the filtered and the original share; weakening one
 * scales the threshold and moves filtered share to original share, as the camera's Off does.
 *
 * FILMFX.CFG `nrskip.on=off` only logs. FILMFX.LOG lists what the builder saw (the Noise Filter
 * value, the ISO band) after 15 s without a still pass: the camera's own card writes are not safe
 * against ours (camera test 25). Wait for that before switching off.
 */
#include <oly.h>
#include <cfg.h>
#include <log.h>

#define NR_EXPOSE 0x20u	  /* work block: ucExpose, the art filter or scene code */
#define NR_NF 0x23u	  /* the Noise Filter setting */
#define NR_ISO_BAND 0x1Au /* 0..7 from the sensitivity */
#define NR_GRAINY 0x4Au	  /* Grainy Film stills */
#define NR_GRAINY_MOVIE 0x53u
#define NR_PASSES 64u	  /* the latest passes are listed */
#define NR_VARIANTS 5u
#define NR_NONE 0xFFu	  /* no variant: not cycling, or not a JPEG pass */
#define NR_LAYERS_AT 68u  /* the layers' part of the block */
#define NR_LAYER_WORDS 18u
#define NR_QUIET_US 15000000u

static OLY_CFG_BOOL(nr_on, "nrskip.on", 1);
static OLY_CFG_BOOL(nr_cycle, "nrskip.cycle", 0);

/* The layers' offsets in the block: a u16 threshold, then the filtered and the original share. */
static const uint8_t nr_luma[] = { 72, 84, 96, 104 }, nr_chroma[] = { 116, 128, 136 };

struct nr_pass {
	uint8_t mode, code, band, skipped;
	int8_t nf;
	uint8_t variant;
	uint32_t layers[NR_LAYER_WORDS];	/* as the camera built them, variant 0, mode 0 */
};

static struct {
	struct nr_pass pass[NR_PASSES];
	volatile uint32_t passes;	/* since the last report */
	volatile bool still;		/* a mode 0/1 pass among them */
	volatile uint32_t last_still;	/* timer at the last one */
	uint32_t shots;			/* mode 0 passes since switching on */
} nr_st;

/* keep: 256ths of the layer's filtering to leave. */
static void nr_weaken(volatile uint8_t *blk, const uint8_t *layer, unsigned int layers, unsigned int keep)
{
	for (unsigned int i = 0; i < layers; i++) {
		volatile uint8_t *l = blk + layer[i];
		volatile uint16_t *threshold = (volatile uint16_t *)l;
		unsigned int filtered = l[2], left = filtered * keep >> 8, original = l[3] + filtered - left;

		*threshold = (uint16_t)((uint32_t)*threshold * keep >> 8);
		l[2] = (uint8_t)left;
		l[3] = (uint8_t)(original > 255 ? 255 : original);
	}
}

static unsigned int nr_build(void *blk, void *ctrl, unsigned int work)
{
	volatile uint8_t *local = (volatile uint8_t *)work;
	uint8_t mode = (uint8_t)oly_rd8((uint32_t)ctrl + 0x9B), code = local[NR_EXPOSE];
	struct nr_pass *p = &nr_st.pass[nr_st.passes++ % NR_PASSES];
	bool jpeg = mode <= 1, grainy = code == NR_GRAINY || code == NR_GRAINY_MOVIE;
	uint8_t variant = nr_cycle && jpeg ? (uint8_t)(nr_st.shots % NR_VARIANTS) : NR_NONE;
	bool skip = jpeg && (nr_cycle ? variant == 4 : nr_on);
	unsigned int r;

	p->mode = mode;
	p->code = code;
	p->band = local[NR_ISO_BAND];
	p->nf = (int8_t)local[NR_NF];
	p->skipped = skip;
	p->variant = variant;
	if (skip)
		local[NR_EXPOSE] = NR_GRAINY;
	r = OLY_ORIG(nr_build)(blk, ctrl, work);
	local[NR_EXPOSE] = code;
	if (variant != NR_NONE && !skip && !grainy) {
		volatile uint8_t *block = (volatile uint8_t *)blk;

		if (variant == 0 && mode == 0)
			for (unsigned int i = 0; i < NR_LAYER_WORDS; i++)
				p->layers[i] = ((volatile uint32_t *)(block + NR_LAYERS_AT))[i];
		else if (variant == 1)
			nr_weaken(block, nr_luma, sizeof(nr_luma), 128);
		else if (variant == 2)
			nr_weaken(block, nr_luma, sizeof(nr_luma), 0);
		else if (variant == 3)
			nr_weaken(block, nr_chroma, sizeof(nr_chroma), 0);
	}
	if (nr_cycle && mode == 0)
		nr_st.shots++;
	if (jpeg) {
		nr_st.last_still = OLY_TIMER_NOW();
		nr_st.still = true;
	}
	return r;
}
OLY_HOOK(nr_build, nr_build);

static void nr_report(void)
{
	uint32_t n = nr_st.passes;

	for (uint32_t i = n > NR_PASSES ? n - NR_PASSES : 0; i < n; i++) {
		const struct nr_pass *p = &nr_st.pass[i % NR_PASSES];

		oly_log("mode %u nf %d iso band %u code %02x", p->mode, p->nf, p->band, p->code);
		if (p->skipped)
			oly_log("  noise filter skipped");
		if (p->variant != NR_NONE)
			oly_log("  variant %u", p->variant);
		if (p->variant == 0 && p->mode == 0)
			for (unsigned int w = 0; w < NR_LAYER_WORDS; w += 3)
				oly_log("  +%u: %08x %08x %08x", NR_LAYERS_AT + 4 * w,
					  p->layers[w], p->layers[w + 1], p->layers[w + 2]);
	}
	oly_log("passes %u", n);
	nr_st.passes = 0;
	nr_st.still = false;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int cfg = oly_cfg_init(), r;

	oly_log_start();
	oly_log("nrskip: loaded at %08x, %u bytes, cfg %d", load_base, image_size, cfg);
	oly_log("on %d, cycle %d", nr_on, nr_cycle);
	r = oly_hook_install(&oly_hook_nr_build);
	oly_log("hook nr_build install %d", r);
	oly_log_flush();
	if (r)
		return;
	for (;;) {
		oly_task_sleep(1000);
		if (nr_st.still &&
		    OLY_TIMER_ELAPSED(nr_st.last_still, OLY_TIMER_NOW()) > NR_QUIET_US)
			nr_report();
	}
}
