/* plugin/xzlook/saved.c in the GDB simulator with the camera's own settings code (entry.S, tests/test_xzsaved.py): start with an
   empty flash, choose, save, lose the RAM, start again. Exit status 0, or the check's number. */
#include <oly.h>

#include "saved.h"

#define FLASH 0xAFFDA000u		/* the block's copy in flash, as the camera reads it */
#define BLOCK ((volatile uint8_t *)SV_BLOCK)
#define PICTURE_MODE (*(volatile uint8_t **)(SV_INDEX + (SV_PICTURE_MODE >> 4) * 8 + 4))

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

/* FUN_6edde8e1's request: save both flash blocks */
static void save(void)
{
	static const uint16_t request[16] = { 1, 0, 0, 1, 1, 0 };

	check(!call_run(request), 2);
}

/* Off and on again: the RAM holds nothing of before */
static void restart(void)
{
	for (uint32_t a = 0x60648000; a < 0x60704000; a += 4)
		*(volatile uint32_t *)a = a >= 0x606481F8 && a < 0x606482A4 ? 0 : 0xA5A5A5A5;
	call_init();
}

static bool same(const uint8_t *a, const uint8_t *b)
{
	return !memcmp(a, b, SAVED_MODES);
}

void harness_main(void)
{
	static const uint8_t file[4] = { SAVED_BYTE(19, 3), SAVED_BYTE(0, 3), SAVED_BYTE(1, 3), SAVED_BYTE(2, 3) };
	static const uint8_t other[4] = { SAVED_BYTE(19, 3), SAVED_BYTE(0, 3), SAVED_BYTE(3, 3), SAVED_BYTE(2, 3) };
	static const uint8_t chosen[4] = { SAVED_BYTE(8, 1), SAVED_BYTE(25, 0), SAVED_BYTE(0, 2), SAVED_BYTE(24, 3) };
	uint8_t now[4] = { 9, 9, 9, 9 };
	static const uint8_t nines[4] = { 9, 9, 9, 9 };

	jump(0x6EC9D3EC, (uint32_t)stub_flash);
	nothing(0x6EC909FF, 0, 0);		/* interrupts off, and as before */
	nothing(0x6EC90A20, 0, 0);
	nothing(0x6ED064F1, 0x20, 8);		/* debug text */
	nothing(0x6ED2C54B, 0xF0, 0x2C);	/* error log */
	for (int i = 0; i < 4; i++)
		check(SAVED_LOOK(chosen[i]) == (const uint8_t[]){ 8, 25, 0, 24 }[i] && SAVED_GRAIN(chosen[i]) == (const uint8_t[]){ 1, 0, 2, 3 }[i], 3);

	/* before the camera has its settings: no place, and nothing is written */
	check(saved_load(file, now) == SAVED_NO_BLOCK && same(now, nines), 10);
	saved_store(file, chosen);
	for (uint32_t i = 0; i < SV_SIZE; i++)
		check(!BLOCK[i], 11);

	/* a camera that never had a record; its flash block is not valid, so it takes the defaults and the tail is what it was */
	restart();
	check(*(volatile uint16_t *)SV_BLOCK == SV_VERSION && *PICTURE_MODE == 0, 12);
	check(saved_load(file, now) == SAVED_NONE && same(now, nines), 13);
	save();
	check(writes == 2 && *(volatile uint16_t *)FLASH == SV_VERSION, 14);	/* both blocks, for the first time */
	save();
	check(writes == 2, 15);			/* nothing changed: the camera writes nothing */
	saved_load(file, now);
	save();
	check(writes == 2, 16);

	/* a choice alone makes the camera write its block, only that one, whole */
	uint8_t before = *PICTURE_MODE;
	saved_store(file, chosen);
	check(*PICTURE_MODE == before, 17);
	save();
	check(writes == 3 && last_to == FLASH && last_size == SV_SIZE, 18);
	saved_store(file, chosen);
	save();
	check(writes == 3, 19);			/* the same choice: no flash write */

	restart();
	check(saved_load(file, now) == SAVED_FOUND && same(now, chosen) && *PICTURE_MODE == before, 20);

	/* the camera's own setting and ours together; every byte but the record's 16 is the camera's */
	*PICTURE_MODE = 5;
	saved_store(file, file);
	for (uint32_t i = SV_USED; i < SV_SIZE; i++)
		check((i >= SV_AT && i < SV_AT + 16) || BLOCK[i] == ((volatile uint8_t *)FLASH)[i], 21);
	save();
	restart();
	check(saved_load(file, now) == SAVED_FOUND && same(now, file) && *PICTURE_MODE == 5, 22);

	/* another FILMFX.CFG: it counts, and the record stays for the old one until the next choice */
	memcpy(now, nines, 4);
	check(saved_load(other, now) == SAVED_OTHER_FILE && same(now, nines), 23);
	check(saved_load(file, now) == SAVED_FOUND, 24);

	/* not chosen but there: a damaged record, a damaged block (the camera's defaults, and no record of ours to trust) */
	memcpy(now, nines, 4);
	BLOCK[SV_AT + 9] ^= 1;
	check(saved_load(file, now) == SAVED_NONE && same(now, nines), 25);
	((volatile uint8_t *)FLASH)[0x100] ^= 1;
	restart();
	check(*PICTURE_MODE == 0 && saved_load(file, now) == SAVED_NONE && same(now, nines), 26);

	/* a block that is not as expected: left alone */
	*(volatile uint16_t *)SV_BLOCK = SV_VERSION + 1;
	check(saved_load(file, now) == SAVED_NO_BLOCK, 27);
	saved_store(file, chosen);
	check(*(volatile uint32_t *)(SV_BLOCK + SV_AT) == 0xA5A5A5A5, 28);
	check(0, 0);
}
