/* grainyprobe's state, shared with its simulator test (tests/sim/grainyprobe). */
#ifndef GRAINYPROBE_H
#define GRAINYPROBE_H

#include <stdint.h>

#define GP_PASSES 120u	/* the first ones since the last report are kept */
#define GP_SMALL 12u	/* small passes kept after each big one */
#define GP_BIG 1536u	/* a pass is big from this input or output width */
#define GP_MODES 32u
#define GP_POINTS 16u
#define GP_MIXES 2u	/* the first mixes since the last report have their pixels kept */
#define GP_MIX_W 8064u	/* a full-size mix's input width: 4032 pixels of 2 bytes */
#define GP_MIX_H 3024u

struct gp_pass {
	uint32_t in, second, out, jpeg;	/* ctrl +0, +8 (offset of a second input), +0x10, +0x1C */
	uint32_t in_wh, out_wh;		/* ctrl +0x48, +0x68: height << 16 | width */
	uint32_t flags;			/* ctrl +0x34 */
	uint32_t weights;		/* IMG_PARAM +0x54 */
	uint32_t gap, us;		/* since the kept pass before it ended; the pass itself */
	uint16_t status;
	uint8_t mode, code;		/* ucMode, ucExpose */
};

/* Two pixels (a YCbCr 4:2:2 word) at each point of a full-size mix, and after the pass that reads it. */
struct gp_mix {
	uint32_t picture[GP_POINTS], texture[GP_POINTS], mixed[GP_POINTS], final[GP_POINTS];
	uint32_t out;
	uint8_t have_final;
};

struct gp_probe {
	struct gp_pass pass[GP_PASSES];
	struct gp_mix mix[GP_MIXES];
	volatile uint32_t passes, dropped, small, mixes;
	volatile uint32_t count[GP_MODES];	/* every pass, live view too */
	volatile uint32_t ended;		/* timer at the end of the last kept pass */
	volatile uint32_t last_big;		/* and of the last big one */
	volatile uint32_t busy;			/* big passes running now */
};

extern struct gp_probe gp_st;
void gp_report(void);

#endif
