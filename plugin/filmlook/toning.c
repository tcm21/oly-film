/*
 * The formula is fovea's (`sdk/projects/main/main_rgb_px.h`, MIT, Josef Gajdusek; see NOTICE.md):
 * with x the curve's value of full scale, x + s x 27/4 x (1-x)^2 + h x 27/4 x^2 (1-x). Shadows
 * peak at a third, highlights at two thirds; black and white stay.
 */
#include "toning.h"

#define Q 32768

bool toning_any(const int8_t pm[6], int strength)
{
	for (unsigned int i = 0; i < 6; i++)
		if (pm[i] && strength > 0)
			return true;
	return false;
}

void toning_make(volatile uint32_t *out, const volatile uint16_t *g, const int8_t pm[6], int strength)
{
	for (unsigned int i = 0; i < TONING_N; i++) {
		int32_t v = g[i] > TONING_MAX ? TONING_MAX : g[i];
		uint32_t x = ((uint32_t)v * Q + TONING_MAX / 2) / TONING_MAX;	/* <= 2^15 */
		uint32_t n = Q - x, xn = x * n >> 15;				/* <= 2^13 */
		int32_t lo = (int32_t)((xn * n >> 15) * 27u / 4u);
		int32_t hi = (int32_t)((xn * x >> 15) * 27u / 4u);

		for (unsigned int c = 0; c < 3; c++) {
			/* per mille x 2^15 */
			int32_t t = (pm[c] * lo + pm[3 + c] * hi) * strength / 100;
			int32_t d = t / 8 * TONING_MAX;
			int32_t r;

			d = d >= 0 ? (d + 2048000) / 4096000 : -((-d + 2048000) / 4096000);
			r = v + d;
			out[c * TONING_N + i] = (uint32_t)(r < 0 ? 0 : r > TONING_MAX ? TONING_MAX : r);
		}
	}
}
