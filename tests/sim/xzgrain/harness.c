/* plugin/xzlook/grain.c in the GDB simulator, run by tests/test_xzgrain.py with the XZ-1's addresses: the E-P2's test
   (tests/sim/filmgrain) with the XZ-1's sizes. img_exec at its real address with its real relocate span, then a stand-in
   that lists each pass; stand-ins for the heap and its semaphore, the flash read (a made-up texture) and the mix; and
   retry() as the camera's FUN_6ed3657e calls the pass until the JPEG fits. Exit status 0, or the check's number. */
#include <oly.h>

#include "../xzlook/grain.h"

#define CTRL_AT 0x6076FA58u	/* on the stills task's stack (camera test 9) */
#define CTRL ((uint32_t *)CTRL_AT)
#define CTRL8 ((uint8_t *)CTRL_AT)
#define PREVIEW ((uint32_t *)0x6076FA18u)
#define SEM_ID (*(volatile int16_t *)0x6ECF7ABCu)
#define IMG_SEM_ID (*(volatile int16_t *)0x6ECF7ABEu)
#define USED ((volatile uint8_t *)0x60874E24u)
#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define WH (2736u << 16 | 3648u)
#define BLOCK 0x3310C0u
#define HEAP (0xA8D1DD00u + 8 * BLOCK)	/* what RAW + JPEG leaves */
#define BLOCKS base		/* where the picture's room is: there, or in the raw frames */
#define FRAME(k) (0xA1121D00u + (k) * 0xF7F800u)
#define FRAME_SEM_ID (*(volatile int16_t *)0x6ECF7AD2u)
#define FRAME_USED ((volatile uint8_t *)0x60874608u)
#define FRAME_FREE (*(volatile uint8_t *)0x60874610u)
#define PICTURE (BLOCKS + 0x34DD00u)
#define STRIP BLOCKS
#define SOURCE (STRIP + 84u * 7296u)
#define CACHED(a) ((a) - 0x40000000u)
#define END (BLOCKS + 7u * BLOCK)
#define JPEG 0xA8D28100u
#define RAW 0xA1121D00u
#define BUDGET 6096384u
#define SIZE 4800000u
#define GUARD 0x6B6B6B6Bu

struct pass {
	uint32_t w[40], at;
};
static struct pass pass[24];
static uint32_t take_one, base = HEAP, fheld, fwaits, fsem_result, fmap, fpair;
static uint32_t passes, held, waits, finds, frees, give, sem_result, fail_mode, fail_status, too_big;
static uint32_t freed, other[40];
static uint32_t engine, engine_since, holds, longest_hold, img_sem_result, want, cancel_word, in_mix;
static uint32_t level = 3, asked;
static uint32_t bands, band_fail, no_unit, block[65];
static uint32_t reads, read_status, bad_byte, mixes, mix_fail, starts[38], order, flash[64], nflash;

static void check_strip(void);
unsigned int harness_exec(void *c);
void harness_block(void *b, void *c);

static void check(int ok, int n);

/* main.c: the setting. It moves on as soon as it was read: only the first read may count. */
unsigned int grain_level(const uint32_t *c)
{
	unsigned int l = level;

	check(c == CTRL || c == PREVIEW, 140);
	asked++;
	level = 1 + level % 3;
	return l;
}

static uint32_t frames(void)
{
	uint32_t map = 0, n = 0;

	for (int i = 0; i < 8; i++)
		if (FRAME_USED[i]) {
			map |= 1u << i;
			n++;
		}
	check(8 - n == FRAME_FREE, 122);
	return map;
}

static void set_frames(uint32_t map)
{
	FRAME_FREE = 8;
	for (int i = 0; i < 8; i++) {
		FRAME_USED[i] = map >> i & 1;
		FRAME_FREE -= map >> i & 1;
	}
	fmap = map;
}

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

/* FUN_6ed43328 after the hook's span: what test 83 rests on */
void stock_block(uint32_t *b, const uint32_t *c)
{
	(void)c;
	check(b[0x18 / 4] == 0x10102, 80);
	b[0xE0 / 4] = 0x6EE81166u;
}

/* the convert pass (ucMode 23) of one band: the ctrl's fields, the block by way of the hook, then the rows
   the plugin samples through the curve the block has, brightness only */
static unsigned int convert(uint32_t *c)
{
	const uint8_t *c8 = (const uint8_t *)c;
	const uint16_t *h = (const uint16_t *)c, *curve;
	uint32_t at = bands * 456 * 7296;

	check(order == 3 && !held, 81);
	check(c[0] == PICTURE + at && c[4] == BLOCKS + at, 82);
	check(c[4] >= BLOCKS && c[4] + 456 * 7296 <= c[0], 83);	/* only over rows already read */
	check(h[0x46 / 2] == 3648 && h[0x48 / 2] == 3648 && h[0x4A / 2] == 456 && !h[0x4C / 2], 84);
	check(h[0x4E / 2] == 3648 && h[0x50 / 2] == 456 && h[0x52 / 2] == 1824 && h[0x54 / 2] == 228, 85);
	check(c[0x68 / 4] == (456u << 16 | 3648) && c[0x74 / 4] == c[0x68 / 4] && !c[0x70 / 4], 86);
	check(c[0x34 / 4] == 0x20000000 && c[0x38 / 4] == (uint32_t)&cancel_word && c[0x3C / 4] == 0xC0DE000F, 87);
	check(h[0x8A / 2] == 100 && !c8[0x99] && !c8[0x9A], 88);
	TIMER -= 300;
	if (band_fail && bands + 1 == band_fail)
		return 0x2D10;
	block[0x4C / 4] = 0x001E0007;	/* the develop's sharpening is still there */
	if (!no_unit) {
		harness_block(block, c);
		check(block[0x4C / 4] == 0 && block[0xE0 / 4] == (uint32_t)gr_curve[want - 1], 89);
	}
	curve = (const uint16_t *)block[0xE0 / 4];
	bands++;
	for (uint32_t r = 0; r < 456; r += 455)
		for (uint32_t x = 0; x < 7296; x++) {
			uint8_t v = *(volatile uint8_t *)(c[0] + r * 7296 + x);

			*(volatile uint8_t *)(c[4] + r * 7296 + x) = x & 1 ? v : curve[v] >> 2;
		}
	return 0;
}

unsigned int stock_exec(uint32_t *c)
{
	const uint8_t mode = ((const uint8_t *)c)[0x9B];
	struct pass *p = &pass[passes++];

	check(!engine, 103);		/* img_exec waits for the semaphore: we would hang */
	check(!(mode == 23 && c == gr_st.sub), 104);

	check(passes <= 24, 1);
	if (c == gr_st.sub)
		check(grain_own(c), 7);
	else
		check(!grain_own(c), 8);
	check(!held && !fheld, 2);	/* never in the pools' semaphores */
	check(frames() == (c == gr_st.sub ? fmap | fpair : fmap), 123);	/* ours are marked while we use them */
	if ((uint32_t)c == (uint32_t)CTRL)
		check(!gr_st.picture, 56);	/* the blocks go back before the camera's own pass */
	for (int i = 0; i < 40; i++)
		p->w[i] = c[i];
	p->at = (uint32_t)c;
	TIMER -= 1000;		/* it counts down */
	if (mode == 4) {	/* the develop: what the checks read, a mark in the last word */
		check(!order, 60);
		order = 1;
		for (uint32_t i = 0; i < 7296 * 2736; i += 7296 - 4)
			*(volatile uint32_t *)(c[4] + i) = 0x80F08040u;
		for (uint32_t r = 455; r < 457; r++)
			for (uint32_t x = 0; x < 7296; x += 4)
				*(volatile uint32_t *)(c[4] + r * 7296 + x) = 0x70C09010u;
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

/* img_pass: only with the image semaphore held, only for our mix and curve */
unsigned int mock_img_pass(uint32_t *c)
{
	uint8_t mode = ((const uint8_t *)c)[0x9B];

	check(engine && !fheld && frames() == (fmap | fpair), 105);
	if (mode == 24) {
		in_mix++;
		return 0;
	}
	check(mode == 23 && c == gr_st.sub, 106);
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
	if (id == 18) {
		check(timeout == -1 && !engine && !held && !fheld, 124);
		fwaits++;
		if (fsem_result)
			return (int)fsem_result;
		fheld = 1;
		return 0;
	}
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
	if (id == 18) {
		check(fheld, 125);
		fheld = 0;
		return 0;
	}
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
	check(held && bytes == 7 * BLOCK, 5);
	finds++;
	return give;
}

void mock_heap_free(unsigned int a)
{
	check(!held, 6);
	frees++;
	freed = a;
}

static uint8_t texel(uint32_t at)
{
	return (at * 2654435761u) >> 26;
}

unsigned int mock_flash_read(uint32_t to, uint32_t from, uint32_t bytes, uint32_t mode)
{
	check(!held && !engine && order == 1, 61);		/* after the develop, before the mix */
	order = 2;
	reads++;
	if (take_one) {
		take_one = 0;
		set_frames(frames() | 0x20);
		fmap = 0x21;
	}
	check(mode == 0x101 && !(bytes % 512) && !((from - 0x432E0400u) % 512), 62);
	check(from >= 0x432E0400u && from + bytes <= 0x432E0400u + 0x240000u, 63);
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

unsigned int mock_img_mix(const struct gr_mix *m)
{
	static uint32_t c[40];
	uint32_t i = mixes % 38, was = in_mix;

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
	check(m->in1 == PICTURE + i * 72 * 7296 && m->out == m->in1, 66);
	check(m->in2 >= STRIP && m->in2 + 72 * 7296 <= SOURCE && !((m->in2 - STRIP) % 256), 67);
	check(m->w == 3648 && m->w2 == 3648 && m->h == 72 && m->h2 == 72 && !m->flags, 68);
	check(m->weight1 == 0x100 && m->code == 0x10 && m->kind == 0 && m->cancel == (uint32_t)&cancel_word, 69);
	check(want && m->weight2 == 0x10u << want, 70);
	starts[i] = m->in2 - STRIP;
	if (i == 37) {
		static uint32_t once;

		order = 3;
		if (!once++)
			check_strip();
	}
	/* the rows the plugin samples: first, last, and both sides of a seam */
	for (uint32_t r = 0; r < 72; r += 71)
		for (uint32_t x = 0; x < 7296; x++) {
			volatile uint8_t *p = (volatile uint8_t *)(m->in1 + r * 7296 + x);
			uint32_t v = *p + *(volatile uint8_t *)(m->in2 + r * 7296 + x) * m->weight2 / 256;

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
	passes = waits = finds = frees = freed = asked = 0;
	reads = mixes = order = bands = holds = fwaits = 0;
}

static unsigned int retry(void)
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

/* the next still, at this setting of the row */
static void next(uint32_t l)
{
	want = level = l;
	shot(WH, 0x00800000, 1);
}

static void check_strip(void)
{
	const volatile uint8_t *t = (const volatile uint8_t *)STRIP;
	uint32_t differ = 0;

	for (uint32_t r = 0; r < 84; r++) {
		const volatile uint8_t *row = t + r * 7296;
		uint32_t found = 0;

		/* the row is a run of the source: find it by its first bytes, then compare a spread */
		for (uint32_t s = 0; s + 3648 <= 471 * 512 && !found; s += 4) {
			if (texel(s) != row[0] || texel(s + 1) != row[2] || texel(s + 2) != row[4] ||
			    texel(s + 3) != row[6] || texel(s + 5) != row[10])
				continue;
			found = 1;
			for (uint32_t x = 0; x < 3648 && found; x += 61)
				found = texel(s + x) == row[2 * x];
			if (found && texel(s + 3647) != row[7294])
				found = 0;
		}
		check(found, 71);
		for (uint32_t x = 1; x < 7296; x += 2)
			if (row[x])
				check(0, 72);		/* colour is not touched */
		differ += r && row[0] != row[0 - 7296];
	}
	check(differ > 50, 73);
}

void plugin_main(uint32_t load_base, uint32_t image_size);	/* the runtime links it; never called */
void plugin_main(uint32_t load_base, uint32_t image_size)
{
	(void)load_base;
	(void)image_size;
}

/* the other classes in the raw frames' memory, at rest */
static const struct { uint32_t at; uint8_t all; } names[] = {
	{ 0x60874825, 0x43 }, { 0x60874A07, 1 }, { 0x60874A25, 3 }, { 0x60874A55, 3 }, { 0x60874A6D, 3 },
	{ 0x60874AAC, 4 }, { 0x60874B15, 3 },
};

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;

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
	FRAME_SEM_ID = 18;
	for (unsigned int i = 0; i < 7; i++)
		*(volatile uint8_t *)names[i].at = names[i].all;
	set_frames(0);
	give = BLOCKS;
	fail_mode = 0xFF;
	for (uint32_t i = 0; i < 64; i += 4)
		*(volatile uint32_t *)(END + i) = GUARD;

	check(grain_quiet(), 9);		/* nothing made yet */

	/* another task's passes go straight through, whatever their mode, and are not ours */
	for (int m = 0; m < 28; m++) {
		((uint8_t *)other)[0x9B] = m;
		if (m == 0 || m == 1 || m == 4)
			continue;
		passes = 0;
		harness_exec(other);
		check(passes == 1 && pass[0].at == (uint32_t)other && !gr_st.any && !asked, 10);
		check(!grain_own(other), 11);
	}

	/* another convert pass keeps the camera's curve and sharpening */
	((uint8_t *)other)[0x9B] = 23;
	block[0x4C / 4] = 0x001E0007;
	harness_block(block, other);
	check(block[0xE0 / 4] == 0x6EE81166u && block[0x4C / 4] == 0x001E0007 && !gr_st.bands, 57);

	/* the curves: each rises, white stays white, and takes off a mean of 25.8 x weight / 256 */
	for (int l = 1; l <= 3; l++) {
		const uint16_t *c = gr_curve[l - 1];
		int32_t mean = 129 * gr_weight[l];	/* x 1280 */

		for (int i = 1; i < 256; i++)
			check(c[i] >= c[i - 1], 58);
		for (int i = 20; i < 190; i++) {
			int32_t off = (i * 1280 - mean) * 1023 / 255 - c[i] * 1280;

			check(off < 700 && off > -700, 59);
		}
		check(c[0] == 0 && c[255] == 1023, 59);
		/* 220 with the mean grain on it: lifted by a third of that mean at most */
		check(c[220 + mean / 1280] * 255 * 3 < (220 * 3 + mean / 1280) * 1023, 60);
	}
	check(gr_weight[1] == 0x20 && gr_weight[2] == 0x40 && gr_weight[3] == 0x80 && !gr_weight[0], 59);

	/* the row's four settings, three times round */
	for (uint32_t n = 0; n < 12; n++) {
		next(n % 4);
		check(retry() == 0 && !engine && asked == 1 && gr_st.level == want, 12);
		check(!grain_quiet() && !gr_st.active && !gr_st.picture && !gr_st.held, 15);
		if (!want) {
			check(passes == 2 && all_stock() && !waits && !reads && !mixes && !bands, 13);
			check(gr_st.route == GR_OFF, 13);
			continue;
		}
		check(gr_st.route == GR_GRAIN && bands == 6, 101);
		check(passes == 3 && waits == 1 && finds == 1 && reads == 1 && mixes == 38, 14);
		/* the mixes take 38 x 7 ms: let the camera in at least once, never for each pass */
		check(holds > 2 && holds < 8 && longest_hold > 100000 && longest_hold < 165000, 110);
		check(frees == 1 && freed == BLOCKS, 16);
		check(byte(&pass[0], 0x9B) == 4 && pass[0].w[4] == PICTURE && pass[0].w[0] == RAW, 17);
		for (int i = 1; i < 3; i++) {
			const struct pass *p = &pass[i];

			check(p->w[0] == BLOCKS && p->w[7] == JPEG && p->w[0x2C / 4] == BUDGET, 18);
			check(byte(p, 0x8E) == (i == 1 ? 3 : 1) && byte(p, 0x9B) == 21, 18);
			check(half(p, 0x8C) == 776 + i && p->w[0x34 / 4] == 0, 19);
		}
		check(CTRL[0x2C / 4] == SIZE && CTRL[0] == RAW && CTRL[4] == 0xC0DE0004, 20);
		check(gr_st.us[GR_DEVELOP] == 1000 && gr_st.us[GR_LOAD] == 5000 &&
		      gr_st.us[GR_CURVE] < 6 * 300 + 200, 21);
	}
	uint32_t same = 0;
	for (int i = 1; i < 38; i++)
		same += starts[i] == starts[i - 1];
	check(same < 3, 25);			/* the strip starts elsewhere in each pass */
	check(flash[0] != flash[1] || flash[1] != flash[2], 26);
	/* the same state at another time gives another grain */
	uint32_t from[2];
	for (int i = 0; i < 2; i++) {
		gr_st.random = 0;
		next(3);
		TIMER -= 12345;
		retry();
		from[i] = flash[(nflash - 1) % 64];
	}
	check(from[0] != from[1], 27);

	/* no room in the heap: stock, nothing freed */
	next(3);
	give = 0;
	check(retry() == 0 && passes == 2 && all_stock() && finds == 1 && !frees && !reads, 28);
	check(gr_st.route == GR_NO_ROOM, 29);
	give = BLOCKS;

	/* no room in the heap (RAW + JPEG taken fast): two of the first four raw frames, side by side, given back whatever
	   happens */
	static const struct { uint8_t map, own, pair; } room[] = {
		{ 0x01, 0, 0x06 }, { 0x04, 2, 0x03 }, { 0x02, 1, 0x0C }, { 0x03, 1, 0x0C }, { 0x80, 7, 0x03 }, { 0x90, 4, 0x03 },
		{ 0x43, 6, 0x0C },
		{ 0x05, 2, 0 },		/* no two side by side but in the last four, the art filters' */
		{ 0x0F, 1, 0 }, { 0xF0, 5, 0 },	/* too few free */
		{ 0x02, 0, 0 },		/* this still's raw is not marked: some other class's memory */
	};
	give = 0;
	for (uint32_t n = 0; n < sizeof(room) / sizeof(room[0]); n++) {
		next(1 + n % 3);
		CTRL[0] = FRAME(room[n].own);
		set_frames(room[n].map);
		fpair = room[n].pair;
		base = !fpair ? HEAP : FRAME(__builtin_ctz(fpair));
		check(retry() == 0 && finds == 1 && !frees && !fheld && !gr_st.frame, 126);
		check(frames() == fmap && !gr_st.picture && !gr_st.active, 127);
		if (!fpair) {
			check(passes == 2 && all_stock() && !reads && gr_st.route == GR_NO_ROOM && fwaits == 1, 128);
			continue;
		}
		check(passes == 3 && mixes == 38 && bands == 6 && gr_st.route == GR_GRAIN && fwaits == 2, 129);
		check(pass[0].w[0] == FRAME(room[n].own) && pass[0].w[4] == PICTURE && pass[1].w[0] == BLOCKS, 130);
		check(END <= FRAME(__builtin_ctz(fpair) + 2), 131);
	}
	/* room, but for one thing: another name of the memory in use; the raw elsewhere (RAW Data Edit); no semaphore */
	fpair = 0;
	set_frames(1);
	for (int k = 0; k < 11; k++) {
		next(3);
		if (k < 7)
			*(volatile uint8_t *)names[k].at = names[k].all - 1;
		else if (k < 10)
			CTRL[0] = k == 7 ? RAW + 0x400 : k == 8 ? FRAME(8) : RAW - 0x600000;
		fsem_result = k == 10 ? 0xFFFFFFFE : 0;
		check(retry() == 0 && passes == 2 && all_stock() && !reads && gr_st.route == GR_NO_ROOM, 132);
		check(frames() == 1 && !fheld, 133);
		if (k < 7)
			*(volatile uint8_t *)names[k].at = names[k].all;
		fsem_result = 0;
	}
	/* each failure, and the encoder's: the frames go back before the camera's own pass */
	base = FRAME(1);
	for (int k = 0; k < 10; k++) {
		next(3);
		fpair = 6;
		band_fail = k == 5 ? 1 : k == 6 ? 6 : 0;
		no_unit = k == 7;
		fail_mode = k == 0 ? 4 : k == 9 ? 21 : 0xFF;
		fail_status = 0x2D10;
		read_status = k == 1 ? 3 : 0;
		bad_byte = k == 2;
		mix_fail = k == 3 ? 1 : k == 4 ? 38 : 0;
		cancel_word = k == 8;
		check(retry() == (k == 9 ? 0x2D10 : 0) && !frees && !engine && !fheld, 134);
		check(frames() == 1 && !gr_st.picture && !gr_st.frame && !gr_st.active, 135);
		check(gr_st.route == (k == 9 ? GR_GRAIN : GR_FAILED), 136);
		fail_mode = 0xFF;
		read_status = bad_byte = mix_fail = band_fail = no_unit = cancel_word = 0;
	}
	/* a frame the shutter takes meanwhile stays taken */
	next(3);
	take_one = 1;
	check(retry() == 0 && frames() == 0x21 && gr_st.route == GR_GRAIN, 137);
	fpair = 0;
	base = HEAP;
	give = BLOCKS;
	set_frames(1);
	next(3);
	check(retry() == 0 && frees == 1 && !fwaits && gr_st.route == GR_GRAIN, 138);	/* the heap comes first */
	set_frames(0);

	/* each step that can fail: the blocks go back, and the camera makes the shot */
	for (int k = 0; k < 10; k++) {
		next(1 + k % 3);
		band_fail = k == 5 ? 1 : k == 6 ? 6 : 0;
		no_unit = k == 7;
		fail_mode = k == 0 ? 4 : 0xFF;
		fail_status = 0x2D10;
		read_status = k == 1 ? 3 : 0;
		bad_byte = k == 2;
		mix_fail = k == 3 ? 1 : k == 4 ? 38 : 0;
		cancel_word = k == 8;
		img_sem_result = k == 9 ? 0xFFFFFFFE : 0;
		check(retry() == 0 && passes == 3 && pass[1].at == (uint32_t)CTRL &&
		      pass[2].at == (uint32_t)CTRL && frees == 1 && !engine, 112 + k);
		check(byte(&pass[1], 0x9B) == 1 && byte(&pass[2], 0x9B) == 0, 34);
		check(gr_st.route == GR_FAILED && !gr_st.picture && !gr_st.active && !gr_st.held, 35);
		fail_mode = 0xFF;
		read_status = bad_byte = mix_fail = band_fail = no_unit = cancel_word = img_sem_result = 0;
	}

	/* the encode is cancelled: freed, and the status reaches the camera */
	next(3);
	fail_mode = 21;
	check(retry() == 0x2D10 && passes == 2 && frees == 1 && !gr_st.active, 40);
	fail_mode = 0xFF;

	/* never small enough: ten calls, one develop and one mix, then freed */
	next(3);
	too_big = 100;
	check(retry() == 0x2D71 && passes == 11 && mixes == 38 && frees == 1 && !gr_st.active, 41);
	check(gr_st.calls == 10 && asked == 1, 42);
	too_big = 0;

	/* other sizes, art filters, ISO above 800: stock, and the setting is not asked */
	next(3);
	shot(1440u << 16 | 1920u, 0x00800000, 1);
	gr_st.route = 0x55;
	check(retry() == 0 && passes == 2 && all_stock() && !waits && !asked && gr_st.route == 0x55, 43);
	check(!grain_quiet() && !gr_st.active, 43);

	/* RAW + JPEG: the preview in modes 1 and 0 from its own place, stock, then the JPEG with its grain; a still that
	   never got its last call does not spoil the next one */
	next(2);
	for (int k = 0; k < 2; k++) {
		for (int i = 0; i < 40; i++)
			other[i] = CTRL[i];
		other[0x68 / 4] = other[0x74 / 4] = 2400u << 16 | 3200u;
		((uint8_t *)other)[0x9B] = 1 - k;
		((uint8_t *)other)[0x8E] = k ? 1 : 3;
		check(harness_exec(other) == (k ? 0 : 0x2D70) && !asked && !gr_st.active, 61);
	}
	passes = 0;
	check(harness_exec(CTRL) == 0x2D70 && gr_st.active && gr_st.picture && asked == 1, 62);
	next(3);
	for (int i = 0; i < 40; i++)
		PREVIEW[i] = CTRL[i];		/* the next one, from another place on the stack */
	check(harness_exec(PREVIEW) == 0x2D70 && frees == 1 && gr_st.level == 3 && gr_st.route == GR_GRAIN, 63);
	((uint8_t *)PREVIEW)[0x9B] = 0;
	((uint8_t *)PREVIEW)[0x8E] = 1;
	PREVIEW[0x2C / 4] = BUDGET;
	check(harness_exec(PREVIEW) == 0 && frees == 2 && !gr_st.active && !gr_st.picture, 64);
	next(3);
	shot(WH, 0x20800000, 1);
	check(retry() == 0 && passes == 2 && all_stock() && !waits && !asked && gr_st.route == GR_OTHER, 44);
	next(3);
	shot(WH, 0x80800000, 1);
	check(retry() == 0 && passes == 2 && all_stock() && !waits && !asked && gr_st.route == GR_OTHER, 45);

	/* a burst's frame starts in mode 0: one encode */
	next(3);
	CTRL8[0x9B] = 0;
	CTRL8[0x8E] = 1;
	check(retry() == 0 && passes == 2 && byte(&pass[1], 0x8E) == 1 && frees == 1, 47);

	/* no semaphore: not asked; a wrong address: given back, not used */
	next(3);
	sem_result = 0xFFFFFFFE;
	check(retry() == 0 && passes == 2 && all_stock() && !finds, 48);
	sem_result = 0;
	next(3);
	give = BLOCKS + 2 * BLOCK;		/* a picture there would leave the heap */
	check(retry() == 0 && passes == 2 && all_stock() && frees == 1 && !reads, 49);
	give = BLOCKS;

	for (uint32_t i = 0; i < 64; i += 4)
		check(*(volatile uint32_t *)(END + i) == GUARD, 52);	/* nothing past the 7 blocks */
	/* the log waits 30 s after a still, and longer while the camera still has pictures to write */
	check(!grain_quiet(), 53);
	TIMER -= 29000000;
	check(!grain_quiet(), 53);
	TIMER -= 2000000;
	check(grain_quiet(), 54);
	USED[0] = 1;
	check(!grain_quiet(), 55);
	TIMER -= 30000000;
	check(grain_quiet(), 55);
	USED[0] = 0;
	check(0, 0);	/* all passed: exit status 0 */
}
