/* grainmix's state, shared with its simulator test (tests/sim/grainmix). */
#ifndef GRAINMIX_H
#define GRAINMIX_H

#include <stdint.h>

#define GM_CTRL_WORDS 40u	/* IMG_CTRL, 0xA0 bytes */
#define GM_SHOTS 32u		/* the first ones since the last report are kept */
#define GM_CALLS_MAX 10u	/* FUN_6f1ede17 runs the pass at most this often */
#define GM_ROW (4032u * 2u)			/* bytes: brightness and colour by turns */
#define GM_PICTURE (GM_ROW * 3024u)
/* What the picture leaves of the 10 blocks holds a strip of texture and its source. They come first, so that the
   curve can write each band of the picture GM_SHIFT bytes lower without reaching a row not yet read. */
#define GM_BLOCKS (10u * 0x278C00u)
#define GM_MIX_ROWS 72u				/* rows a mix pass; 42 passes */
#define GM_PASSES (3024u / GM_MIX_ROWS)
#define GM_STRIP_ROWS 84u			/* 12 more than a pass takes, to start each elsewhere */
#define GM_CURVE_ROWS 144u			/* rows a curve pass; 21 passes */
#define GM_CURVES (3024u / GM_CURVE_ROWS)
#define GM_HOLD_US 150000u			/* let the camera's own passes in after this long */
#define GM_STRIP (GM_ROW * GM_STRIP_ROWS)
#define GM_SOURCE (471u * 512u)
#define GM_SHIFT (GM_BLOCKS - GM_PICTURE)
_Static_assert(GM_STRIP + GM_SOURCE <= GM_SHIFT, "the texture fits before the picture");
_Static_assert(GM_CURVES * GM_CURVE_ROWS == 3024u, "the curve too");
_Static_assert(GM_CURVE_ROWS * GM_ROW <= GM_SHIFT, "a band never reaches the rows still to be read");
_Static_assert(GM_PASSES * GM_MIX_ROWS == 3024u, "the passes cover the picture");
#define GM_TEXTURE 0x41560400u			/* flash: 1536 x 1536 bytes of 0..63 */
#define GM_TEXTURE_SIZE 0x240000u
#define GM_SAMPLES 8u

enum gm_route {
	GM_STOCK,	/* the camera's own pass, for comparison */
	GM_GRAIN,
	GM_NO_ROOM,	/* the JPEG heap had no 10 blocks in a row: stock */
	GM_FAILED,	/* the develop, the texture or a mix failed: stock */
	GM_OTHER,	/* a size or a flag this does not handle: stock */
};

enum gm_step { GM_DEVELOP = 1, GM_LOAD, GM_CHECK, GM_MIX, GM_CURVE };

/* FUN_6f592b9c's request */
struct gm_mix {
	uint32_t in1, in2, out, cancel;
	uint16_t pad, w, h, w2, h2, weight1, weight2;
	uint8_t code, kind;
};
_Static_assert(sizeof(struct gm_mix) == 0x20, "request");

/* our passes of one kind in a shot, without the waits for the camera's own */
struct gm_time {
	uint32_t us, longest, waits, wait_us;
};

struct gm_shot {
	uint32_t in, jpeg, picture;	/* raw frame, JPEG output, picture in memory (or 0) */
	uint32_t flags, wh;		/* ctrl +0x34, +0x68 */
	uint32_t heap;			/* the heap's blocks in use before the shot, a bit each */
	uint32_t develop_us, load_us, widen_us, mix_us, curve_us, encode_us, wall_us;
	uint32_t flash, source;		/* where in the texture; the first word read there */
	uint32_t sample[GM_SAMPLES][4];	/* two pixels: picture, texture, mixed, after the curve */
	struct gm_time mixes, curves;
	uint32_t sharp;			/* the block's sharpening before we cleared it: the develop's? */
	uint32_t bytes;			/* ctrl +0x2C after the last pass */
	uint16_t weight;		/* of the texture, 0x100 = 1 */
	uint16_t fail_status, status[GM_CALLS_MAX];
	uint16_t quality;		/* ctrl +0x8C of the last pass */
	uint8_t route, calls, first_mode;
	uint8_t fail_step;		/* enum gm_step */
	uint8_t wide;			/* mixed as 16-bit pixels */
};

struct gm_state {
	struct gm_shot shot[GM_SHOTS];
	uint32_t sub[GM_CTRL_WORDS] __attribute__((aligned(16)));	/* our pass's IMG_CTRL */
	volatile uint32_t shots, dropped;	/* since the last report */
	uint32_t seen;				/* since switching on: picks the strength */
	uint32_t random;
	uint32_t start[GM_PASSES];		/* each pass's first texture byte in the strip */
	struct gm_mix mix;
	struct gm_time *time;			/* of the passes being run, or 0 */
	uint32_t held_since;
	uint8_t held;				/* we have the camera's image semaphore */
	uint32_t picture;			/* the heap buffer held now, or 0 */
	uint32_t image;				/* the finished picture in it */
	uint32_t bands, sharp;			/* our curve passes the block hook saw; what it cleared */
	uint32_t began;
	volatile uint32_t last;			/* timer at the end of the last pass */
	volatile uint8_t active;		/* between a still's first and last pass */
	uint8_t route, calls;
};

extern struct gm_state gm_st;
extern const uint16_t gm_level[256];
void gm_report(void);
bool gm_heap_idle(void);

#endif
