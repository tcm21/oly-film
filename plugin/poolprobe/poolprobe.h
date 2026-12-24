/* poolprobe's state, shared with its simulator test (tests/sim/poolprobe). */
#ifndef POOLPROBE_H
#define POOLPROBE_H

#include <stdbool.h>
#include <stdint.h>

/* The XZ-1's marks (docs/notes/xz1/README.md, Grain). Only read. */
#define PP_HEAP_USED 0x60874E24u	/* the JPEG heap: 16 bytes, 1 = taken */
#define PP_FRAME_USED 0x60874608u	/* the raw frames: 8 bytes */
#define PP_FRAMES_FREE 0x60874610u	/* u8 */
#define PP_POOL_USED 0x60875234u	/* the filters' pool in raw frames 5 to 8: 0x100 bytes */
#define PP_POOL_FREE 0x60874DE0u	/* u16 */
#define PP_POOL_BLOCKS 0x100u

/* The log file starts over past 64 KiB: 240 passes of four lines fit. No more are kept until the camera is switched off. */
#define PP_PASSES 240u
#define PP_SMALL 3u	/* small passes kept after each big one */
#define PP_BIG 3000u	/* a pass is big from this input or output width: a full picture has 3648 */
#define PP_MODES 32u

struct pp_memory {
	uint16_t heap;		/* bit i: block i is taken */
	uint16_t pool_free, pool_run;	/* free blocks, and the most in a row */
	uint8_t frames, frames_free;	/* bit i: raw frame i is taken; the camera's count */
	uint8_t others;		/* bit i: class i of pp_class, other names for the raw frames' memory, is in use */
};

struct pp_pass {
	uint32_t in, out, jpeg, budget;	/* ctrl +0, +0x10, +0x1C, +0x2C */
	uint32_t in_wh, out_wh;		/* ctrl +0x48, +0x68: height << 16 | width */
	uint32_t flags, weights;	/* ctrl +0x34; IMG_PARAM +0x5A and +0x5C of a mix */
	uint32_t ctrl;			/* its address: on the stills task's stack */
	uint32_t gap, us;		/* since the kept pass before it ended; the pass itself */
	struct pp_memory mem;		/* before the pass */
	uint16_t status;
	uint8_t mode, code;		/* ucMode, ucExpose */
};

struct pp_state {
	struct pp_pass pass[PP_PASSES];
	volatile uint32_t passes, dropped, small;
	uint32_t logged;		/* by the task */
	volatile uint32_t count[PP_MODES];	/* every pass, live view too */
	volatile uint32_t ended;	/* timer at the end of the last kept pass */
	volatile uint32_t last_big;	/* and of the last big one */
	volatile uint32_t running;	/* big passes running now */
	volatile uint8_t busy;		/* a big pass within the last minute */
};

extern struct pp_state pp_st;
void pp_memory(struct pp_memory *m);
bool pp_quiet(void);
bool pp_report(void);

#endif
