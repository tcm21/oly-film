/* The change table, the noise and the walk over the row pairs (grain.h). */
#include "grain.h"

static int16_t grain_table[GRAIN_LEVELS][GRAIN_STEPS];
static uint8_t grain_noise[GRAIN_PHASES + GRAIN_QUADS];

/* xorshift32 */
static uint32_t grain_rand(uint32_t *s)
{
	uint32_t x = *s;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *s = x;
}

void grain_init(uint32_t strength, uint32_t seed)
{
	if (strength > GRAIN_STRENGTH_MAX)
		strength = GRAIN_STRENGTH_MAX;
	for (unsigned int l = 0; l < GRAIN_LEVELS; l++) {
		int32_t n = (int32_t)(32 * l) - 256 + 16; /* the level's middle: -240..240 */

		for (unsigned int b = 0; b < GRAIN_STEPS; b++) {
			/* the distance of the step's middle; the end steps hold black and
			   white, and get none, so no change can leave 0..4095 */
			int32_t mid = (int32_t)(64 * b) + 32;
			int32_t m = !b || b == GRAIN_STEPS - 1 ? 0 : mid < 4095 - mid ? mid : 4095 - mid;

			grain_table[l][b] = (int16_t)((n * m * (int32_t)strength + 32768) >> 16);
		}
	}
	if (!seed)
		seed = 1;
	for (unsigned int i = 0; i < sizeof(grain_noise); i++) {
		uint32_t r = grain_rand(&seed);
		uint32_t n = (r & 0xFF) + ((r >> 8) & 0xFF) + 1; /* 1..511, triangular around 256 */

		grain_noise[i] = (uint8_t)(n >> 5);
	}
}

void grain_pairs(uint8_t *base, unsigned int first, unsigned int pairs, uint32_t *seed)
{
	for (unsigned int y = first; y < first + pairs; y++) {
		/* the two rows of a pair get the same noise: one level per quad */
		const uint8_t *noise = grain_noise + (grain_rand(seed) & (GRAIN_PHASES - 1));
		uint8_t *row = base + 2 * y * GRAIN_ROW_BYTES;

		for (unsigned int i = 0; i < 2; i++, row += GRAIN_ROW_BYTES)
			grain_row((uint32_t *)row, noise, &grain_table[0][0],
				  (const uint32_t *)(row + 16 * GRAIN_GROUPS));
	}
}
