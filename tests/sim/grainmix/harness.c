/* plugin/grainmix in the GDB simulator, run by tests/test_grainmix.py: img_exec at its real address
   with its real relocate span, then a stand-in that lists each pass; stand-ins for the heap and its
   semaphore, the flash read (a made-up texture) and the mix; and ede17() as the camera's
   FUN_6f1ede17 calls the pass until the JPEG fits. Exit status 0, or the check's number. */
#include <oly.h>

#include "grainmix.h"

#define CTRL ((uint32_t *)0x6047D0B0u)
#define CTRL8 ((uint8_t *)0x6047D0B0u)
#define SEM_ID (*(volatile int16_t *)0x6F1AC6ECu)
#define IMG_SEM_ID (*(volatile int16_t *)0x6F1AC6EEu)
#define USED ((volatile uint8_t *)0x603F7C84u)
#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define WH (3024u << 16 | 4032u)
#define BLOCKS 0xAACA5EE0u	/* the heap's fourth block */
#define PICTURE (BLOCKS + 0x176000u)
#define STRIP BLOCKS
#define SOURCE (STRIP + 84u * 8064u)
#define CACHED(a) ((a) - 0x40000000u)
#define END (BLOCKS + 10u * 0x278C00u)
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
static uint32_t engine, engine_since, holds, longest_hold, img_sem_result, wide, cancel_word, in_mix;
static uint32_t bands, band_fail, no_unit, block[65];
static uint32_t reads, read_status, bad_byte, mixes, mix_fail, starts[42], order, flash[64], nflash;

static void check_strip(void);
unsigned int harness_exec(void *c);
void harness_block(void *b, void *c);

static void check(int ok, int n);
static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

/* FUN_6f1fec7f after the hook's span: what test 83 rests on */
void stock_block(uint32_t *b, const uint32_t *c)
{
	(void)c;
	check(b[0x18 / 4] == 0x10102, 80);
	b[0xE0 / 4] = 0x6F310BA2u;
}

/* the convert pass (ucMode 23) of one band: the ctrl's fields, the block by way of the hook, then the rows
   the plugin samples through the curve the block has, brightness only */
static unsigned int convert(uint32_t *c)
{
	const uint8_t *c8 = (const uint8_t *)c;
	const uint16_t *h = (const uint16_t *)c, *curve;
	uint32_t at = bands * 144 * 8064;

	check(order == 3 && !held, 81);
	check(c[0] == PICTURE + at && c[4] == BLOCKS + at, 82);
	check(c[4] >= BLOCKS && c[4] + 144 * 8064 <= c[0], 83);	/* only over rows already read */
	check(h[0x46 / 2] == 4032 && h[0x48 / 2] == 4032 && h[0x4A / 2] == 144 && !h[0x4C / 2], 84);
	check(h[0x4E / 2] == 4032 && h[0x50 / 2] == 144 && h[0x52 / 2] == 2016 && h[0x54 / 2] == 72, 85);
	check(c[0x68 / 4] == (144u << 16 | 4032) && c[0x74 / 4] == c[0x68 / 4] && !c[0x70 / 4], 86);
	check(c[0x34 / 4] == 0x20000000 && c[0x38 / 4] == (uint32_t)&cancel_word && c[0x3C / 4] == 0xC0DE000F, 87);
	check(h[0x8A / 2] == 100 && !c8[0x99] && !c8[0x9A], 88);
	TIMER -= 300;
	if (band_fail && bands + 1 == band_fail)
		return 0x2D10;
	block[0x4C / 4] = 0x001E0007;	/* the develop's sharpening is still there */
	if (!no_unit) {
		harness_block(block, c);
		check(block[0x4C / 4] == 0 && block[0xE0 / 4] == (uint32_t)gm_level, 89);
	}
	curve = (const uint16_t *)block[0xE0 / 4];
	bands++;
	for (uint32_t r = 0; r < 144; r += 143)
		for (uint32_t x = 0; x < 8064; x++) {
			uint8_t v = *(volatile uint8_t *)(c[0] + r * 8064 + x);

			*(volatile uint8_t *)(c[4] + r * 8064 + x) = x & 1 ? v : curve[v] >> 2;
		}
	return 0;
}

unsigned int stock_exec(uint32_t *c)
{
	const uint8_t mode = ((const uint8_t *)c)[0x9B];
	struct pass *p = &pass[passes++];

	check(!engine, 103);		/* img_exec waits for the semaphore: we would hang */
	check(!(mode == 23 && c == gm_st.sub), 104);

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

/* FUN_6f1ee184: only with the image semaphore held, only for our mix and curve */
unsigned int mock_img_pass(uint32_t *c)
{
	uint8_t mode = ((const uint8_t *)c)[0x9B];

	check(engine, 105);
	if (mode == 24) {
		in_mix++;
		return 0;
	}
	check(mode == 23 && c == gm_st.sub, 106);
	return convert(c);
}

/* the source as the cache sees it: what was in memory at the last purge */
void mock_purge(void)
{
	if (order == 2)
		for (uint32_t i = 0; i < 471 * 512; i += 4)
			*(volatile uint32_t *)(CACHED(SOURCE) + i) = *(volatile uint32_t *)(SOURCE + i);
}

int mock_sem_wait(int id, int timeout)
{
	if (id == 17) {
		check(timeout == -1 && !engine && !held, 107);
		TIMER -= 40;
		if (img_sem_result)
			return (int)img_sem_result;
		engine = 1;
		engine_since = TIMER;
		holds++;
		return 0;
	}
	check(id == 16 && timeout == -1 && !held, 3);
	waits++;
	if (sem_result)
		return (int)sem_result;
	held = 1;
	return 0;
}

int mock_sem_signal(int id)
{
	if (id == 17) {
		uint32_t t = (engine_since - TIMER) & 0x3FFFFFFF;

		check(engine, 108);
		engine = 0;
		if (t > longest_hold)
			longest_hold = t;
		return 0;
	}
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
	check(!held && !engine && order == 1, 61);		/* after the develop, before the mix */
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
	static uint32_t c[40];
	uint32_t i = mixes % 42, was = in_mix;

	check(!held && order == 2, 65);
	/* the camera's img_mix goes through img_exec's entry */
	for (int k = 0; k < 40; k++)
		c[k] = 0;
	c[0] = m->in1;
	c[0x38 / 4] = m->cancel;
	((uint8_t *)c)[0x9B] = 24;
	if (harness_exec(c))
		return 0x2D10;
	check(in_mix == was + 1, 109);
	TIMER -= 7000;
	if (mix_fail && mixes + 1 == mix_fail)
		return 0x2D10;
	mixes++;
	check(m->in1 == PICTURE + i * 72 * 8064 && m->out == m->in1, 66);
	check(m->in2 >= STRIP && m->in2 + 72 * 8064 <= SOURCE && !((m->in2 - STRIP) % 256), 67);
	check(m->w == 4032 && m->w2 == 4032 && m->h == 72 && m->h2 == 72, 68);
	check(m->weight1 == 0x100 && m->code == 0x10 && m->kind == wide && m->cancel == (uint32_t)&cancel_word, 69);
	check(m->weight2 == 0x80, 70);
	starts[i] = m->in2 - STRIP;
	if (i == 41) {
		static uint32_t once;

		order = 3;
		if (!once++)
			check_strip();
	}
	/* the rows the plugin samples: first, last, and both sides of a seam */
	for (uint32_t r = 0; r < 72; r += 71)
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
	CTRL[0x38 / 4] = (uint32_t)&cancel_word;
	CTRL[0x68 / 4] = wh;
	CTRL[0x74 / 4] = wh;
	*(uint16_t *)(CTRL8 + 0x8C) = 777;
	CTRL8[0x8E] = mode ? 3 : 1;
	CTRL8[0x9B] = mode;
	passes = waits = finds = frees = freed = 0;
	reads = mixes = order = bands = holds = 0;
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

/* the next shot is mixed in bytes (1) or in 16-bit pixels (2) */
static void to_turn(uint32_t turn)
{
	while (gm_st.seen % 3 != turn) {
		shot(WH, 0, 1);
		give = 0;
		ede17();
		give = BLOCKS;
	}
	wide = turn == 2;
	shot(WH, 0, 1);
}

static void to_grain(void)
{
	to_turn(1);
}

static void check_strip(void)
{
	const volatile uint8_t *t = (const volatile uint8_t *)STRIP;
	uint32_t differ = 0;

	for (uint32_t r = 0; r < 84; r++) {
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
	check(differ > 50, 73);
}

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;
	const struct gm_shot *s = gm_st.shot;

	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	entry = (volatile uint8_t *)oly_hook_img_block_convert.entry;
	rel = oly_hook_img_block_convert.stub - oly_hook_img_block_convert.entry;
	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	TIMER = 0x100;		/* wraps during the run */
	SEM_ID = 16;
	IMG_SEM_ID = 17;
	give = BLOCKS;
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

	/* another convert pass keeps the camera's curve and sharpening */
	((uint8_t *)other)[0x9B] = 23;
	block[0x4C / 4] = 0x001E0007;
	harness_block(block, other);
	check(block[0xE0 / 4] == 0x6F310BA2u && block[0x4C / 4] == 0x001E0007 && !gm_st.bands, 57);

	/* the curve: rises, black to 12, white stays white, and about 13 less between */
	for (int i = 1; i < 256; i++)
		check(gm_level[i] >= gm_level[i - 1], 58);
	check(gm_level[12] == 0 && gm_level[255] == 1023 && gm_level[128] == (1151 * 1023 + 1275) / 2550, 59);

	/* three rounds: the camera's own, grain, grain with the curve */
	for (uint32_t n = 0; n < 9; n++) {
		const uint32_t weight = n % 3 ? 0x80 : 0, curve = weight != 0, last = BLOCKS;

		wide = n % 3 == 2;

		shot(WH, 0x00800000, 1);
		check(ede17() == 0, 11);
		check(s[n].weight == weight && s[n].route == (weight ? GM_GRAIN : GM_STOCK) &&
		      s[n].wide == wide && !engine, 12);
		check(bands == (curve ? 21 : 0), 101);
		if (!weight) {
			check(passes == 2 && all_stock() && !waits && !reads && !mixes, 13);
			continue;
		}
		check(passes == 3 && waits == 1 && finds == 1 && reads == 1 && mixes == 42, 14);
		/* the mixes take 42 x 7 ms: let the camera in at least once, never for each pass */
		check(holds > 2 && holds < 8 && longest_hold > 100000 && longest_hold < 165000, 110);
		check(s[n].mixes.waits + s[n].curves.waits == holds && s[n].curves.us == 21 * 300 &&
		      s[n].curves.longest == 300 && s[n].mixes.wait_us == 40 * s[n].mixes.waits, 111);
		check(frees == 1 && freed == BLOCKS && !gm_st.picture && !gm_st.active, 15);
		check(byte(&pass[0], 0x9B) == 4 && pass[0].w[4] == PICTURE && pass[0].w[0] == RAW, 16);
		for (int i = 1; i < 3; i++) {
			const struct pass *p = &pass[i];

			check(p->w[0] == last && p->w[7] == JPEG && p->w[0x2C / 4] == BUDGET, 17);
			check(byte(p, 0x8E) == (i == 1 ? 3 : 1) && byte(p, 0x9B) == 21, 18);
			check(half(p, 0x8C) == 776 + i && p->w[0x34 / 4] == 0, 19);
		}
		check(CTRL[0x2C / 4] == SIZE && CTRL[0] == RAW && CTRL[4] == 0xC0DE0004, 20);
		check(s[n].develop_us == 1000 && s[n].load_us == 5000 && s[n].mix_us == 42 * 7000 + s[n].mixes.wait_us, 21);
		check(s[n].curve_us == 21 * 300 + s[n].curves.wait_us && s[n].sharp == (curve ? 0x001E0007 : 0), 102);
		/* the samples: the arithmetic of the mix, at rows the stand-in mixed */
		for (int k = 1; k < 3; k++)
			for (int b = 0; b < 32; b += 8) {
				uint32_t p = s[n].sample[k][0] >> b & 255, t = s[n].sample[k][1] >> b & 255;
				uint32_t v = p + t * weight / 256;

				check(s[n].sample[k][0] == 0x70C09010u, 22);
				check((s[n].sample[k][2] >> b & 255) == (v > 255 ? 255 : v), 23);
				check(t < 64 && (!(b & 8) || !t), 24);
				v = v > 255 ? 255 : v;
				if (curve)	/* colour bytes are the odd ones */
					check((s[n].sample[k][3] >> b & 255) ==
					      (b & 8 ? v : (uint32_t)gm_level[v] >> 2), 92);
			}
	}
	uint32_t same = 0;
	for (int i = 1; i < 42; i++)
		same += starts[i] == starts[i - 1];
	check(same < 3, 25);			/* the strip starts elsewhere in each pass */
	check(flash[0] != flash[1] || flash[1] != flash[2], 26);

	/* no room in the heap: stock, nothing freed, and the turn is used */
	to_grain();
	give = 0;
	check(ede17() == 0 && passes == 2 && all_stock() && finds == 1 && !frees && !reads, 28);
	check(s[gm_st.shots - 1].route == GM_NO_ROOM && s[gm_st.shots - 1].weight == 0x80, 29);
	give = BLOCKS;

	/* each step that can fail: the blocks go back, and the camera makes the shot */
	for (int k = 0; k < 10; k++) {
		to_turn(k < 5 ? 1 : 2);
		band_fail = k == 5 ? 1 : k == 6 ? 21 : 0;
		no_unit = k == 7;
		fail_mode = k == 0 ? 4 : 0xFF;
		fail_status = 0x2D10;
		read_status = k == 1 ? 3 : 0;
		bad_byte = k == 2;
		mix_fail = k == 3 ? 1 : k == 4 ? 42 : 0;
		cancel_word = k == 8;
		img_sem_result = k == 9 ? 0xFFFFFFFE : 0;
		check(ede17() == 0 && passes == 3 && pass[1].at == (uint32_t)CTRL &&
		      pass[2].at == (uint32_t)CTRL && frees == 1 && !engine, 112 + k);
		check(s[gm_st.shots - 1].route == GM_FAILED && !gm_st.picture && !gm_st.active, 35);
		check(s[gm_st.shots - 1].fail_step == (k == 0 ? GM_DEVELOP : k == 1 ? GM_LOAD :
						      k == 2 ? GM_CHECK : k < 5 || k > 7 ? GM_MIX : GM_CURVE), 36);
		fail_mode = 0xFF;
		read_status = bad_byte = mix_fail = band_fail = no_unit = cancel_word = img_sem_result = 0;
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
	check(ede17() == 0x2D71 && passes == 11 && mixes == 42 && frees == 1 && !gm_st.active, 41);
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
	give = BLOCKS + 4 * 0x278C00u;		/* a picture there would leave the heap */
	check(ede17() == 0 && passes == 2 && all_stock() && frees == 1 && !reads, 49);
	give = BLOCKS;

	/* full: still works, and is counted */
	give = 0;
	while (gm_st.shots < GM_SHOTS) {
		shot(WH, 0, 1);
		ede17();
	}
	give = BLOCKS;
	while (gm_st.seen % 3 != 2) {
		shot(WH, 0, 1);
		wide = gm_st.seen % 3 == 2;
		ede17();
	}
	wide = 1;
	uint32_t dropped = gm_st.dropped;
	shot(WH, 0, 1);
	check(ede17() == 0 && passes == 3 && mixes == 42 && bands == 21 && frees == 1, 50);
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
