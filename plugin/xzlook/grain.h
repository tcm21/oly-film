/* The camera's grain texture on the XZ-1's stills (grain.c). */
#ifndef XZLOOK_GRAIN_H
#define XZLOOK_GRAIN_H

#include <stdbool.h>
#include <stdint.h>

#define GRAIN_LEVELS 3u		/* LOW, STANDARD, HIGH */

/* main.c: the grain of the still whose IMG_CTRL this is, 0 none to GRAIN_LEVELS; asked once for each */
unsigned int grain_level(const uint32_t *ctrl);

int grain_start(void);		/* installs both hooks, or neither: 0, or the hook's error */
bool grain_own(const void *ctrl);	/* ctrl is the IMG_CTRL of a pass of ours */
/* No still was made for 30 s and the JPEG heap is empty (or 60 s): the log may go to the card, where writes of ours
   meet the camera's own badly (E-P2 camera test 25). */
bool grain_quiet(void);

/* The rest is for the simulator test (tests/sim/xzgrain). */
#define GR_W 3648u
#define GR_H 2736u
#define GR_CTRL_WORDS 40u	/* IMG_CTRL, 0xA0 bytes */
#define GR_CALLS_MAX 10u	/* FUN_6ed3657e runs the pass at most this often */
#define GR_ROW (GR_W * 2u)			/* bytes: brightness and colour by turns */
#define GR_PICTURE (GR_ROW * GR_H)
#define GR_HEAP_BLOCK 0x3310C0u
/* What the picture leaves of the 7 blocks holds a strip of texture and its source. They come first, so that the curve
   can write each band of the picture GR_SHIFT bytes lower without reaching a row not yet read. */
#define GR_BLOCKS (7u * GR_HEAP_BLOCK)
#define GR_SHIFT ((GR_BLOCKS - GR_PICTURE) & ~0xFFu)	/* the picture as well aligned as the blocks are */
#define GR_MIX_ROWS 72u				/* rows a mix pass; 38 passes */
#define GR_PASSES (GR_H / GR_MIX_ROWS)
#define GR_STRIP_ROWS 84u			/* 12 more than a pass takes, to start each elsewhere */
#define GR_CURVE_ROWS 456u			/* rows a curve pass; 6 passes */
#define GR_CURVES (GR_H / GR_CURVE_ROWS)
#define GR_HOLD_US 150000u			/* let the camera's own passes in after this long */
#define GR_STRIP (GR_ROW * GR_STRIP_ROWS)
#define GR_SOURCE (471u * 512u)
_Static_assert(GR_STRIP + GR_SOURCE <= GR_SHIFT, "the texture fits before the picture");
_Static_assert(GR_PASSES * GR_MIX_ROWS == GR_H, "the passes cover the picture");
_Static_assert(GR_CURVES * GR_CURVE_ROWS == GR_H, "the curve too");
_Static_assert(GR_CURVE_ROWS * GR_ROW <= GR_SHIFT, "a band never reaches the rows still to be read");
#define GR_TEXTURE 0x432E0400u			/* flash: 1536 x 1536 bytes of 0..63, the E-P2's */
#define GR_TEXTURE_SIZE 0x240000u

enum gr_route { GR_OFF, GR_GRAIN, GR_NO_ROOM, GR_FAILED, GR_OTHER };
enum gr_step { GR_DEVELOP = 1, GR_LOAD, GR_CHECK, GR_MIX, GR_CURVE, GR_STEPS };

/* img_mix's request, as FUN_6f085a48 fills it */
struct gr_mix {
	uint32_t in1, in2, out, cancel, flags;
	uint16_t pad, w, h, w2, h2, weight1, weight2;
	uint8_t code, kind;
};
_Static_assert(sizeof(struct gr_mix) == 0x24, "request");

struct grain_state {
	uint32_t sub[GR_CTRL_WORDS] __attribute__((aligned(16)));	/* our pass's IMG_CTRL */
	struct gr_mix mix;
	const uint32_t *still;			/* the camera's IMG_CTRL of the still being made, on its stack */
	uint32_t random, seed;			/* seed: as this still began */
	uint32_t held_since;
	uint32_t picture;			/* the heap buffer held now, or 0 */
	uint32_t image;				/* the finished picture in it */
	uint32_t bands;				/* our curve passes the block hook saw */
	uint32_t began, heap;
	uint8_t frame;				/* the picture is in raw frames frame - 1 and frame; 0: heap */
	uint8_t frames, frames_held;		/* the raw frames taken before us, and with ours */
	uint8_t others;				/* other buffer classes in the raw frames' memory in use */
	uint32_t us[GR_STEPS];
	volatile uint32_t last;			/* timer at the end of the last JPEG pass */
	volatile uint8_t active;		/* between a still's first and last pass */
	volatile uint8_t held;			/* we have the camera's image semaphore */
	volatile uint8_t any;			/* there was a still */
	uint8_t route, calls, level;
};

extern struct grain_state gr_st;
extern const uint16_t gr_weight[GRAIN_LEVELS + 1], gr_curve[GRAIN_LEVELS][256];

#endif
