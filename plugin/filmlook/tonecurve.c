/*
 * The formula is fovea's (`sdk/projects/main/main_curve_px.c`, MIT, Josef Gajdusek; see NOTICE.md):
 * with y the curve's value of full scale, y + 3 % x 27/4 x y (1-y) x (h y - s (1-y)). Highlight +
 * lifts the upper tones, Shadow + darkens the lower ones; black and white stay.
 */
#include "tonecurve.h"

#include <stdbool.h>

#define Q 32768
#define PER_MILLE 30	/* 3 % of the full scale per step */

void tonecurve_make(uint16_t *out, const volatile uint16_t *stock, int32_t h10, int32_t s10)
{
	int32_t prev = 0;

	for (unsigned int i = 0; i < TONECURVE_N; i++) {
		int32_t v = stock[i] > TONECURVE_MAX ? TONECURVE_MAX : stock[i];
		uint32_t y = ((uint32_t)v * Q + TONECURVE_MAX / 2) / TONECURVE_MAX;	/* <= 2^15 */
		uint32_t n = Q - y, yn = y * n >> 15;					/* <= 2^13 */
		int32_t lo = (int32_t)((yn * n >> 15) * 27u / 4u);
		int32_t hi = (int32_t)((yn * y >> 15) * 27u / 4u);
		/* num / 2^15 is tenths of a step */
		int32_t num = h10 * hi - s10 * lo;
		int32_t d = num / 32 * (PER_MILLE * TONECURVE_MAX / 10);

		d = d >= 0 ? (d + 512000) / 1024000 : -((-d + 512000) / 1024000);
		v += d;
		v = v < 0 ? 0 : v > TONECURVE_MAX ? TONECURVE_MAX : v;
		if (v < prev)
			v = prev;
		out[i] = (uint16_t)v;
		prev = v;
	}
}

static bool same(const uint16_t *a, const uint16_t *b)
{
	for (unsigned int i = 0; i < TONECURVE_N; i++)
		if (a[i] != b[i])
			return false;
	return true;
}

const uint16_t *tonecurve_slot(struct tonecurve_slots *s, const uint16_t *curve,
			       const uint16_t *loaded)
{
	unsigned int at, old = TONECURVE_SLOTS;

	for (at = 0; at < TONECURVE_SLOTS; at++) {
		if (s->used[at] && same(s->curve[at], curve))
			break;
		if (s->curve[at] != loaded && (old == TONECURVE_SLOTS || s->used[at] < s->used[old]))
			old = at;
	}
	if (at == TONECURVE_SLOTS) {
		at = old;
		for (unsigned int i = 0; i < TONECURVE_N; i++)
			s->curve[at][i] = curve[i];
	}
	s->used[at] = ++s->clock;
	return s->curve[at];
}
