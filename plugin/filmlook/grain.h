/* The camera's grain texture on stills with a look (grain.c). */
#ifndef FILMLOOK_GRAIN_H
#define FILMLOOK_GRAIN_H

#include <stdbool.h>
#include <stdint.h>

#define GRAIN_LEVELS 3u		/* LOW, STANDARD, HIGH */

/* main.c: the grain a still made now gets, 0 none to GRAIN_LEVELS */
unsigned int fl_grain_level(void);

int grain_start(void);		/* installs both hooks, or neither: 0, or the hook's error */
/* ctrl is the IMG_CTRL of a pass of ours. */
bool grain_own(const void *ctrl);
/* A pass of ours other than the develop: it uses none of the look's channel tables. */
bool grain_after_develop(const void *ctrl);
/* No still was made for 15 s and the JPEG heap is empty (or 40 s): the log may go to the card, where
   writes of ours meet the camera's own badly (camera test 25). */
bool grain_quiet(void);

/* The rest is for the simulator test (tests/sim/filmgrain). */
#define GR_CTRL_WORDS 40u	/* IMG_CTRL, 0xA0 bytes */
#define GR_CALLS_MAX 10u	/* FUN_6f1ede17 runs the pass at most this often */
#define GR_ROW (4032u * 2u)			/* bytes: brightness and colour by turns */
#define GR_PICTURE (GR_ROW * 3024u)
/* What the picture leaves of the 10 blocks holds a strip of texture and its source. They come first, so that the
   curve can write each band of the picture GR_SHIFT bytes lower without reaching a row not yet read. */
#define GR_BLOCKS (10u * 0x278C00u)
#define GR_MIX_ROWS 72u				/* rows a mix pass; 42 passes */
#define GR_PASSES (3024u / GR_MIX_ROWS)
#define GR_STRIP_ROWS 84u			/* 12 more than a pass takes, to start each elsewhere */
#define GR_CURVE_ROWS 144u			/* rows a curve pass; 21 passes */
#define GR_CURVES (3024u / GR_CURVE_ROWS)
#define GR_HOLD_US 150000u			/* let the camera's own passes in after this long */
#define GR_STRIP (GR_ROW * GR_STRIP_ROWS)
#define GR_SOURCE (471u * 512u)
#define GR_SHIFT (GR_BLOCKS - GR_PICTURE)
_Static_assert(GR_STRIP + GR_SOURCE <= GR_SHIFT, "the texture fits before the picture");
_Static_assert(GR_PASSES * GR_MIX_ROWS == 3024u, "the passes cover the picture");
_Static_assert(GR_CURVES * GR_CURVE_ROWS == 3024u, "the curve too");
_Static_assert(GR_CURVE_ROWS * GR_ROW <= GR_SHIFT, "a band never reaches the rows still to be read");
#define GR_TEXTURE 0x41560400u			/* flash: 1536 x 1536 bytes of 0..63 */
#define GR_TEXTURE_SIZE 0x240000u

enum gr_route { GR_OFF, GR_GRAIN, GR_NO_ROOM, GR_FAILED, GR_OTHER };
enum gr_step { GR_DEVELOP = 1, GR_LOAD, GR_CHECK, GR_MIX, GR_CURVE, GR_STEPS };

/* FUN_6f592b9c's request */
struct gr_mix {
	uint32_t in1, in2, out, cancel;
	uint16_t pad, w, h, w2, h2, weight1, weight2;
	uint8_t code, kind;
};
_Static_assert(sizeof(struct gr_mix) == 0x20, "request");

struct grain_state {
	uint32_t sub[GR_CTRL_WORDS] __attribute__((aligned(16)));	/* our pass's IMG_CTRL */
	struct gr_mix mix;
	uint32_t random, seed;			/* seed: as this still began */
	uint32_t held_since;
	uint32_t picture;			/* the heap buffer held now, or 0 */
	uint32_t image;				/* the finished picture in it */
	uint32_t bands;				/* our curve passes the block hook saw */
	uint32_t began, heap;
	uint32_t other_pools;			/* users of the raw frames' memory by its other names */
	uint32_t us[GR_STEPS];
	volatile uint32_t last;			/* timer at the end of the last pass */
	volatile uint8_t active;		/* between a still's first and last pass */
	volatile uint8_t held;			/* we have the camera's image semaphore */
	volatile uint8_t any;			/* there was a still */
	uint8_t route, calls, level;
	uint8_t frame;				/* the picture is in raw frames frame - 1 and frame; 0: heap */
	uint8_t frames, frames_held;		/* the pool's map before us, and with ours */
};

extern struct grain_state gr_st;
extern const uint16_t gr_weight[GRAIN_LEVELS + 1], gr_curve[GRAIN_LEVELS][256];

#endif
