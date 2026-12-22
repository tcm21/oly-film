/*
 * The camera's own grain texture (the one its Grainy Film filter adds) on a still made with a look: the
 * finished route of plugin/grainmix, camera tests 81 to 84. The FILM GRAIN row's LOW, STANDARD and HIGH mix it in
 * at weights 0x20, 0x40 and 0x80 of 0x100 (test 82's three). For a shot with grain, the hook on img_exec
 *   1. takes 10 blocks of the JPEG heap without waiting, or, when there is no such run (RAW + JPEG leaves 3), two
 *      raw frames side by side that no shot is using;
 *   2. develops the raw frame there (ucMode 4), look and all: the camera's builders run, with our hooks;
 *   3. reads 241,152 bytes of the texture from flash into the space left before the picture, and
 *      makes a strip of 84 picture rows from it, each row from a random place;
 *   4. mixes the strip into the picture in place, 72 rows a pass (img_mix, the camera's ucMode 24),
 *      starting each pass at a random place in the strip, so that no repeat shows;
 *   5. runs the picture through the camera's convert pass (ucMode 23) in 21 bands from the top, each written
 *      GR_SHIFT bytes lower, over the strip; the hook on img_block_convert gives these passes a curve that
 *      takes the texture's mean brightness off again;
 *   6. encodes the picture for each call of the camera's retry loop (ucMode 21), then frees.
 * About 1.2 s more than the camera's own pass. Whatever does not fit (no room in either, as in a burst;
 * other sizes; ISO above 2304; a step that fails) is the camera's own shot: the raw frame is untouched, and
 * nr_build's hook (main.c) gives that shot the noise filter grain, for it acts in ucMode 0 and 1 only.
 */
#include <oly.h>
#include "log.h"
#include "grain.h"
#include "preview.h"

#define GR_CTRL 0x6047D0B0u		/* the stills JPEG's IMG_CTRL (FUN_6f59f239) */
#define GR_WH (3024u << 16 | 4032u)
#define GR_FLAGS_OK 0x00800000u		/* the one flag plain P shots have */
#define GR_TOO_BIG 0x2D70u		/* and 0x2D71: FUN_6f1ede17 runs the pass again */
#define GR_HEAP_SEM 0x6F1AC6ECu		/* s16, as FUN_6f204720 reads it */
#define GR_IMG_SEM 0x6F1AC6EEu		/* s16, as img_exec reads it: one pass at a time */
#define GR_HEAP_USED 0x603F7C84u	/* 16 bytes, one per block */
#define GR_HEAP_LOW 0xAA53BAE0u
#define GR_HEAP_END (GR_HEAP_LOW + 16u * 0x278C00u)
/* The sensor's raw frames: class 0 of the camera's buffer pools (FUN_6f204106). FUN_6f2049a6 takes the lowest free
   one, FUN_6f2052a2 gives it back; the shutter's calls hold the semaphore (FUN_6f21bf2c, FUN_6f21c004). */
#define GR_FRAME_SEM 0x6F1AC704u	/* s16 */
#define GR_FRAMES 8u
#define GR_FRAME_LOW 0xA0AE1EE0u
#define GR_FRAME_SIZE 0x134B380u
#define GR_FRAME_USED 0x603F7960u	/* 8 bytes, one per frame */
#define GR_FRAME_COUNT 0x603F7968u	/* u8, how many are taken */
#define GR_FRAMES_BUSY 3u		/* with more taken than this, the shutter needs the rest */
_Static_assert(GR_BLOCKS <= 2 * GR_FRAME_SIZE, "the picture and its texture fit two frames");
#define GR_QUIET_US 15000000u
#define GR_QUIET_MAX_US 40000000u

struct grain_state gr_st;

const uint16_t gr_weight[GRAIN_LEVELS + 1] = { 0, 0x20, 0x40, 0x80 };

/* Brightness 0..255 to 0..1023 for each weight: less the texture's mean (about 25.8 x weight / 0x100), eased back to
 * white from 190 up with a cube, so that bright areas are lifted little (test 85's smooth step gave +9 at 220, this
 * gives +4). Constant, one each: the camera loads a curve again only when its address changes
 * (FUN_6f1f5b0f). */
const uint16_t gr_curve[GRAIN_LEVELS][256] = {
	{	/* weight 0x20: x - 3.2 */
		0, 0, 0, 0, 3, 7, 11, 15, 19, 23, 27, 31, 35, 39, 43, 47,
		51, 55, 59, 63, 67, 71, 75, 79, 83, 87, 91, 95, 99, 103, 107, 111,
		115, 119, 123, 127, 131, 135, 140, 144, 148, 152, 156, 160, 164, 168, 172, 176,
		180, 184, 188, 192, 196, 200, 204, 208, 212, 216, 220, 224, 228, 232, 236, 240,
		244, 248, 252, 256, 260, 264, 268, 272, 276, 280, 284, 288, 292, 296, 300, 304,
		308, 312, 316, 320, 324, 328, 332, 336, 340, 344, 348, 352, 356, 360, 364, 368,
		372, 376, 380, 384, 388, 392, 396, 400, 404, 408, 412, 416, 420, 424, 428, 432,
		436, 440, 444, 448, 452, 456, 460, 464, 468, 472, 476, 481, 485, 489, 493, 497,
		501, 505, 509, 513, 517, 521, 525, 529, 533, 537, 541, 545, 549, 553, 557, 561,
		565, 569, 573, 577, 581, 585, 589, 593, 597, 601, 605, 609, 613, 617, 621, 625,
		629, 633, 637, 641, 645, 649, 653, 657, 661, 665, 669, 673, 677, 681, 685, 689,
		693, 697, 701, 705, 709, 713, 717, 721, 725, 729, 733, 737, 741, 745, 749, 753,
		757, 761, 765, 769, 773, 777, 781, 785, 789, 793, 798, 802, 806, 810, 814, 818,
		822, 826, 830, 834, 838, 842, 846, 850, 854, 859, 863, 867, 871, 875, 879, 883,
		888, 892, 896, 900, 904, 909, 913, 917, 921, 926, 930, 934, 938, 943, 947, 951,
		956, 960, 965, 969, 973, 978, 982, 987, 991, 996, 1000, 1005, 1009, 1014, 1018, 1023,
	},
	{	/* weight 0x40: x - 6.5 */
		0, 0, 0, 0, 0, 0, 0, 2, 6, 10, 14, 18, 22, 26, 30, 34,
		38, 42, 46, 50, 54, 58, 62, 66, 70, 74, 78, 82, 86, 90, 94, 98,
		103, 107, 111, 115, 119, 123, 127, 131, 135, 139, 143, 147, 151, 155, 159, 163,
		167, 171, 175, 179, 183, 187, 191, 195, 199, 203, 207, 211, 215, 219, 223, 227,
		231, 235, 239, 243, 247, 251, 255, 259, 263, 267, 271, 275, 279, 283, 287, 291,
		295, 299, 303, 307, 311, 315, 319, 323, 327, 331, 335, 339, 343, 347, 351, 355,
		359, 363, 367, 371, 375, 379, 383, 387, 391, 395, 399, 403, 407, 411, 415, 419,
		423, 427, 431, 435, 439, 444, 448, 452, 456, 460, 464, 468, 472, 476, 480, 484,
		488, 492, 496, 500, 504, 508, 512, 516, 520, 524, 528, 532, 536, 540, 544, 548,
		552, 556, 560, 564, 568, 572, 576, 580, 584, 588, 592, 596, 600, 604, 608, 612,
		616, 620, 624, 628, 632, 636, 640, 644, 648, 652, 656, 660, 664, 668, 672, 676,
		680, 684, 688, 692, 696, 700, 704, 708, 712, 716, 720, 724, 728, 732, 736, 740,
		744, 748, 752, 756, 760, 764, 769, 773, 777, 781, 785, 789, 793, 797, 801, 805,
		809, 813, 817, 821, 826, 830, 834, 838, 842, 847, 851, 855, 859, 864, 868, 872,
		876, 881, 885, 890, 894, 898, 903, 907, 912, 916, 921, 925, 930, 935, 939, 944,
		949, 953, 958, 963, 968, 973, 978, 982, 987, 992, 997, 1002, 1008, 1013, 1018, 1023,
	},
	{	/* weight 0x80: x - 12.9 */
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 8,
		12, 16, 20, 24, 28, 32, 37, 41, 45, 49, 53, 57, 61, 65, 69, 73,
		77, 81, 85, 89, 93, 97, 101, 105, 109, 113, 117, 121, 125, 129, 133, 137,
		141, 145, 149, 153, 157, 161, 165, 169, 173, 177, 181, 185, 189, 193, 197, 201,
		205, 209, 213, 217, 221, 225, 229, 233, 237, 241, 245, 249, 253, 257, 261, 265,
		269, 273, 277, 281, 285, 289, 293, 297, 301, 305, 309, 313, 317, 321, 325, 329,
		333, 337, 341, 345, 349, 353, 357, 361, 365, 369, 373, 378, 382, 386, 390, 394,
		398, 402, 406, 410, 414, 418, 422, 426, 430, 434, 438, 442, 446, 450, 454, 458,
		462, 466, 470, 474, 478, 482, 486, 490, 494, 498, 502, 506, 510, 514, 518, 522,
		526, 530, 534, 538, 542, 546, 550, 554, 558, 562, 566, 570, 574, 578, 582, 586,
		590, 594, 598, 602, 606, 610, 614, 618, 622, 626, 630, 634, 638, 642, 646, 650,
		654, 658, 662, 666, 670, 674, 678, 682, 686, 690, 694, 698, 702, 706, 710, 714,
		719, 723, 727, 731, 735, 739, 743, 747, 751, 755, 759, 763, 767, 771, 775, 780,
		784, 788, 792, 796, 801, 805, 809, 814, 818, 823, 827, 831, 836, 840, 845, 850,
		854, 859, 864, 868, 873, 878, 883, 888, 893, 898, 903, 908, 913, 919, 924, 929,
		935, 940, 946, 951, 957, 962, 968, 974, 980, 986, 992, 998, 1004, 1010, 1017, 1023,
	},
};

static uint32_t gr_heap_map(void)
{
	uint32_t map = 0;

	for (unsigned int i = 0; i < 16; i++)
		if (oly_rd8(GR_HEAP_USED + i))
			map |= 1u << i;
	return map;
}

/* FUN_6f204720 without its wait: 0 when there is no run of blocks long enough. */
static uint32_t gr_take(void)
{
	int sem = *(volatile int16_t *)GR_HEAP_SEM;
	uint32_t a;

	if (fw_sem_wait(sem, -1))
		return 0;
	a = fw_jpeg_heap_find(GR_BLOCKS);
	fw_sem_signal(sem);
	if (a && (a < GR_HEAP_LOW || a > GR_HEAP_END - GR_BLOCKS)) {
		fw_jpeg_heap_free(a);
		return 0;
	}
	return a;
}

static unsigned int gr_frame_map(void)
{
	unsigned int map = 0;

	for (unsigned int i = 0; i < GR_FRAMES; i++)
		if (oly_rd8(GR_FRAME_USED + i))
			map |= 1u << i;
	return map;
}

/* Marks our pair taken or free, as the camera's own two functions do; the frame semaphore is held. */
static void gr_mark(unsigned int first, unsigned int taken)
{
	uint32_t psw = oly_irq_save();

	*(volatile uint8_t *)(GR_FRAME_USED + first) = (uint8_t)taken;
	*(volatile uint8_t *)(GR_FRAME_USED + first + 1) = (uint8_t)taken;
	*(volatile uint8_t *)GR_FRAME_COUNT += taken ? 2 : -2;
	oly_irq_restore(psw);
}

/*
 * Two raw frames side by side, marked taken so that the shutter goes round them; never waits for one. The
 * same memory has other names (classes 4, 8, 0xA and 0xC, for other modes), with counts of their own: only while
 * nobody uses those, and this still's raw is itself a frame of class 0, do the 8 marks tell who is where.
 */
static uint32_t gr_take_frames(uint32_t raw)
{
	int sem = *(volatile int16_t *)GR_FRAME_SEM;
	unsigned int own = (raw - GR_FRAME_LOW) / GR_FRAME_SIZE, map, i;

	if (own >= GR_FRAMES || raw != GR_FRAME_LOW + own * GR_FRAME_SIZE || fw_sem_wait(sem, -1))
		return 0;
	map = gr_frame_map();
	gr_st.frames = (uint8_t)map;
	gr_st.other_pools = oly_rd8(0x603F7A17u) | oly_rd8(0x603F7A35u) << 8 |
			    oly_rd8(0x603F7A65u) << 16 | oly_rd8(0x603F7ABCu) << 24;
	if ((map >> own & 1) && !gr_st.other_pools && oly_rd8(GR_FRAME_COUNT) <= GR_FRAMES_BUSY)
		for (i = 0; i + 1 < GR_FRAMES; i++)
			if (!(map >> i & 3)) {
				gr_mark(i, 1);
				gr_st.frame = (uint8_t)(i + 1);
				break;
			}
	gr_st.frames_held = (uint8_t)gr_frame_map();
	fw_sem_signal(sem);
	return gr_st.frame ? GR_FRAME_LOW + (gr_st.frame - 1u) * GR_FRAME_SIZE : 0;
}

static void gr_drop(void)
{
	uint32_t a = gr_st.picture;
	unsigned int frame = gr_st.frame;

	gr_st.picture = 0;
	gr_st.frame = 0;
	if (frame) {
		int sem = *(volatile int16_t *)GR_FRAME_SEM;
		int r = fw_sem_wait(sem, -1);

		gr_mark(frame - 1, 0);
		if (!r)
			fw_sem_signal(sem);
	} else if (a) {
		fw_jpeg_heap_free(a);
	}
}

static void gr_set8(uint8_t *c, unsigned int at, unsigned int v)
{
	c[at] = (uint8_t)v;
}

static void gr_set16(uint8_t *c, unsigned int at, unsigned int v)
{
	*(uint16_t *)(c + at) = (uint16_t)v;
}

/*
 * Our short passes in a row. Through img_exec each one also waited about 15 ms, most likely for a live view
 * pass that was let in between (tests 83 and 84). So the semaphore is held over several, and given up after
 * GR_HOLD_US, less than the camera's own stills passes take.
 */
static unsigned int gr_hold(void)
{
	if (gr_st.held)
		return 0;
	if (fw_sem_wait(*(volatile int16_t *)GR_IMG_SEM, -1))
		return 0xFFFE;
	gr_st.held = 1;
	gr_st.held_since = OLY_TIMER_NOW();
	return 0;
}

static void gr_release(void)
{
	if (gr_st.held) {
		gr_st.held = 0;
		fw_sem_signal(*(volatile int16_t *)GR_IMG_SEM);
	}
}

/* img_exec, for a pass of ours while we hold its semaphore */
static unsigned int gr_pass(void *ctrl)
{
	const volatile uint32_t *cancel = ((const volatile uint32_t **)ctrl)[0x38 / 4];

	if (cancel && *cancel)
		return 0x2D10;
	return (uint16_t)fw_img_pass(ctrl);
}

static void gr_breathe(void)
{
	if (OLY_TIMER_ELAPSED(gr_st.held_since, OLY_TIMER_NOW()) > GR_HOLD_US)
		gr_release();
}

bool grain_own(const void *ctrl)
{
	return ctrl == gr_st.sub;
}

bool grain_after_develop(const void *ctrl)
{
	/* the mix's IMG_CTRL is img_mix's own; while we hold the semaphore no other pass runs */
	return gr_st.held || (grain_own(ctrl) && ((const uint8_t *)ctrl)[0x9B] != 4);
}

static unsigned int gr_develop(const uint32_t *ctrl)
{
	uint32_t *w = gr_st.sub;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = ctrl[i];
	w[0x10 / 4] = gr_st.image;
	gr_set8((uint8_t *)w, 0x9B, 4);
	return OLY_ORIG(img_exec)(w);
}

static unsigned int gr_encode(uint32_t *ctrl)
{
	uint32_t *w = gr_st.sub, had_size, had_status;
	uint8_t *c = (uint8_t *)w;
	unsigned int r;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = gr_st.image;
	w[0x1C / 4] = ctrl[0x1C / 4];
	w[0x2C / 4] = had_size = ctrl[0x2C / 4];	/* the budget; the JPEG's size after the pass */
	w[0x38 / 4] = ctrl[0x38 / 4];			/* points at the cancel word */
	w[0x3C / 4] = ctrl[0x3C / 4];
	had_status = w[0x44 / 4] = ctrl[0x44 / 4];
	gr_set16(c, 0x46, 4032);
	gr_set16(c, 0x48, 4032);
	gr_set16(c, 0x4A, 3024);
	gr_set16(c, 0x4E, 4032);
	gr_set16(c, 0x50, 3024);
	gr_set16(c, 0x52, 2016);
	gr_set16(c, 0x54, 1512);
	w[0x68 / 4] = GR_WH;
	w[0x74 / 4] = GR_WH;
	gr_set16(c, 0x8A, 100);
	gr_set16(c, 0x8C, *(uint16_t *)((uint8_t *)ctrl + 0x8C));
	/* 3 on a normal still's first call, which only measures and returns 0x2D70, then 1 */
	gr_set8(c, 0x8E, ((uint8_t *)ctrl)[0x8E]);
	gr_set8(c, 0x8F, 4);
	gr_set8(c, 0x9B, 21);
	r = OLY_ORIG(img_exec)(w);
	if (w[0x2C / 4] != had_size)
		ctrl[0x2C / 4] = w[0x2C / 4];
	/* the status half only: +0x46 beside it is the input's width */
	if ((uint16_t)w[0x44 / 4] != (uint16_t)had_status)
		*(uint16_t *)((uint8_t *)ctrl + 0x44) = (uint16_t)w[0x44 / 4];
	return r;
}

/* One band through the camera's convert pass, in the size it has: FUN_6f5a026d's ctrl for a colour picture. */
static unsigned int gr_convert(const uint32_t *ctrl, uint32_t in, uint32_t out, unsigned int rows)
{
	uint32_t *w = gr_st.sub;
	uint8_t *c = (uint8_t *)w;

	for (unsigned int i = 0; i < GR_CTRL_WORDS; i++)
		w[i] = 0;
	w[0] = in;
	w[0x10 / 4] = out;
	w[0x34 / 4] = 0x20000000u;	/* puts the colour unit, and so the curve, in the route */
	w[0x38 / 4] = ctrl[0x38 / 4];
	w[0x3C / 4] = ctrl[0x3C / 4];
	gr_set16(c, 0x46, 4032);
	gr_set16(c, 0x48, 4032);
	gr_set16(c, 0x4A, rows);
	gr_set16(c, 0x4E, 4032);
	gr_set16(c, 0x50, rows);
	gr_set16(c, 0x52, 2016);
	gr_set16(c, 0x54, rows / 2);
	w[0x68 / 4] = w[0x74 / 4] = (uint32_t)rows << 16 | 4032u;
	gr_set16(c, 0x8A, 100);
	gr_set8(c, 0x9B, 23);
	return gr_pass(w);
}

/* Our curve, in our convert passes only (img_exec hands the caller's ctrl on), and no sharpening of the
   grain: the block still has the develop's. */
static void gr_block(void *blk, void *ctrl)
{
	uint32_t *b = blk;

	OLY_ORIG(img_block_convert)(blk, ctrl);
	if (!grain_own(ctrl) || ((uint8_t *)ctrl)[0x9B] != 23)
		return;
	gr_st.bands++;
	b[0x4C / 4] = 0;
	b[0xE0 / 4] = (uint32_t)gr_curve[gr_st.level - 1];
}
OLY_HOOK(img_block_convert, gr_block);

static unsigned int gr_random(unsigned int below)
{
	gr_st.random = gr_st.random * 1664525u + 1013904223u;
	return (gr_st.random >> 8) % below;
}

/*
 * The strip: brightness from the texture, colour 0, because the mix adds plain bytes (test 80). Whole
 * words, as FUN_6f59d1dd does it: the memory is uncached. Only the source is read by way of the cache
 * (twice as fast, test 32): flushed first, for the last shot's lines are still there, and never written.
 * False when a byte is not the texture's.
 */
static bool gr_widen(uint32_t source, uint32_t strip)
{
	volatile uint32_t *to = (volatile uint32_t *)strip;
	uint32_t seen = 0;

	source -= 0x40000000u;		/* 0xA... to its cached address, 0x6... */
	oly_dcache_flush();
	for (unsigned int row = 0; row < GR_STRIP_ROWS; row++) {
		const volatile uint32_t *from =
			(const volatile uint32_t *)source + gr_random((GR_SOURCE - 4032u) / 4 + 1);

		for (unsigned int i = 0; i < 4032u / 4; i++) {
			uint32_t v = *from++;

			seen |= v;
			*to++ = (v & 0xFF) | (v & 0xFF00) << 8;
			*to++ = (v >> 16 & 0xFF) | (v >> 24) << 16;
		}
	}
	return !(seen & 0xC0C0C0C0u);
}

static void gr_time(unsigned int step, uint32_t *since)
{
	uint32_t now = OLY_TIMER_NOW();

	gr_st.us[step] = OLY_TIMER_ELAPSED(*since, now);
	*since = now;
}

/* Develop, texture, mix, curve. 0, or the step that failed, with its status. */
static unsigned int gr_make(uint32_t *ctrl, unsigned int *status)
{
	uint32_t strip = gr_st.picture, source = strip + GR_STRIP, t = OLY_TIMER_NOW(), flash;
	struct gr_mix *m = &gr_st.mix;

	gr_st.random += t;		/* another grain after each switching on */
	gr_st.seed = gr_st.random;
	flash = GR_TEXTURE + gr_random((GR_TEXTURE_SIZE - GR_SOURCE) / 512u + 1) * 512u;
	gr_st.image = gr_st.picture + GR_SHIFT;
	*status = gr_develop(ctrl);
	gr_time(GR_DEVELOP, &t);
	if (*status)
		return GR_DEVELOP;

	*status = (uint16_t)fw_flash_read(source, flash, GR_SOURCE, 0x101);
	gr_time(GR_LOAD, &t);
	if (*status)
		return GR_LOAD;
	if (!gr_widen(source, strip))
		return GR_CHECK;
	gr_time(GR_CHECK, &t);

	for (unsigned int i = 0; i < GR_PASSES; i++) {
		m->in1 = m->out = gr_st.image + i * GR_MIX_ROWS * GR_ROW;
		/* in steps of 0x100 bytes: the camera's own second inputs are aligned well */
		m->in2 = strip + gr_random((GR_STRIP_ROWS - GR_MIX_ROWS) * GR_ROW / 0x100u + 1) * 0x100u;
		m->cancel = ctrl[0x38 / 4];
		m->w = m->w2 = 4032;
		m->h = m->h2 = GR_MIX_ROWS;
		m->weight1 = 0x100;
		m->weight2 = gr_weight[gr_st.level];
		m->code = 0x10;
		m->kind = 0;		/* plain bytes; 1 turns white black (test 84) */
		*status = gr_hold();
		if (!*status)
			*status = (uint16_t)fw_img_mix(m);	/* comes back to gr_exec */
		if (*status)
			return GR_MIX;
		gr_breathe();
	}
	gr_release();
	gr_time(GR_MIX, &t);

	gr_st.bands = 0;
	for (unsigned int i = 0; i < GR_CURVES; i++) {
		uint32_t band = i * GR_CURVE_ROWS * GR_ROW;

		*status = gr_hold();
		if (!*status)
			*status = gr_convert(ctrl, gr_st.image + band, gr_st.picture + band,
					     GR_CURVE_ROWS);
		if (!*status && gr_st.bands != i + 1)
			*status = 0xFFFF;	/* the route had no curve */
		if (*status)
			return GR_CURVE;
		gr_breathe();
	}
	gr_release();
	gr_st.image = gr_st.picture;
	gr_time(GR_CURVE, &t);
	return 0;
}

static void gr_begin(uint32_t *ctrl)
{
	unsigned int status = 0, step = 0;

	gr_drop();		/* never held here; a leaked buffer would starve the camera */
	gr_st.began = OLY_TIMER_NOW();
	gr_st.calls = 0;
	gr_st.active = 1;
	gr_st.heap = gr_heap_map();
	gr_st.level = (uint8_t)fl_grain_level();	/* once: the setting may change during the shot */
	if (gr_st.level > GRAIN_LEVELS)
		gr_st.level = 0;
	gr_st.route = GR_OFF;
	if (!gr_st.level)
		return;
	gr_st.route = GR_OTHER;
	if (ctrl[0x68 / 4] != GR_WH || ctrl[0x74 / 4] != GR_WH || (ctrl[0x34 / 4] & ~GR_FLAGS_OK))
		return;
	gr_st.route = GR_NO_ROOM;
	gr_st.frames = gr_st.frames_held = 0;
	gr_st.other_pools = 0;
	gr_st.picture = gr_take();
	if (!gr_st.picture)
		gr_st.picture = gr_take_frames(ctrl[0]);
	if (!gr_st.picture)
		return;
	step = gr_make(ctrl, &status);
	gr_release();		/* a step that failed */
	gr_st.route = step ? GR_FAILED : GR_GRAIN;
	if (step) {
		gr_drop();
		oly_log("grain: step %u failed, status %04x", step, status);
	}
}

static void gr_log(const uint32_t *ctrl)
{
	static const char *const route[] = { "off", "texture", "no room", "failed", "other" };

	oly_log("still: grain %u/3, %s, %u us, heap %04x", gr_st.level, route[gr_st.route],
		OLY_TIMER_ELAPSED(gr_st.began, OLY_TIMER_NOW()), gr_st.heap);
	oly_log("  %u bytes, quality %u, calls %u", ctrl[0x2C / 4],
		*(const uint16_t *)((const uint8_t *)ctrl + 0x8C), gr_st.calls);
	oly_log("  size %08x flags %08x", ctrl[0x68 / 4], ctrl[0x34 / 4]);
	if (gr_st.route != GR_OFF && gr_st.route != GR_OTHER) {
		oly_log("  raw %08x, other pools %08x", ctrl[0], gr_st.other_pools);
		oly_log("  frames %02x, with ours %02x, now %02x", gr_st.frames, gr_st.frames_held,
			gr_frame_map());
	}
	if (gr_st.route != GR_GRAIN)
		return;
	oly_log("  seed %08x, develop %u us, load %u us", gr_st.seed, gr_st.us[GR_DEVELOP],
		gr_st.us[GR_LOAD]);
	oly_log("  widen %u us, mix %u us, curve %u us", gr_st.us[GR_CHECK], gr_st.us[GR_MIX],
		gr_st.us[GR_CURVE]);
}

static unsigned int gr_exec(void *p)
{
	uint32_t *ctrl = p;
	uint8_t mode = ((uint8_t *)p)[0x9B];
	unsigned int r;

	/* our mix, on its way through img_mix */
	if (gr_st.held && mode == 24 && ctrl[0] - gr_st.image < GR_PICTURE)
		return gr_pass(p);
	preview_note(p);
	if ((uint32_t)p != GR_CTRL || mode > 1)
		return OLY_ORIG(img_exec)(p);

	/* one task makes the stills, one at a time: no lock */
	if (!gr_st.active)
		gr_begin(ctrl);
	r = gr_st.route == GR_GRAIN ? gr_encode(ctrl) : OLY_ORIG(img_exec)(p);
	gr_st.calls++;
	/* FUN_6f1ede17: again after 0x2D70 on the first call, after 0x2D71 on any, 10 calls in all */
	if (!(r == GR_TOO_BIG + 1 || (r == GR_TOO_BIG && gr_st.calls == 1)) ||
	    gr_st.calls >= GR_CALLS_MAX) {
		gr_drop();
		gr_log(ctrl);
		gr_st.active = 0;
	}
	gr_st.last = OLY_TIMER_NOW();
	gr_st.any = 1;
	return r;
}
OLY_HOOK(img_exec, gr_exec);

bool grain_quiet(void)
{
	uint32_t since;

	if (!gr_st.any && !gr_st.active)
		return true;
	since = OLY_TIMER_ELAPSED(gr_st.last, OLY_TIMER_NOW());
	return !gr_st.active && (since > GR_QUIET_MAX_US || (since > GR_QUIET_US && !gr_heap_map()));
}

int grain_start(void)
{
	int r = oly_hook_install(&oly_hook_img_block_convert);

	if (r)
		return r;
	r = oly_hook_install(&oly_hook_img_exec);
	if (r)
		oly_hook_remove(&oly_hook_img_block_convert);
	return r;
}
