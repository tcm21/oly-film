/* toneprobe's state, shared with its simulator test (tests/sim/toneprobe). */
#ifndef TONEPROBE_H
#define TONEPROBE_H

#include <stdint.h>

#define TP_MODES 32u
#define TP_EVENTS 96u	/* a ring */
#define TP_PER_MODE 16u	/* events a ucMode may add between two presses of Fn */
#define TP_POINTS 3u	/* table entries logged: TP_AT */

/* What one pass found in the tables after the camera's own upload. */
struct tp_state {
	uint8_t mode, cross, tint, wrote;
	uint32_t e4;			/* the pass's +0xE4 pointer */
	uint16_t diff[4];		/* entries unlike the expected curve: R, G, B, 0x9B612800 */
	uint16_t wrong[3];		/* after our write, entries that do not read back */
	uint32_t at[4][TP_POINTS];	/* R, G, B, 0x9B612800 */
	uint16_t want[3][TP_POINTS];	/* expected R, G, B */
};

struct tp_probe {
	struct tp_state last[TP_MODES];
	struct tp_state event[TP_EVENTS];	/* each change of a mode's state, in order */
	volatile uint8_t added[TP_MODES];
	volatile uint32_t events;		/* written by the hook */
	uint32_t logged;			/* by the task */
	const uint16_t *g;			/* the last +0xE4 curve seen */
	volatile uint32_t passes, writes, slowest_us;
	volatile uint32_t still_at;
	volatile uint8_t stills;
};

extern struct tp_probe tp_st;
extern int32_t tp_tint, tp_read;
void tp_report(void);

#endif
