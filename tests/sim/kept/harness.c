/* plugin/filmlook/kept.c in the GDB simulator with the E-P2's own settings code (entry.S, tests/test_kept.py): start with an
   empty flash, choose, save, lose the RAM, start again. Exit status 0, or the check's number. After tests/sim/xzsaved. */
#include <oly.h>

#include "kept.h"

#define FLASH 0xAFFDA000u		/* the block's copy in flash, as the camera reads it */
#define BLOCK ((volatile uint8_t *)KEPT_BLOCK)
#define PICTURE_MODE (*(volatile uint8_t **)(KEPT_INDEX + (KEPT_PICTURE_MODE >> 4) * 8 + 4))

unsigned int call_init(void), call_run(const uint16_t *request);
void stub_flash(void);

static unsigned int writes;
static uint32_t last_to, last_size;

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

void plugin_main(uint32_t base, uint32_t size)
{
	(void)base, (void)size;
}

unsigned int flash(const uint32_t *from, uint32_t *to, uint32_t size, uint32_t mode)
{
	check(!mode && (uint32_t)to >= 0xAFF00000u, 1);
	for (uint32_t i = 0; i < size / 4; i++)
		to[i] = from[i];
	writes++;
	last_to = (uint32_t)to;
	last_size = size;
	return 0;
}

static void jump(uint32_t at, uint32_t to)
{
	volatile uint8_t *p = (volatile uint8_t *)at;

	p[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		p[1 + i] = (to - at) >> (8 * i);
}

/* returns 0 to a CALL with these registers and this frame */
static void nothing(uint32_t at, uint8_t regs, uint8_t frame)
{
	volatile uint8_t *p = (volatile uint8_t *)at;

	p[0] = 0x00;
	p[1] = 0xDF;
	p[2] = regs;
	p[3] = frame;
}

/* FUN_6f373d3a's request: save both flash blocks */
static void save(void)
{
	static const uint16_t request[16] = { 1, 0, 0, 1, 1, 0 };

	check(!call_run(request), 2);
}

/* Off and on again: the RAM holds nothing of before */
static void restart(void)
{
	for (uint32_t a = 0x60392700; a < 0x603E7000; a += 4)
		*(volatile uint32_t *)a = a < KEPT_INDEX ? 0 : 0xA5A5A5A5;
	call_init();
}

static bool same(const uint32_t *a, const uint32_t *b)
{
	return !memcmp(a, b, 4 * KEPT_MODES);
}

void harness_main(void)
{
	const uint32_t chosen[4] = { KEPT_WORD(kept_id("Velvia"), 1), KEPT_WORD(0, 0), KEPT_WORD(kept_id("Portra400"), 2),
				     KEPT_WORD(kept_id("AcrosR"), 3) };
	const uint32_t next[4] = { chosen[0], KEPT_WORD(kept_id("TriX"), 0), chosen[2], chosen[3] };
	static const uint32_t nines[4] = { 9, 9, 9, 9 };
	uint32_t now[4] = { 9, 9, 9, 9 };

	jump(0x6F1BF219, (uint32_t)stub_flash);
	nothing(0x6F1A7B5B, 0, 0);		/* the kernel is not there: which task asks, */
	nothing(0x6F1A2D36, 0x20, 12);		/* task switching off */
	nothing(0x6F1A2E18, 0x20, 12);		/* and on */
	nothing(0x6F1A3070, 0x20, 4);		/* its number */
	nothing(0x6F2A3B31, 0, 0);		/* a word of the small block, which a chip of its own keeps */
	nothing(0x6F1908CF, 0, 0);		/* a character of debug text */
	nothing(0x6F1E3463, 0xF0, 0x2C);	/* error log */
	check(KEPT_LOOK(chosen[0]) == kept_id("Velvia") && KEPT_GRAIN(chosen[0]) == 1 && KEPT_GRAIN(chosen[3]) == 3 &&
	      !KEPT_LOOK(chosen[1]), 3);

	/* before the camera has its settings: no place, and nothing is written */
	check(kept_load(now) == KEPT_NO_BLOCK && same(now, nines), 10);
	kept_store(chosen);
	for (uint32_t i = 0; i < KEPT_SIZE; i++)
		check(!BLOCK[i], 11);

	/* a camera that never had a record; its flash block is not valid, so it takes the defaults and the tail is what it was */
	restart();
	check(*(volatile uint16_t *)KEPT_BLOCK == KEPT_VERSION, 12);
	check(kept_load(now) == KEPT_NONE && same(now, nines), 13);
	save();
	check(writes == 2 && *(volatile uint16_t *)FLASH == KEPT_VERSION, 14);	/* both blocks, for the first time */
	save();
	check(writes == 2, 15);			/* nothing changed: the camera writes nothing */
	kept_load(now);
	save();
	check(writes == 2, 16);

	/* a choice alone makes the camera write its block, only that one, whole */
	uint8_t before = *PICTURE_MODE;
	kept_store(chosen);
	check(*PICTURE_MODE == before, 17);
	save();
	check(writes == 3 && last_to == FLASH && last_size == KEPT_SIZE, 18);
	kept_store(chosen);
	save();
	check(writes == 3, 19);			/* the same choice: no flash write */

	restart();
	check(kept_load(now) == KEPT_FOUND && same(now, chosen) && *PICTURE_MODE == before, 20);

	/* the camera's own setting and ours together; every byte but the record's is the camera's */
	*PICTURE_MODE = 5;
	kept_store(next);
	for (uint32_t i = KEPT_USED; i < KEPT_SIZE; i++)
		check((i >= KEPT_AT && i < KEPT_AT + KEPT_BYTES) || BLOCK[i] == ((volatile uint8_t *)FLASH)[i], 21);
	save();
	restart();
	check(kept_load(now) == KEPT_FOUND && same(now, next) && *PICTURE_MODE == 5, 22);

	/* a damaged record; a damaged block (the camera's defaults, and no record of ours to trust) */
	memcpy(now, nines, sizeof(now));
	BLOCK[KEPT_AT + 9] ^= 1;
	check(kept_load(now) == KEPT_NONE && same(now, nines), 25);
	((volatile uint8_t *)FLASH)[0x100] ^= 1;
	restart();
	check(*PICTURE_MODE == before && kept_load(now) == KEPT_NONE && same(now, nines), 26);

	/* a block that is not as expected: left alone */
	*(volatile uint16_t *)KEPT_BLOCK = KEPT_VERSION + 1;
	check(kept_load(now) == KEPT_NO_BLOCK, 27);
	kept_store(chosen);
	check(*(volatile uint32_t *)(KEPT_BLOCK + KEPT_AT) == 0xA5A5A5A5, 28);
	check(0, 0);
}
