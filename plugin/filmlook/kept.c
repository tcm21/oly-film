/*
 * Keeps each picture mode's look and grain over power-off, in the tail of the block in which the E-P2 keeps its own
 * settings: the XZ-1's way (plugin/xzlook/saved.c, its camera test 13), with the E-P2's addresses.
 *
 * The block with the Picture Mode is 64 KB, of which the camera's values take 0x6A26 bytes. To save (FUN_6f1bfb36) the
 * camera compares the whole block with its copy in flash, and if anything differs writes all of it, with a sum over all of
 * it; at the start it takes the whole block back if the sum is right (FUN_6f1bfa9c), or else builds its values from the
 * defaults and leaves the tail as it is. So a record there is saved with the camera's settings, no setting is
 * touched, and nothing here writes flash. docs/notes/ep2/21-looks-by-picture-mode.md, "Where the choices are kept".
 */
#include <oly.h>

#include "kept.h"

#define KP_MAGIC 0x314B4C46u	/* the layout of the record, too */

struct kept_record {
	uint32_t magic, now[KEPT_MODES], sum;
};
_Static_assert(sizeof(struct kept_record) == KEPT_BYTES && KEPT_AT >= KEPT_USED &&
	       KEPT_AT + KEPT_BYTES <= KEPT_SIZE - 8, "in the tail, inside what is compared");

static bool kp_known;

/* The block is the one this was written for, and the camera has filled it. */
static bool kp_block(void)
{
	uint32_t device = oly_rd32(KEPT_DEVICE), entry = KEPT_INDEX + (KEPT_PICTURE_MODE >> 4) * 8, at;

	if (device >> 16 != 0x6039 || (device & 3) || oly_rd32(device + 0x10) != KEPT_BLOCK ||
	    oly_rd32(device + 0x14) != KEPT_SIZE)
		return false;
	at = oly_rd32(entry + 4);
	return oly_rd16(KEPT_BLOCK) == KEPT_VERSION && oly_rd16(entry) == KEPT_PICTURE_MODE &&
	       at >= KEPT_BLOCK + 8 && at < KEPT_BLOCK + KEPT_USED;
}

static uint32_t kp_sum(const struct kept_record *r)
{
	uint32_t s = r->magic;

	for (unsigned int i = 0; i < KEPT_MODES; i++)
		s = s * 31 + r->now[i];
	return ~s;
}

uint32_t kept_id(const char *id)
{
	uint32_t h = 0x811C9DC5u;	/* FNV-1a, folded to 24 bits */

	while (*id)
		h = (h ^ (uint8_t)*id++) * 0x01000193u;
	h = (h ^ h >> 24) & 0xFFFFFFu;
	return h ? h : 1;
}

enum kept_state kept_load(uint32_t now[KEPT_MODES])
{
	const volatile uint32_t *at = (const volatile uint32_t *)(KEPT_BLOCK + KEPT_AT);
	struct kept_record r;

	kp_known = kp_block();
	if (!kp_known)
		return KEPT_NO_BLOCK;
	for (unsigned int i = 0; i < KEPT_BYTES / 4; i++)
		((uint32_t *)&r)[i] = at[i];
	if (r.magic != KP_MAGIC || r.sum != kp_sum(&r))
		return KEPT_NONE;
	for (unsigned int i = 0; i < KEPT_MODES; i++)
		now[i] = r.now[i];
	return KEPT_FOUND;
}

void kept_store(const uint32_t now[KEPT_MODES])
{
	volatile uint32_t *at = (volatile uint32_t *)(KEPT_BLOCK + KEPT_AT);
	struct kept_record r = { .magic = KP_MAGIC };

	if (!kp_known)
		return;
	for (unsigned int i = 0; i < KEPT_MODES; i++)
		r.now[i] = now[i];
	r.sum = kp_sum(&r);
	for (unsigned int i = 0; i < KEPT_BYTES / 4; i++)
		at[i] = ((const uint32_t *)&r)[i];
}
