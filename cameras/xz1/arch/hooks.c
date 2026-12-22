/* Hook install/remove and code byte patches for the XZ-1: the E-P2's file (after fovea's hooks.c for the
   E-M10 II) with the XZ-1's addresses in the comments; the cache driver is the same code on both. The patch
   is written through the uncached alias with interrupts masked, the D-cache is written back and the I-cache
   invalidated. No core map of the XZ-1 exists: another core, if one runs the patched code, is neither
   stopped nor invalidated. */
#include <oly.h>

#define JMP_SIZE 5

/* CHCTR (firmware.toml data.chctr): ICEN 1, ICBUSY 4, ICINV 0x10, DCINV 0x20, the bits the XZ-1's
   own cache driver uses (cache_invalidate 0x6ECA2DAC, cache_busy 0x6ECA2DD2). Every write is an
   explicit value: the INV bits are never written back as read (a DCINV reading 1 would otherwise
   be re-asserted with dirty lines in the D-cache). Every wait is bounded. */
#define CHCTR ((volatile uint16_t *)FW_CHCTR)
#define CHCTR_ICEN 0x01u
#define CHCTR_ICBUSY 0x04u
#define CHCTR_ICINV 0x10u
#define CHCTR_INV 0x30u /* ICINV | DCINV */
#define OLY_XZ1_ICBUSY_POLLS 20000u

static struct oly_icache_stats icache;

static int icache_wait(uint32_t *polls)
{
	for (uint32_t i = 0; i < OLY_XZ1_ICBUSY_POLLS; i++) {
		if (!(*CHCTR & CHCTR_ICBUSY)) {
			*polls = i;
			return 0;
		}
	}
	*polls = OLY_XZ1_ICBUSY_POLLS;
	return -1;
}

/* `off`: CHCTR with ICEN and the INV bits clear, already written. */
static int icache_drop(uint16_t off)
{
	if (icache_wait(&icache.polls[0]))
		return OLY_ICACHE_EBUSY;
	*CHCTR = off | CHCTR_ICINV;
	icache.chctr[2] = *CHCTR;
	if (icache_wait(&icache.polls[1]))
		return OLY_ICACHE_ETIMEOUT;
	return 0;
}

/* Interrupts masked by the caller. */
static int icache_invalidate_locked(void)
{
	uint16_t entry = *CHCTR;
	uint16_t base = entry & ~CHCTR_INV; /* restored at exit: ICEN as at entry */
	uint16_t off = base & ~CHCTR_ICEN;

	icache.chctr[0] = entry;
	icache.chctr[2] = 0;
	icache.polls[1] = 0;
	*CHCTR = off;
	icache.chctr[1] = *CHCTR;
	int result = icache_drop(off);
	*CHCTR = base;
	icache.chctr[3] = *CHCTR;
	icache.runs++;
	if (result)
		icache.timeouts++;
	for (int i = 0; i < 2; i++)
		if (icache.polls[i] > icache.polls_max)
			icache.polls_max = icache.polls[i];
	return result;
}

void oly_icache_get_stats(struct oly_icache_stats *out)
{
	*out = icache;
}

static void jmp_to_stub(const struct oly_hook *hook, uint8_t *out)
{
	uint32_t rel = hook->stub - hook->entry;

	out[0] = 0xdc; /* jmp d32, relative to the jmp */
	for (int i = 1; i < JMP_SIZE; i++)
		out[i] = rel >> (8 * (i - 1));
}

static bool holds(const volatile uint8_t *at, const uint8_t *bytes, unsigned int n)
{
	for (unsigned int i = 0; i < n; i++)
		if (at[i] != bytes[i])
			return false;
	return true;
}

/* Stores only the bytes that differ: a hook writes its JMP_SIZE head, never the checked tail. */
static void put(volatile uint8_t *at, const uint8_t *bytes, unsigned int n)
{
	for (unsigned int i = 0; i < n; i++)
		if (at[i] != bytes[i])
			at[i] = bytes[i];
}

/* Interrupts masked by the caller. dcache_purge_all is not IRQ-safe by itself (firmware.toml);
   here it runs masked, as the reset code runs it. */
static int patch_locked(uint32_t addr, const uint8_t *from, const uint8_t *to, unsigned int n)
{
	volatile uint8_t *at = OLY_UNCACHED(addr);

	/* No dirty line may be written back over the patch later. */
	fw_dcache_purge_all();
	if (!holds(at, from, n))
		return OLY_HOOK_EBYTES;
	put(at, to, n);
	int result = holds(at, to, n) ? 0 : OLY_HOOK_EVERIFY;
	fw_dcache_purge_all();
	if (result == 0 && icache_invalidate_locked() != 0)
		result = OLY_HOOK_EICACHE;
	if (result == 0)
		return 0;
	/* Nothing fetched the patch since the write: the I-cache holds old lines or none. */
	put(at, from, n);
	fw_dcache_purge_all();
	return result;
}

int oly_code_patch(uint32_t addr, const uint8_t *from, const uint8_t *to, unsigned int n)
{
	uint32_t psw = oly_irq_save();
	int result = patch_locked(addr, from, to, n);

	oly_irq_restore(psw);
	return result;
}

/* The whole stock span with its first JMP_SIZE bytes replaced by `head`. */
static void span(const struct oly_hook *hook, const uint8_t *head, uint8_t *out)
{
	for (int i = 0; i < hook->length; i++)
		out[i] = i < JMP_SIZE ? head[i] : hook->original[i];
}

static int replace(const struct oly_hook *hook, const uint8_t *from, const uint8_t *to)
{
	uint8_t old[sizeof(hook->original)], new[sizeof(hook->original)];

	span(hook, from, old);
	span(hook, to, new);
	return oly_code_patch(hook->entry, old, new, hook->length);
}

int oly_hook_install(struct oly_hook *hook)
{
	uint8_t jmp[JMP_SIZE];

	if (hook->installed)
		return 0;
	jmp_to_stub(hook, jmp);
	int result = replace(hook, hook->original, jmp);
	if (result == 0)
		hook->installed = 1;
	return result;
}

int oly_hook_remove(struct oly_hook *hook)
{
	uint8_t jmp[JMP_SIZE];

	if (!hook->installed)
		return 0;
	jmp_to_stub(hook, jmp);
	int result = replace(hook, jmp, hook->original);
	if (result == 0)
		hook->installed = 0;
	return result;
}
