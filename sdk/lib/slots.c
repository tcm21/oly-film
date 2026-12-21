/* Slot replacement: a slot is a data word the firmware calls through. It is swapped with a plain store
   under masked interrupts, with the D-cache written back before and after (oly_dcache_flush), so
   the word in DRAM changes too. Data only: no code is patched, no I-cache work. Publishes on this core
   only. */
#include <oly.h>

static int slot_swap(volatile uint32_t *word, uint32_t from, uint32_t to)
{
	int result = OLY_SLOT_EVALUE;
	uint32_t psw;

	oly_dcache_flush();
	psw = fw_psw_get();
	fw_irq_disable_all();
	if (*word == from) {
		*word = to;
		result = *word == to ? 0 : OLY_SLOT_EVERIFY;
	}
	fw_irq_mask_restore(psw);
	oly_dcache_flush();
	return result;
}

int oly_slot_replace(struct oly_slot *slot, uint32_t fn)
{
	int result;

	if (slot->current)
		return slot->current == fn ? 0 : OLY_SLOT_EBUSY;
	result = slot_swap((volatile uint32_t *)slot->address, slot->expected, fn);
	if (result == 0)
		slot->current = fn;
	return result;
}
