/* plugin/grainmix in the GDB simulator, run by tests/test_grainmix.py: img_exec at its real address
   with its real relocate span, then a stand-in that lists each pass; stand-ins for the heap and its
   semaphore, the flash read (a made-up texture) and the mix; and ede17() as the camera's
   FUN_6f1ede17 calls the pass until the JPEG fits. Exit status 0, or the check's number. */
#include <oly.h>

#include "grainmix.h"

#define CTRL ((uint32_t *)0x6047D0B0u)
#define CTRL8 ((uint8_t *)0x6047D0B0u)
#define SEM_ID (*(volatile int16_t *)0x6F1AC6ECu)
#define USED ((volatile uint8_t *)0x603F7C84u)
#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define WH (3024u << 16 | 4032u)
#define PICTURE 0xAACA5EE0u	/* the heap's fourth block */
#define STRIP (PICTURE + 4032u * 3024u * 2u)
#define SOURCE (STRIP + 160u * 8064u)
#define END (PICTURE + 10u * 0x278C00u)
#define JPEG 0xAA544AE0u
#define RAW 0xA0AE1EE0u
#define BUDGET 6096384u
#define SIZE 4800000u
#define GUARD 0x6B6B6B6Bu

struct pass {
	uint32_t w[40], at;
};
static struct pass pass[24];
static uint32_t passes, held, waits, finds, frees, give, sem_result, fail_mode, fail_status, too_big;
static uint32_t freed, other[40];
static uint32_t reads, read_status, bad_byte, mixes, mix_fail, starts[21], order, flash[64], nflash;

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
	if ((uint32_t)c == (uint32_t)CTRL)
		check(!gm_st.picture, 56);	/* the blocks go back before the camera's own pass */
	for (int i = 0; i < 40; i++)
		p->w[i] = c[i];
	p->at = (uint32_t)c;
	TIMER -= 1000;		/* it counts down */
	if (mode == 4) {	/* the develop: what the checks read, a mark in the last word */
		check(!order, 60);
		order = 1;
		for (uint32_t i = 0; i < 8064 * 3024; i += 8064 - 4)
			*(volatile uint32_t *)(c[4] + i) = 0x80F08040u;
		for (uint32_t r = 143; r < 145; r++)
			for (uint32_t x = 0; x < 8064; x += 4)
				*(volatile uint32_t *)(c[4] + r * 8064 + x) = 0x70C09010u;
	}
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
	check(held && bytes == 10 * 0x278C00u, 5);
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
static uint8_t texel(uint32_t at)
{
	return (at * 2654435761u) >> 26;
}

unsigned int mock_flash_read(uint32_t to, uint32_t from, uint32_t bytes, uint32_t mode)
{
	check(!held && order == 1, 61);		/* after the develop, before the mix */
	order = 2;
	reads++;
	check(mode == 0x101 && !(bytes % 512) && !((from - 0x41560400u) % 512), 62);
	check(from >= 0x41560400u && from + bytes <= 0x41560400u + 0x240000u, 63);
	check(to == SOURCE && !(to % 32) && to + bytes <= END, 64);
	TIMER -= 5000;
	if (read_status)
		return read_status;
	for (uint32_t i = 0; i < bytes; i += 4)
		*(volatile uint32_t *)(to + i) = texel(i) | texel(i + 1) << 8 | texel(i + 2) << 16 |
						 (uint32_t)texel(i + 3) << 24;
	if (bad_byte)
		for (uint32_t i = 0; i < bytes; i += 4096)
			*(volatile uint8_t *)(to + i) = 0x40;
	flash[nflash++ % 64] = from;
	return 0;
}

unsigned int mock_img_mix(const struct gm_mix *m)
{
	uint32_t i = mixes % 21;

	check(!held && order == 2, 65);
	TIMER -= 700;
	if (mix_fail && mixes + 1 == mix_fail)
		return 0x2D10;
	mixes++;
	check(m->in1 == PICTURE + i * 144 * 8064 && m->out == m->in1, 66);
	check(m->in2 >= STRIP && m->in2 + 144 * 8064 <= SOURCE && !((m->in2 - STRIP) % 256), 67);
	check(m->w == 4032 && m->w2 == 4032 && m->h == 144 && m->h2 == 144, 68);
	check(m->weight1 == 0x100 && m->code == 0x10 && m->kind == 0 && m->cancel == 0xC0DE000E, 69);
	check(m->weight2 == 0x20 || m->weight2 == 0x40 || m->weight2 == 0x80, 70);
	starts[i] = m->in2 - STRIP;
	if (i == 20)
		order = 3;
	/* the rows the plugin samples: first, last, and both sides of the first seam */
	for (uint32_t r = 0; r < 144; r += 143)
		for (uint32_t x = 0; x < 8064; x++) {
			volatile uint8_t *p = (volatile uint8_t *)(m->in1 + r * 8064 + x);
			uint32_t v = *p + *(volatile uint8_t *)(m->in2 + r * 8064 + x) * m->weight2 / 256;

			*p = v > 255 ? 255 : v;
		}
	return 0;
}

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
	reads = mixes = order = 0;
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

/* the next shot is the camera's own; then 0x20, 0x40, 0x80 */
static void to_grain(void)
{
	while (gm_st.seen % 4 != 1) {
		shot(WH, 0, 1);
		give = 0;
		ede17();
		give = PICTURE;
	}
	shot(WH, 0, 1);
}

static void check_strip(void)
{
	const volatile uint8_t *t = (const volatile uint8_t *)STRIP;
	uint32_t differ = 0;

	for (uint32_t r = 0; r < 160; r++) {
		const volatile uint8_t *row = t + r * 8064;
		uint32_t found = 0;

		/* the row is a run of the source: find it by its first bytes, then compare a spread */
		for (uint32_t s = 0; s + 4032 <= 471 * 512 && !found; s += 4) {
			if (texel(s) != row[0] || texel(s + 1) != row[2] || texel(s + 2) != row[4] ||
			    texel(s + 3) != row[6] || texel(s + 5) != row[10])
				continue;
			found = 1;
			for (uint32_t x = 0; x < 4032 && found; x += 61)
				found = texel(s + x) == row[2 * x];
			if (found && texel(s + 4031) != row[8062])
				found = 0;
		}
		check(found, 71);
		for (uint32_t x = 1; x < 8064; x += 2)
			if (row[x])
				check(0, 72);		/* colour is not touched */
		differ += r && row[0] != row[0 - 8064];
	}
	check(differ > 100, 73);
}

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;
	const struct gm_shot *s = gm_st.shot;
	static const uint16_t weight[8] = { 0, 0x20, 0x40, 0x80, 0, 0x20, 0x40, 0x80 };

	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	TIMER = 0x100;		/* wraps during the run */
	SEM_ID = 16;
	give = PICTURE;
	fail_mode = 0xFF;
	for (uint32_t i = 0; i < 64; i += 4)
		*(volatile uint32_t *)(END + i) = GUARD;

	/* another task's passes go straight through, whatever their mode */
	for (int m = 0; m < 28; m++) {
		((uint8_t *)other)[0x9B] = m;
		if (m == 4)
			continue;
		passes = 0;
		harness_exec(other);
		check(passes == 1 && pass[0].at == (uint32_t)other && !gm_st.shots, 10);
	}

	/* two rounds: the camera's own, then three strengths */
	for (uint32_t n = 0; n < 8; n++) {
		shot(WH, 0x00800000, 1);
		check(ede17() == 0, 11);
		check(s[n].weight == weight[n] && s[n].route == (weight[n] ? GM_GRAIN : GM_STOCK), 12);
		if (!weight[n]) {
			check(passes == 2 && all_stock() && !waits && !reads && !mixes, 13);
			continue;
		}
		check(passes == 3 && waits == 1 && finds == 1 && reads == 1 && mixes == 21, 14);
		check(frees == 1 && freed == PICTURE && !gm_st.picture && !gm_st.active, 15);
		check(byte(&pass[0], 0x9B) == 4 && pass[0].w[4] == PICTURE && pass[0].w[0] == RAW, 16);
		for (int i = 1; i < 3; i++) {
			const struct pass *p = &pass[i];

			check(p->w[0] == PICTURE && p->w[7] == JPEG && p->w[0x2C / 4] == BUDGET, 17);
			check(byte(p, 0x8E) == (i == 1 ? 3 : 1) && byte(p, 0x9B) == 21, 18);
			check(half(p, 0x8C) == 776 + i && p->w[0x34 / 4] == 0, 19);
		}
		check(CTRL[0x2C / 4] == SIZE && CTRL[0] == RAW && CTRL[4] == 0xC0DE0004, 20);
		check(s[n].develop_us == 1000 && s[n].load_us == 5000 && s[n].mix_us == 21 * 700, 21);
		if (n == 1)
			check_strip();
		/* the samples: the arithmetic of the mix, at rows the stand-in mixed */
		for (int k = 1; k < 3; k++)
			for (int b = 0; b < 32; b += 8) {
				uint32_t p = s[n].sample[k][0] >> b & 255, t = s[n].sample[k][1] >> b & 255;
				uint32_t v = p + t * weight[n] / 256;

				check(s[n].sample[k][0] == 0x70C09010u, 22);
				check((s[n].sample[k][2] >> b & 255) == (v > 255 ? 255 : v), 23);
				check(t < 64 && (!(b & 8) || !t), 24);
			}
	}
	uint32_t same = 0;
	for (int i = 1; i < 21; i++)
		same += starts[i] == starts[i - 1];
	check(same < 3, 25);			/* the strip starts elsewhere in each pass */
	check(flash[0] != flash[1] || flash[1] != flash[2], 26);

	/* no room in the heap: stock, nothing freed, and the turn is used */
	to_grain();
	give = 0;
	check(ede17() == 0 && passes == 2 && all_stock() && finds == 1 && !frees && !reads, 28);
	check(s[gm_st.shots - 1].route == GM_NO_ROOM && s[gm_st.shots - 1].weight == 0x20, 29);
	give = PICTURE;

	/* each step that can fail: the blocks go back, and the camera makes the shot */
	for (int k = 0; k < 5; k++) {
		to_grain();
		fail_mode = k == 0 ? 4 : 0xFF;
		fail_status = 0x2D10;
		read_status = k == 1 ? 3 : 0;
		bad_byte = k == 2;
		mix_fail = k == 3 ? 1 : k == 4 ? 21 : 0;
		check(ede17() == 0 && passes == 3 && pass[1].at == (uint32_t)CTRL &&
		      pass[2].at == (uint32_t)CTRL && frees == 1, 30 + k);
		check(s[gm_st.shots - 1].route == GM_FAILED && !gm_st.picture && !gm_st.active, 35);
		check(s[gm_st.shots - 1].fail_step == (k == 0 ? GM_DEVELOP : k == 1 ? GM_LOAD :
						      k == 2 ? GM_CHECK : GM_MIX), 36);
		fail_mode = 0xFF;
		read_status = bad_byte = mix_fail = 0;
		if (gm_st.shots > 24)
			gm_report();
	}

	/* the encode is cancelled: freed, and the status reaches the camera */
	to_grain();
	fail_mode = 21;
	check(ede17() == 0x2D10 && passes == 2 && frees == 1 && !gm_st.active, 40);
	fail_mode = 0xFF;

	/* never small enough: ten calls, one develop and one mix, then freed */
	gm_report();
	to_grain();
	too_big = 100;
	check(ede17() == 0x2D71 && passes == 11 && mixes == 21 && frees == 1 && !gm_st.active, 41);
	check(s[gm_st.shots - 1].calls == 10, 42);
	too_big = 0;

	/* other sizes, art filters, ISO above 2304: stock, and they do not count */
	uint32_t seen = gm_st.seen;
	shot(1440u << 16 | 1920u, 0x00800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 43);
	shot(WH, 0x20800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 44);
	shot(WH, 0x80800000, 1);
	check(ede17() == 0 && passes == 2 && all_stock() && !waits, 45);
	check(gm_st.seen == seen && s[gm_st.shots - 1].route == GM_OTHER, 46);

	/* a burst's frame starts in mode 0: one encode */
	to_grain();
	CTRL8[0x9B] = 0;
	CTRL8[0x8E] = 1;
	check(ede17() == 0 && passes == 2 && byte(&pass[1], 0x8E) == 1 && frees == 1, 47);

	/* no semaphore: not asked; a wrong address: given back, not used */
	to_grain();
	sem_result = 0xFFFFFFFE;
	check(ede17() == 0 && passes == 2 && all_stock() && !finds, 48);
	sem_result = 0;
	to_grain();
	give = PICTURE + 4 * 0x278C00u;		/* a picture there would leave the heap */
	check(ede17() == 0 && passes == 2 && all_stock() && frees == 1 && !reads, 49);
	give = PICTURE;

	/* full: still works, and is counted */
	give = 0;
	while (gm_st.shots < GM_SHOTS) {
		shot(WH, 0, 1);
		ede17();
	}
	give = PICTURE;
	while (gm_st.seen % 4 != 1) {
		shot(WH, 0, 1);
		ede17();
	}
	uint32_t dropped = gm_st.dropped;
	shot(WH, 0, 1);
	check(ede17() == 0 && passes == 3 && mixes == 21 && frees == 1, 50);
	check(gm_st.dropped == dropped + 1 && !gm_st.picture && !gm_st.active, 51);

	for (uint32_t i = 0; i < 64; i += 4)
		check(*(volatile uint32_t *)(END + i) == GUARD, 52);	/* nothing past the 10 blocks */
	USED[0] = 1;
	check(!gm_heap_idle(), 53);
	USED[0] = 0;
	check(gm_heap_idle(), 54);
	gm_report();
	check(gm_st.shots == 0 && gm_st.dropped == 0, 55);
	check(0, 0);	/* all passed: exit status 0 */
}
