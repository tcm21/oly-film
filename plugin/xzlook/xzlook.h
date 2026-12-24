/* xzlook's parts that its simulator test calls (tests/sim/xzlook). */
#ifndef XZLOOK_H
#define XZLOOK_H

#include <stdbool.h>
#include <stdint.h>

#include "saved.h"

#define XL_PICMODES 5u	/* Vivid, Natural, Flat, Portrait, Monotone (camera test 4) */

/* The last build of one picture mode, [0] stills, [1] live view. */
struct xl_rec {
	uint32_t builds, applied;
	uint8_t look, mode, pending;
	int16_t stock[9], ours[9];
	uint16_t gain[4];	/* R and B: the camera's, then ours */
	uint32_t curve, our_curve, sharp;	/* block +0xE0: the camera's, then ours (the same: left alone); +0x4C */
	uint16_t tone[6];	/* the camera's curve at 64, 128 and 192, then ours */
	uint32_t toned, gamma;	/* uploads followed by our toning; the camera's gamma curve then (log only, as tint) */
	uint16_t tint[2][4];	/* a dark and a light input: the gamma curve's value, then the R, G and B tables' */
};

struct xl_state {
	struct xl_rec rec[2][XL_PICMODES];
	uint32_t art, odd, range, bad;	/* left stock: art and scene passes, rows not 1.0, an entry too large, a bad pointer */
	uint32_t no_curve;	/* Highlight and Shadow left out: a bad curve pointer */
	uint32_t no_gamma;	/* toning left out: the pass has no gamma curve */
	uint32_t slowest_us, toned_us, still_at;
	uint8_t busy, fresh;	/* a still within the last minute; one since the last report */
};

extern struct xl_state xl_st;
extern int32_t xl_vivid, xl_natural, xl_flat, xl_portrait;	/* the options: a look's number */
extern int32_t xl_grain;	/* 0 off to 3 high */
extern uint8_t xl_grain_of[];	/* the same for each mode: Vivid, Natural, Flat, Portrait */

bool xl_compose(int16_t *out, const int16_t *l, const int16_t *m);
const int16_t *xl_matrix(unsigned int look);
enum saved_state xl_restore(const int32_t *slots);	/* the menu's choices from before the last power-off */
bool xl_quiet(void);
bool xl_report(void);

#endif
