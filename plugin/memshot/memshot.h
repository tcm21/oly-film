/* memshot's state, shared with its simulator test (tests/sim/memshot). */
#ifndef MEMSHOT_H
#define MEMSHOT_H

#include <stdint.h>

#define MS_CTRL_WORDS 40u	/* IMG_CTRL, 0xA0 bytes */
#define MS_SHOTS 64u		/* the first ones since the last report are kept */
#define MS_CALLS_MAX 10u	/* FUN_6f1ede17 runs the pass at most this often */
#define MS_PICTURE (4032u * 3024u * 2u)

enum ms_route {
	MS_STOCK,	/* the camera's own pass, for comparison */
	MS_MEMORY,
	MS_NO_ROOM,	/* the JPEG heap had no 10 blocks in a row: stock */
	MS_FAILED,	/* the develop to memory failed: stock */
	MS_OTHER,	/* a size or a flag this does not handle: stock */
};

struct ms_shot {
	uint32_t in, jpeg, picture;	/* raw frame, JPEG output, picture in memory (or 0) */
	uint32_t flags, wh;		/* ctrl +0x34, +0x68 */
	uint32_t heap;			/* the heap's blocks in use before the shot, a bit each */
	uint32_t develop_us, encode_us, wall_us;
	uint32_t bytes;			/* ctrl +0x2C after the last pass */
	uint16_t develop_status, status[MS_CALLS_MAX];
	uint16_t quality;		/* ctrl +0x8C of the last pass */
	uint8_t route, calls, first_mode;
};

struct ms_state {
	struct ms_shot shot[MS_SHOTS];
	uint32_t sub[MS_CTRL_WORDS] __attribute__((aligned(16)));	/* our pass's IMG_CTRL */
	volatile uint32_t shots, dropped;	/* since the last report */
	uint32_t seen;				/* since switching on: even ones go through memory */
	uint32_t picture;			/* the heap buffer held now, or 0 */
	uint32_t began;
	volatile uint32_t last;			/* timer at the end of the last pass */
	volatile uint8_t active;		/* between a still's first and last pass */
	uint8_t route, calls;
};

extern struct ms_state ms_st;
void ms_report(void);
bool ms_heap_idle(void);

#endif
