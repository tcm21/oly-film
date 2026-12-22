/* plugin/memshot in the GDB simulator, run by tests/test_memshot.py: img_exec at its real address
   with its real relocate span, then a stand-in that lists each pass; stand-ins for the heap and its
   semaphore; and ede17() as the camera's FUN_6f1ede17 calls the pass until the JPEG fits. Exit
   status 0, or the check's number. */
#include <oly.h>

#include "memshot.h"

#define CTRL ((uint32_t *)0x6047D0B0u)
#define CTRL8 ((uint8_t *)0x6047D0B0u)
#define SEM_ID (*(volatile int16_t *)0x6F1AC6ECu)
#define USED ((volatile uint8_t *)0x603F7C84u)
#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define WH (3024u << 16 | 4032u)
#define PICTURE 0xAACD26E0u	/* the heap's fourth block */
#define JPEG 0xAA544AE0u
#define RAW 0xA0AE1EE0u
#define BUDGET 6096384u
#define SIZE 4800000u

struct pass {
	uint32_t w[40], at;
};
static struct pass pass[24];
static uint32_t passes, held, waits, finds, frees, give, sem_result, fail_mode, fail_status, too_big;
static uint32_t freed, other[40];

unsigned int harness_exec(void *c);

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

unsigned int stock_exec(uint32_t *c)
{
	const uint8_t mode = ((const uint8_t *)c)[0x9B];
	struct pass *p = &pass[passes++];

	check(passes <= 24, 1);
	check(!held, 2);	/* never in the heap's semaphore */
	for (int i = 0; i < 40; i++)
		p->w[i] = c[i];
	p->at = (uint32_t)c;
	TIMER -= 1000;		/* it counts down */
	if (mode == fail_mode)
		return fail_status;
	if (mode == 0 || mode == 1 || mode == 21) {	/* the encoder writes the size back */
		c[0x2C / 4] = SIZE;
		if (((const uint8_t *)c)[0x8E] == 3)	/* a measuring pass, in any of these modes */
			return 0x2D70;
		if (too_big) {
			too_big--;
			return 0x2D71;
		}
	}
	return 0;
}

int mock_sem_wait(int id, int timeout)
{
	check(id == 16 && timeout == -1 && !held, 3);
	waits++;
	if (sem_result)
		return (int)sem_result;
	held = 1;
	return 0;
}

int mock_sem_signal(int id)
{
	check(id == 16 && held, 4);
	held = 0;
	return 0;
}

unsigned int mock_heap_find(unsigned int bytes)
{
	check(held && bytes == MS_PICTURE, 5);
	finds++;
	return give;
}

void mock_heap_free(unsigned int a)
{
	check(!held, 6);
	frees++;
	freed = a;
}

/* FUN_6f59f24b's ctrl as test 80 logged it, then FUN_6f59fbc3's fields */
static void shot(uint32_t wh, uint32_t flags, uint8_t mode)
{
	for (int i = 0; i < 40; i++)
		CTRL[i] = 0xC0DE0000u + i;
	CTRL[0] = RAW;
	CTRL[0x1C / 4] = JPEG;
	CTRL[0x2C / 4] = BUDGET;
	CTRL[0x34 / 4] = flags;
	CTRL[0x68 / 4] = wh;
	CTRL[0x74 / 4] = wh;
	*(uint16_t *)(CTRL8 + 0x8C) = 777;
	CTRL8[0x8E] = mode ? 3 : 1;
	CTRL8[0x9B] = mode;
	passes = waits = finds = frees = freed = 0;
}

static unsigned int ede17(void)
{
	unsigned int n = 1, r = harness_exec(CTRL);

	if (r == 0x2D70 || r == 0x2D71) {
		CTRL8[0x8E] = 1;
		if (CTRL8[0x9B] == 1)
			CTRL8[0x9B] = 0;
		do {
			n++;
			*(uint16_t *)(CTRL8 + 0x8C) += 1;
			CTRL[0x2C / 4] = BUDGET;
			r = harness_exec(CTRL);
			if (r != 0x2D71)
				break;
		} while (n < 10);
	}
	return r;
}

static int all_stock(void)
{
	for (uint32_t i = 0; i < passes; i++)
		if (pass[i].at != (uint32_t)CTRL)
			return 0;
	return 1;
}

static uint16_t half(const struct pass *p, unsigned int at)
{
	return *(const uint16_t *)((const uint8_t *)p->w + at);
}

static uint8_t byte(const struct pass *p, unsigned int at)
{
	return ((const uint8_t *)p->w)[at];
}

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;
	const struct ms_shot *s = ms_st.shot;

	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	TIMER = 0x100;		/* wraps during the run */
	SEM_ID = 16;
	give = PICTURE;
	fail_mode = 0xFF;

	/* another task's passes go straight through, whatever their mode */
	for (int m = 0; m < 28; m++) {
		((uint8_t *)other)[0x9B] = m;
		passes = 0;
		harness_exec(other);
		check(passes == 1 && pass[0].at == (uint32_t)other && !ms_st.shots, 10);
	}

	/* first shot: the camera's own, both calls */
	shot(WH, 0x00800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 11);
	check(ms_st.shots == 1 && s[0].route == MS_STOCK && s[0].calls == 2, 12);
	check(s[0].status[0] == 0x2D70 && s[0].encode_us == 2000 && s[0].bytes == SIZE, 13);

	/* second: develop, then an encode for each of the two calls */
	shot(WH, 0x00800000, 1);
	USED[0] = USED[2] = 1;
	check(ede17() == 0 && passes == 3 && waits == 1 && finds == 1, 14);
	check(frees == 1 && freed == PICTURE && !ms_st.picture && !ms_st.active, 15);
	for (int i = 0; i < 40; i++)	/* the develop: the camera's ctrl but for output and mode */
		if (i != 0x10 / 4 && i != 0x98 / 4)
			check(pass[0].w[i] == (i == 0 ? RAW : i == 0x1C / 4 ? JPEG : i == 0x2C / 4 ? BUDGET :
					       i == 0x34 / 4 ? 0x00800000 : i == 0x68 / 4 || i == 0x74 / 4 ? WH :
					       i == 0x8C / 4 ? (0xC0030000u | 777) :
					       0xC0DE0000u + i), 16);
	check(pass[0].w[4] == PICTURE && byte(&pass[0], 0x9B) == 4 && pass[0].at != (uint32_t)CTRL, 17);
	for (int i = 1; i < 3; i++) {
		const struct pass *p = &pass[i];

		check(p->w[0] == PICTURE && p->w[7] == JPEG && p->w[0x2C / 4] == BUDGET, 18);
		check(p->w[0x34 / 4] == 0 && p->w[0x38 / 4] == 0xC0DE000E && p->w[0x3C / 4] == 0xC0DE000F, 19);
		check(half(p, 0x46) == 4032 && half(p, 0x48) == 4032 && half(p, 0x4A) == 3024 &&
		      half(p, 0x4C) == 0 && half(p, 0x4E) == 4032 && half(p, 0x50) == 3024 &&
		      half(p, 0x52) == 2016 && half(p, 0x54) == 1512, 20);
		check(p->w[0x68 / 4] == WH && p->w[0x70 / 4] == 0 && p->w[0x74 / 4] == WH, 21);
		check(half(p, 0x8A) == 100 && half(p, 0x8C) == 776 + i && byte(p, 0x8E) == (i == 1 ? 3 : 1) &&
		      byte(p, 0x8F) == 4 && byte(p, 0x9B) == 21, 22);
	}
	check(CTRL[0x2C / 4] == SIZE && CTRL[0] == RAW && CTRL[4] == 0xC0DE0004, 23);
	check(half((const struct pass *)CTRL, 0x46) == 0xC0DE, 24);
	check(s[1].route == MS_MEMORY && s[1].calls == 2 && s[1].develop_us == 1000 && s[1].heap == 5, 25);
	check(s[1].wall_us == 3000 && s[1].quality == 778 && s[1].status[1] == 0, 26);

	/* a shot of a burst starts in mode 0 */
	shot(WH, 0x00800000, 0);
	check(ede17() == 0 && passes == 1 && all_stock() && ms_st.shots == 3, 27);

	/* no room in the heap: stock, nothing freed */
	shot(WH, 0x00800000, 1);
	give = 0;
	check(ede17() == 0 && passes == 2 && all_stock() && finds == 1 && !frees, 28);
	check(s[3].route == MS_NO_ROOM, 29);
	give = PICTURE;

	/* the develop fails: the blocks go back before the camera's own pass */
	shot(WH, 0, 1);
	ede17();
	shot(WH, 0, 1);
	fail_mode = 4;
	fail_status = 0x2D10;
	check(ede17() == 0 && passes == 3 && pass[1].at == (uint32_t)CTRL && frees == 1, 30);
	check(s[5].route == MS_FAILED && s[5].develop_status == 0x2D10 && !ms_st.picture, 31);

	/* the encode is cancelled: freed, and the status reaches the camera */
	shot(WH, 0, 1);
	fail_mode = 0xFF;
	ede17();
	shot(WH, 0, 1);
	fail_mode = 21;
	check(ede17() == 0x2D10 && passes == 2 && frees == 1 && !ms_st.active, 32);
	fail_mode = 0xFF;

	/* never small enough: ten calls, then freed */
	shot(WH, 0, 1);
	ede17();
	shot(WH, 0, 1);
	too_big = 100;
	check(ede17() == 0x2D71 && passes == 11 && frees == 1 && !ms_st.active, 33);
	check(s[9].calls == 10, 34);
	too_big = 0;

	/* other sizes, art filters, ISO above 2304: stock, and they do not count */
	uint32_t seen = ms_st.seen;
	shot(1440u << 16 | 1920u, 0x00800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 35);
	shot(WH, 0x20800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 36);
	shot(WH, 0x80800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 37);
	check(ms_st.seen == seen && s[12].route == MS_OTHER, 38);

	/* no semaphore: not asked; a wrong address: given back, not used */
	shot(WH, 0, 1);
	ede17();
	shot(WH, 0, 1);
	sem_result = 0xFFFFFFFE;
	check(ede17() == 0 && passes == 2 && all_stock() && !finds, 39);
	sem_result = 0;
	shot(WH, 0, 1);
	ede17();
	shot(WH, 0, 1);
	give = 0xACA00000;	/* a picture there would leave the heap */
	check(ede17() == 0 && passes == 2 && all_stock() && frees == 1, 40);
	give = PICTURE;

	/* full: still works, and is counted */
	while (ms_st.shots < MS_SHOTS) {
		shot(WH, 0, 1);
		ede17();
	}
	shot(WH, 0, 1);
	ede17();
	shot(WH, 0, 1);
	ede17();
	check(ms_st.dropped == 2 && !ms_st.picture && !ms_st.active, 41);

	check(!ms_heap_idle(), 42);
	USED[0] = USED[2] = 0;
	check(ms_heap_idle(), 43);
	ms_report();
	check(ms_st.shots == 0 && ms_st.dropped == 0, 44);
	check(0, 0);	/* all passed: exit status 0 */
}
