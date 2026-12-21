/* The grain kernel (plugin/grain/kern.S, core.c) in the GDB simulator, against a plain C version
   that unpacks each group. Exit status: 0, or the number of the first failed check.
   -DBENCH_PAIRS=n only grains n row pairs, for counting instructions. */
#include "grain.h"

#define ROWS 8u /* 4 row pairs */

static uint32_t image[ROWS * GRAIN_ROW_BYTES / 4] __attribute__((aligned(16)));
static uint32_t before[ROWS * GRAIN_ROW_BYTES / 4];

static void done(int code) __attribute__((noreturn));
static void done(int code)
{
	register int c __asm__("d1") = code;

	__asm__ volatile("mov 1,d0\n\tsyscall" : : "d"(c));
	__builtin_unreachable();
}

static uint32_t rnd = 0x1234567;

static uint32_t next(void)
{
	rnd ^= rnd << 13;
	rnd ^= rnd >> 17;
	rnd ^= rnd << 5;
	return rnd;
}

static uint32_t get(const uint32_t *g, unsigned int i)
{
	unsigned int bit = 12 * i, sh = bit % 32;
	uint32_t v = g[bit / 32] >> sh;

	if (sh > 20)
		v |= g[bit / 32 + 1] << (32 - sh);
	return v & 0xFFF;
}

static void put(uint32_t *g, unsigned int i, uint32_t v)
{
	unsigned int bit = 12 * i, sh = bit % 32;

	g[bit / 32] = (g[bit / 32] & ~(0xFFFu << sh)) | v << sh;
	if (sh > 20)
		g[bit / 32 + 1] = (g[bit / 32 + 1] & ~(0xFFFu >> (32 - sh))) | v >> (32 - sh);
}

/* the step and range edges and random values, byte 15 of each group zero */
static void fill(void)
{
	static const uint16_t edge[] = { 0, 63, 64, 127, 2047, 2048, 4031, 4032, 4094, 4095 };

	for (unsigned int y = 0; y < ROWS; y++)
		for (unsigned int g = 0; g < GRAIN_ROW_BYTES / 16; g++) {
			uint32_t *w = image + y * GRAIN_ROW_BYTES / 4 + 4 * g;

			w[0] = w[1] = w[2] = w[3] = 0;
			for (unsigned int i = 0; i < 10; i++) {
				uint32_t r = next();

				put(w, i, r & 0x30000 ? r & 0xFFF : edge[r % 10]);
			}
		}
	for (unsigned int i = 0; i < ROWS * GRAIN_ROW_BYTES / 4; i++)
		before[i] = image[i];
}

/* what core.c says a change is */
static int32_t change(uint32_t level, uint32_t v, uint32_t strength)
{
	int32_t n = (int32_t)(32 * level) - 240, mid = (int32_t)(v & ~63u) + 32;
	int32_t m = v < 64 || v >= 4032 ? 0 : mid < 4095 - mid ? mid : 4095 - mid;

	return (n * m * (int32_t)strength + 32768) >> 16;
}

/* core.c's noise, rebuilt from the same seed */
static uint8_t noise[GRAIN_PHASES + GRAIN_QUADS];

static void make_noise(uint32_t seed)
{
	uint32_t keep = rnd;

	rnd = seed;
	for (unsigned int i = 0; i < sizeof(noise); i++) {
		uint32_t r = next();

		noise[i] = (uint8_t)(((r & 0xFF) + ((r >> 8) & 0xFF) + 1) >> 5);
	}
	rnd = keep;
}

/* The image against `before` with the reference applied: every word of every row. */
static int compare(uint32_t pair_seed, uint32_t strength, int32_t *most)
{
	uint32_t keep = rnd;

	rnd = pair_seed;
	for (unsigned int y = 0; y < ROWS; y += 2) {
		uint32_t phase = next() & (GRAIN_PHASES - 1);

		for (unsigned int k = 0; k < 2; k++) {
			uint32_t at = (y + k) * GRAIN_ROW_BYTES / 4;

			for (unsigned int g = 0; g < GRAIN_ROW_BYTES / 16; g++, at += 4) {
				uint32_t want[4];

				for (unsigned int i = 0; i < 4; i++)
					want[i] = before[at + i];
				for (unsigned int i = 0; g < GRAIN_GROUPS && i < 10; i++) {
					uint32_t v = get(before + at, i);
					int32_t d = change(noise[phase + 5 * g + i / 2], v, strength);

					if ((int32_t)v + d < 0 || (int32_t)v + d > 4095)
						return 1;
					if (d > *most)
						*most = d;
					put(want, i, v + d);
				}
				for (unsigned int i = 0; i < 4; i++)
					if (image[at + i] != want[i])
						return 2;
			}
		}
	}
	rnd = keep;
	return 0;
}

__asm__(".global _start\n_start:\n\tmov 0x6f700000,a0\n\tmov a0,sp\n\tadd -32,sp\n\tcall _run,[],0\n");

void run(void)
{
#ifdef BENCH_PAIRS
	uint32_t seed = 99;

	grain_init(24, 7);
	grain_pairs((uint8_t *)image, 0, BENCH_PAIRS, &seed);
	done(0);
#else
	static const uint32_t strengths[] = { 0, 24, GRAIN_STRENGTH_MAX };

	for (unsigned int s = 0; s < 3; s++) {
		uint32_t seed = 99 + s;
		int32_t most = 0;
		int r;

		fill();
		make_noise(7 + s);
		grain_init(strengths[s], 7 + s);
		grain_pairs((uint8_t *)image, 0, ROWS / 2, &seed);
		r = compare(99 + s, strengths[s], &most);
		if (r)
			done(10 * (s + 1) + r);
		/* a dry run changes nothing; a real one does */
		if (!strengths[s] != !most)
			done(10 * (s + 1) + 3);
	}
	done(0);
#endif
}
