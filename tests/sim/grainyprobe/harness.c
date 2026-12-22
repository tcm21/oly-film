/* plugin/grainyprobe in the GDB simulator, run by tests/test_grainyprobe.py: img_exec at its real
   address with its real relocate span, then a stand-in that takes some time and, for a mix, adds
   the two pictures. A Grainy Film shot's passes are run among live view's. Exit status 0, or the
   check's number. */
#include <oly.h>

#include "grainyprobe.h"

#define PICTURE 0xA1E2D260u	/* the camera's buffers */
#define TEXTURE 0xA3604A60u
#define MIXED 0xA8000000u
#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define FULL (3024u << 16 | 4032u)
#define FULL_MIX (3024u << 16 | 8064u)

static uint8_t ctrl[0xA0] __attribute__((aligned(4))), param[0x70] __attribute__((aligned(4)));
static uint32_t runs, takes, image_param;
static const uint32_t rubbish[] = { 0, 0x5EED0A01, 0x9B600000, 0x6FFFFFFC, 0x12345678 };
static uint16_t status;

unsigned int harness_exec(void *c);

static void wr32(uint32_t a, uint32_t v)
{
	*(volatile uint32_t *)a = v;
}

static uint32_t at(unsigned int i)
{
	return (100 + i * 187) * 8064 + ((200 + i * 480) & ~3u);
}

unsigned int stock_exec(const uint8_t *c)
{
	const uint32_t *w = (const uint32_t *)c;

	runs++;
	TIMER -= takes;		/* it counts down */
	for (unsigned int i = 0; i < 16; i++) {
		if (c[0x9B] == 24 && w[0] == PICTURE)
			wr32(w[4] + at(i), oly_rd32(w[0] + at(i)) + oly_rd32(w[0] + w[2] + at(i)));
		else if (w[0] == MIXED)
			wr32(w[4] + at(i), oly_rd32(MIXED + at(i)) ^ 0xFFu);
	}
	return status;
}

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void run(uint8_t mode, uint32_t in, uint32_t in_wh, uint32_t out, uint32_t out_wh, int n)
{
	uint32_t *w = (uint32_t *)ctrl, before = runs;

	w[0] = in;
	w[2] = mode == 24 ? TEXTURE - PICTURE : 0;
	w[4] = out;
	w[0x3C / 4] = image_param;
	w[0x48 / 4] = in_wh;
	w[0x68 / 4] = out_wh;
	ctrl[0x9B] = mode;
	check(harness_exec(ctrl) == status && runs == before + 1, n);
}

void harness_main(void)
{
	volatile uint8_t *entry = (volatile uint8_t *)oly_hook_img_exec.entry;
	uint32_t rel = oly_hook_img_exec.stub - oly_hook_img_exec.entry;
	const struct gp_pass *p = gp_st.pass;

	entry[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		entry[1 + i] = rel >> (8 * i);
	image_param = (uint32_t)param;
	param[0x5B] = 0x4A;
	*(uint32_t *)(param + 0x54) = 0x01000100;
	for (unsigned int i = 0; i < 16; i++) {
		wr32(PICTURE + at(i), 0x80408040u + i);
		wr32(TEXTURE + at(i), 0x00100010u);
	}
	TIMER = 0x100;		/* wraps during the run */
	takes = 1000;

	/* live view, art filter modes too, before any shot: counted, not kept */
	for (int i = 0; i < 20; i++) {
		run(8, 0xAC000000, 1280, 0xAC100000, 640, 1);
		run(23, 0xAC000000, 640, 0xAC100000, 640, 2);
	}
	check(gp_st.passes == 0 && gp_st.count[8] == 20 && gp_st.count[23] == 20, 3);

	/* the live view border fill on entering ART (FUN_6f562be0): 1920 wide, and like six other
	   callers it leaves its own stack's rubbish where IMG_PARAM goes (camera test 79: froze) */
	for (unsigned int i = 0; i < sizeof(rubbish) / sizeof(rubbish[0]); i++) {
		image_param = rubbish[i];
		run(23, 0xAC000000, 16u << 16 | 16, 0xAC100000, 1080u << 16 | 1920, 26);
		run(26, 0xAC000000, 16u << 16 | 16, 0xAC100000, 1080u << 16 | 1920, 27);
		run(4, 0xAC000000, 16u << 16 | 16, 0xAC100000, 1080u << 16 | 1920, 28);
	}
	image_param = (uint32_t)param;
	check(gp_st.passes == 3 * sizeof(rubbish) / sizeof(rubbish[0]) && p[0].code == 0, 29);
	gp_report();

	/* the shot */
	run(4, 0xAF000000, 3084u << 16 | 4092, PICTURE, FULL, 4);
	TIMER -= 500;
	takes = 2000;
	run(24, PICTURE, FULL_MIX, MIXED, FULL_MIX, 5);
	run(23, MIXED, FULL, PICTURE, FULL, 6);
	check(gp_st.passes == 3 && gp_st.busy == 0, 7);
	check(p[0].mode == 4 && p[0].us == 1000 && p[0].gap == 0 && p[0].code == 0x4A, 8);
	check(p[1].mode == 24 && p[1].us == 2000 && p[1].gap == 500, 9);
	check(p[1].second == TEXTURE - PICTURE && p[1].weights == 0x01000100 && p[1].out == MIXED, 10);
	check(gp_st.mixes == 1 && gp_st.mix[0].have_final, 11);
	for (unsigned int i = 0; i < 16; i++) {
		const struct gp_mix *m = gp_st.mix;

		check(m->picture[i] == 0x80408040u + i && m->texture[i] == 0x00100010u, 12);
		check(m->mixed[i] == 0x80508050u + i && m->final[i] == (m->mixed[i] ^ 0xFFu), 13);
	}

	/* live view goes on: a few small passes are kept, and they do not count as the shot's */
	uint32_t big = gp_st.last_big;
	for (int i = 0; i < 40; i++)
		run(23, 0xAC000000, 640, 0xAC100000, 640, 14);
	check(gp_st.passes == 3 + GP_SMALL && gp_st.last_big == big, 15);

	/* a failed mix is listed with its status, and its pixels are not taken */
	status = 0x2D70;
	run(24, PICTURE, FULL_MIX, MIXED, FULL_MIX, 16);
	check(p[3 + GP_SMALL].status == 0x2D70 && gp_st.mixes == 1, 17);
	status = 0;

	/* pictures outside DRAM are not read */
	run(24, 0xAF800000, FULL_MIX, MIXED, FULL_MIX, 18);
	check(gp_st.mixes == 1, 19);

	/* full: further passes still run, and are counted */
	while (gp_st.passes < GP_PASSES)
		run(1, 0xAF000000, 4092, PICTURE, FULL, 20);
	run(1, 0xAF000000, 4092, PICTURE, FULL, 21);
	check(gp_st.dropped == 1, 22);

	gp_report();
	check(gp_st.passes == 0 && gp_st.dropped == 0 && gp_st.mixes == 0 && !gp_st.mix[0].out, 23);
	run(23, 0xAC000000, 640, 0xAC100000, 640, 24);
	check(gp_st.passes == 0, 25);	/* live view alone starts no list */
	check(0, 0);	/* all passed: exit status 0 */
}
