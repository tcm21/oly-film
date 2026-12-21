/*
 * A look's Highlight and Shadow on the camera's tone curve (curve block +0xE0: 256 u16, 10 bit,
 * rising). No firmware calls, so it also builds and runs on the host (tests/test_tonecurve.py).
 */
#ifndef TONECURVE_H
#define TONECURVE_H

#include <stdint.h>

#define TONECURVE_N 256u
#define TONECURVE_MAX 1023
#define TONECURVE_SLOTS 4u

/* out[i] = stock[i] moved by highlight h10 and shadow s10, tenths of a Fuji step (-40..40), and
   never below out[i - 1]. */
void tonecurve_make(uint16_t *out, const volatile uint16_t *stock, int32_t h10, int32_t s10);

/* The pass reloads the hardware's curve only when the block's pointer changes (FUN_6f1f5b0f), so a
   curve that is out must keep its contents, and new contents need another address. */
struct tonecurve_slots {
	uint16_t curve[TONECURVE_SLOTS][TONECURVE_N] __attribute__((aligned(4)));
	uint32_t used[TONECURVE_SLOTS], clock;
};

/* The slot holding `curve`, filled if none does: the longest unused one, never `loaded`, which is
   what the hardware has now. */
const uint16_t *tonecurve_slot(struct tonecurve_slots *s, const uint16_t *curve,
			       const uint16_t *loaded);

#endif
