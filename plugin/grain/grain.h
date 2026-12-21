/*
 * Film grain on the packed 12-bit raw image of an E-P2 still (camera test 7): 10 samples per
 * 16-byte group (sample i at bits 12i..12i+11, byte 15 zero), rows of 6,560 bytes, black 0.
 *
 * One random noise level per 2x2 Bayer quad is added to all four samples, so it is grain in
 * brightness. A sample's change is table[level][sample >> 6]: the noise times the sample's distance
 * from black or white, whichever is nearer, so it is strongest in the midtones, and none in the
 * darkest and brightest 64 values. No change can leave 0..4095, so the loop has no clamps and adds
 * the changes straight into the packed words (kern.S).
 *
 * The table is small on purpose (2 KB), so that it can stay in the D-cache, whose size is not known
 * (camera test 32 measures it).
 */
#ifndef EP2_GRAIN_HEADER
#define EP2_GRAIN_HEADER

#include <stdint.h>

#define GRAIN_W 4092u		/* ctrl+0x48 low half: samples per row */
#define GRAIN_H 3084u		/* ctrl+0x48 high half: rows */
#define GRAIN_ROW_BYTES 6560u	/* from one row to the next */
#define GRAIN_GROUPS (GRAIN_W / 10u)	/* whole groups per row: the last 2 samples are left */
#define GRAIN_QUADS (GRAIN_GROUPS * 5u)	/* 2x2 quads per row pair */
#define GRAIN_PAIRS (GRAIN_H / 2u)

#define GRAIN_LEVELS 16u	/* noise levels, triangular */
#define GRAIN_STEPS 64u		/* sample >> 6 */
#define GRAIN_STRENGTH_MAX 64u	/* above 264 a change could leave 0..4095 */
#define GRAIN_PHASES 4096u	/* start offsets into the noise, one per row pair */

/* Builds the change table and the noise. strength 0 makes every change 0: the same work, the same
   memory traffic, the picture unchanged (the dry run). */
void grain_init(uint32_t strength, uint32_t seed);

/* Grains `pairs` row pairs of the image at `base` (16-byte aligned), from row pair `first`. */
void grain_pairs(uint8_t *base, unsigned int first, unsigned int pairs, uint32_t *seed);

/* kern.S: the groups of one row, from `row` up to `end`; noise holds 5 levels per group. */
void grain_row(uint32_t *row, const uint8_t *noise, const int16_t *table, const uint32_t *end);

#endif
