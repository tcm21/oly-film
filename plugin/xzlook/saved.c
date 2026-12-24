/*
 * Keeps the menu's choices over power-off, in the tail of the block in which the XZ-1 keeps its own settings.
 *
 * The camera's settings are values one after another in blocks in RAM. The one with the Picture Mode is 64 KB, of which the
 * values take 0xCA82 bytes; nothing in the firmware names an address behind them. To save (FUN_6ec9dc4c, at power-off among
 * others) the camera compares the whole block with the copy in flash, and if anything differs writes all of it, with a sum
 * over all of it; at the start it takes the whole block back if the sum is right (FUN_6ec9dbb2), or else builds its values from
 * the defaults and leaves the tail as it is. So a record of ours there is saved with the camera's settings, no setting is
 * touched, and nothing here writes flash. docs/notes/xz1/11-menu-map.md, "Where the choice is kept".
 *
 * The record has a sum of its own, and the choices FILMFX.CFG gave when it was made: with another file it does not count.
 */
#include <oly.h>

#include "saved.h"

#define SV_MAGIC 0x4C5A5831u	/* the layout of the record, too */

_Static_assert(SV_AT >= SV_USED && SV_AT + sizeof(struct saved_record) <= SV_SIZE - 8, "in the tail, inside what is compared");

static bool sv_known;

/* The block is the one this was written for, and the camera has filled it. */
static bool sv_block(void)
{
	uint32_t device = oly_rd32(SV_DEVICE), entry = SV_INDEX + (SV_PICTURE_MODE >> 4) * 8, at;

	if (device >> 24 != 0x60 || (device & 3) || oly_rd32(device + 0x10) != SV_BLOCK || oly_rd32(device + 0x14) != SV_SIZE)
		return false;
	at = oly_rd32(entry + 4);
	return oly_rd16(SV_BLOCK) == SV_VERSION && oly_rd16(entry) == SV_PICTURE_MODE && at >= SV_BLOCK + 8 && at < SV_BLOCK + SV_USED;
}

static uint32_t sv_sum(const struct saved_record *r)
{
	uint32_t s = r->magic;

	for (unsigned int i = 0; i < SAVED_MODES; i++)
		s = s * 31 + (uint32_t)(r->base[i] << 8 | r->now[i]);
	return ~s;
}

enum saved_state saved_load(const uint8_t base[SAVED_MODES], uint8_t now[SAVED_MODES])
{
	struct saved_record r;

	sv_known = sv_block();
	if (!sv_known)
		return SAVED_NO_BLOCK;
	memcpy(&r, (const void *)(SV_BLOCK + SV_AT), sizeof(r));
	if (r.magic != SV_MAGIC || r.sum != sv_sum(&r))
		return SAVED_NONE;
	if (memcmp(r.base, base, SAVED_MODES))
		return SAVED_OTHER_FILE;
	memcpy(now, r.now, SAVED_MODES);
	return SAVED_FOUND;
}

void saved_store(const uint8_t base[SAVED_MODES], const uint8_t now[SAVED_MODES])
{
	struct saved_record r = { .magic = SV_MAGIC };

	if (!sv_known)
		return;
	memcpy(r.base, base, SAVED_MODES);
	memcpy(r.now, now, SAVED_MODES);
	r.sum = sv_sum(&r);
	memcpy((void *)(SV_BLOCK + SV_AT), &r, sizeof(r));
}
