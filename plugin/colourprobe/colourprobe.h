/* colourprobe's state, shared with its simulator test (tests/sim/colourprobe). */
#ifndef COLOURPROBE_H
#define COLOURPROBE_H

#include <stdint.h>

#define CP_CURVE_N 256u
/* The log file starts over past 64 KiB: 128 events of about 320 bytes and 8 curves of about 2100 fit. */
#define CP_STILLS 100u		/* events of still passes */
#define CP_PER_MODE 40u		/* of them, of one ucMode */
#define CP_LIVES 28u		/* events of live view */
#define CP_EVENTS (CP_STILLS + CP_LIVES)
#define CP_KEYS 64u		/* settings seen in live view */
#define CP_STEADY 30u		/* live passes with the same settings before one is recorded */
#define CP_CURVES 8u		/* curves kept whole: those not in the firmware's image */
#define CP_STREAM 3000u		/* so many still passes are no photos: do not wait for them to end */
#define CP_MODES 32u

/* What one pass used. Compared as a whole: every byte is set. */
struct cp_pass {
	uint8_t mode, live;		/* ucMode; 1 = img_curve_build89 */
	uint16_t sharp[2];		/* block +0x4C coring, +0x4E strength */
	int16_t iso;
	uint8_t set[8];			/* sharpness, contrast, gradation, ucExpose, saturation, ucType, NF, 0 */
	uint8_t picmode, func, tcp, zero;
	uint32_t flags, param_flags;	/* IMG_CTRL +0x34, IMG_PARAM's */
	uint32_t wb[2];			/* block +0x24: four u16, the black levels (usObr..), not the gains */
	int16_t matrix[10];		/* block +0x38: nine s16, 1.0 = 0x80 */
	int16_t base[10];		/* IMG_PARAM's matrix */
	uint32_t curve[2], sum[2];	/* tone (+0xE0) and gamma (+0xE4): address, sum of the entries */
};

struct cp_event {
	uint32_t second;
	struct cp_pass pass;
};

struct cp_key {				/* live view's settings, without what changes by itself */
	uint8_t mode, picmode, func, tcp;
	uint8_t set[8];
	uint32_t flags;
};

struct cp_state {
	struct cp_event event[CP_EVENTS];
	volatile uint32_t events;	/* written by the hooks */
	uint32_t logged;		/* by the task */
	uint32_t stills, lives, lost;
	uint8_t per_mode[CP_MODES];
	struct cp_pass last[CP_MODES];	/* of each still mode */
	struct cp_key key[CP_KEYS];
	uint8_t seen[CP_KEYS];
	uint32_t keys;
	uint16_t curve[CP_CURVES][CP_CURVE_N];
	uint32_t curve_at[CP_CURVES], curve_sum[CP_CURVES];
	volatile uint32_t curves;
	uint32_t curves_logged, curves_lost;
	volatile uint32_t still_passes, live_passes, slowest_us;
	volatile uint32_t still_at;	/* timer */
	volatile uint8_t busy;		/* since still_at */
	volatile uint32_t second;	/* since the start */
};

extern struct cp_state cp_st;
bool cp_quiet(void);
bool cp_report(void);

#endif
