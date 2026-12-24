/* plugin/xzlook/menu.c in the GDB simulator, in the camera's own menu code (entry.S, tests/test_xzmenu.py): the page is
   filled, a pop-up opened, the cursor moved, the old value brought back, and both are drawn, by the firmware's functions. Exit
   status 0, or the check's number. */
#include <oly.h>

#include "menu.h"

#define LOOKS 26u
#define PORTRA 1u
#define TEAL 19u
#define ORTHO 25u
#define FIRST_DEAD 0x6F434964u
#define OBJECT_TABLE 0x6F43866Cu

typedef unsigned int fwcall(const uint32_t *r);
fwcall call_find, call_page, call_open, call_keep, call_restore, call_step, call_move, call_rows, call_values, call_label;
void stub_load(void), stub_store(void), stub_string(void), object_get(void), object_one(void), object_may(void);

static unsigned int looks[MENU_MODES] = { TEAL, 0, PORTRA, ORTHO }, grains[MENU_MODES] = { 3, 3, 3, 3 };
static const int32_t slots[MENU_SLOTS] = { 1, 2, 3, 7, 5, 8, 12, 13, 19, 22, 24 };
static const uint8_t own[MENU_MODES] = { TEAL, 0, PORTRA, ORTHO };
static const char *const names[LOOKS] = {
	"Off", "Portra", "Reggie", "Gold", "L4", "Kodachrome", "L6", "Ektar", "Velvia", "L9", "L10", "L11", "Classic", "Cinestill",
	"L14", "L15", "L16", "L17", "L18", "Teal", "L20", "L21", "TriX", "L23", "Acros", "Ortho",
};
static uint8_t store[0x40][0x100];
static bool refuse;		/* a hook that does not go in */

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

unsigned int menu_look(unsigned int m) { return looks[m]; }
void menu_look_set(unsigned int m, unsigned int v) { looks[m] = v; }
unsigned int menu_grain(unsigned int m) { return grains[m]; }
void menu_grain_set(unsigned int m, unsigned int v) { grains[m] = v; }
const char *menu_label(unsigned int look) { return names[look]; }

void store_load(uint8_t *to, unsigned int id, unsigned int size)
{
	check((id & 0xFFFF) < 0x40 && size <= 0x100, 1);
	memcpy(to, store[id & 0xFFFF], size);
}

void store_store(const uint8_t *from, unsigned int id, unsigned int size)
{
	check((id & 0xFFFF) < 0x40 && size <= 0x100, 2);
	memcpy(store[id & 0xFFFF], from, size);
}

static void jump(uint32_t at, uint32_t to)
{
	volatile uint8_t *p = (volatile uint8_t *)at;

	p[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		p[1 + i] = (to - at) >> (8 * i);
}

int __wrap_oly_hook_install(struct oly_hook *h)
{
	const volatile uint8_t *at = (const volatile uint8_t *)h->entry;

	if (refuse)
		return OLY_HOOK_EBYTES;
	for (int i = 0; i < h->length; i++)
		check(at[i] == h->original[i], 3);
	jump(h->entry, h->stub);
	return 0;
}

/* returns 0 to a CALL with these registers and this frame */
static void nothing(uint32_t at, uint8_t regs, uint8_t frame)
{
	volatile uint8_t *p = (volatile uint8_t *)at;

	p[0] = 0x00;		/* clr d0 */
	p[1] = 0xDF;
	p[2] = regs;
	p[3] = frame;
}

static uint32_t menu[16], menu_table[16], object[4];

static unsigned int run(fwcall *f, uint32_t a0, uint32_t a1, uint32_t d0, uint32_t d1)
{
	uint32_t r[7] = { a0, a1, d0, d1 };

	return f(r);
}

static uint32_t *item(unsigned int id)
{
	unsigned int i = run(call_find, 0, 0, id, 0);

	return i == 0x7FFF ? 0 : (uint32_t *)(MN_ITEMS + 40 * i);
}

static bool same(const uint16_t *s, const char *want)
{
	while (*want && *s == (uint8_t)*want)
		s++, want++;
	return !*want && !*s;
}

/* What the label shows, ours or the camera's by its number */
static uint8_t label[64][0xB0] __attribute__((aligned(4)));

static bool shows(unsigned int l, const char *want)
{
	const uint16_t *s = *(const uint16_t **)(label[l] + 0x9C);

	return s && same(s, want);
}

static bool shows_text(unsigned int l, unsigned int text)
{
	return !*(uint32_t *)(label[l] + 0x9C) && *(uint16_t *)(label[l] + 0x82) == text;
}

/* The page as FUN_6f13058b fills it, for the drawing: ids, values, how many */
static const uint16_t *page(unsigned int id)
{
	*(uint16_t *)store[0x22] = (uint16_t)id;
	store[0x22][4] = 0;
	memset(store[0x24], 0xEE, sizeof(store[0x24]));
	run(call_page, (uint32_t)menu, 0, 0, 0);
	return (const uint16_t *)store[0x24];
}

#define POP_COUNT (*(volatile uint8_t *)0x6062B170)
#define POP_CURSOR (*(volatile uint8_t *)0x6062B178)
#define POP_IDS ((volatile uint16_t *)0x6062B17A)
#define POP_GREY ((volatile uint16_t *)0x6062B198)

static void open(unsigned int id)
{
	*(volatile uint16_t *)0x6062B164 = (uint16_t)id;
	for (int i = 0; i < 15; i++)
		POP_IDS[i] = 0;
	*(volatile uint16_t *)0x6062B1B6 = 0;
	run(call_keep, 0, 0, id, 0);		/* as the OK key: the value now, for MENU */
	check(run(call_open, (uint32_t)menu, 0, 0xFF, 0) == 1, 20);
}

static void step(bool down)
{
	unsigned int was = POP_CURSOR;

	POP_CURSOR = (uint8_t)(down ? was + 1 : was - 1);	/* FUN_6f12fece */
	run(call_step, (uint32_t)menu, 0, down, was);
}

/* the cursor of a page, moved by the camera's code */
#define PAGE_CURSOR (store[0x22][4])
#define PAGE_GREY(row) (store[0x24][0xA1 + (row)])

static unsigned int move(unsigned int from, bool down)
{
	PAGE_CURSOR = (uint8_t)from;
	run(call_move, (uint32_t)menu, 0, down, 0);
	return PAGE_CURSOR;
}

static uint8_t dialog[0x900] __attribute__((aligned(4)));

/* The page drawn by FUN_6f0eef8c, its places from the layout table as FUN_6f0eec98 copies them */
static void draw(unsigned int id, const uint16_t *p, unsigned int n)
{
	const volatile uint16_t *at = (const volatile uint16_t *)MN_LAYOUT;
	uint32_t d = (uint32_t)dialog, r[7] = { d, d + 0x53E, n, d + 0x566, d + 0x61A, d + 0x58E, d + 0x5AC };

	while (at[0] != id)
		at += 9;
	memset(label, 0, sizeof(label));
	for (int i = 0; i < 8; i++) {
		((uint16_t *)(dialog + 0x61A))[i] = at[1 + i];
		((uint16_t *)(dialog + 0x53E))[i] = p[i];
		((uint16_t *)(dialog + 0x566))[i] = p[15 + i];
		((uint32_t *)(dialog + 0x6E0))[i] = (uint32_t)label[i];
		((uint32_t *)(dialog + 0x700))[i] = (uint32_t)label[8 + i];
		((uint32_t *)(dialog + 0x720))[i] = (uint32_t)label[16 + i];
	}
	call_rows(r);
}

void plugin_main(uint32_t base, uint32_t size)
{
	(void)base, (void)size;
}

static uint32_t copy[16];

static bool untouched(void)
{
	return *(volatile uint32_t *)0x6F4336E0 == 0x6F431D14 && *(volatile uint32_t *)FIRST_DEAD == 0x61 &&
	       *(volatile uint32_t *)MN_MAY_SLOT == MN_MAY &&
	       *(volatile uint32_t *)0x6F434A2C == 0x23;
}

void harness_main(void)
{
	static const uint16_t contrast[MENU_MODES] = { 0x2F, 0x33, 0x37, 0x3B };
	static const uint8_t frames[][2] = { { 0, 4 }, { 0x20, 8 }, { 0, 0 }, { 0, 4 }, { 0x30, 0xC } };
	static const uint32_t labels[] = { 0x6F0B7BCF, 0x6F0CC78E, 0x6F0CC7A4, 0x6F0AE25D, 0x6F0A7B23 };

	jump(0x6F0A7D8C, (uint32_t)stub_load);
	jump(0x6F0A7DA4, (uint32_t)stub_store);
	jump(0x6F0CC5E4, (uint32_t)stub_string);
	for (int i = 0; i < 5; i++)
		nothing(labels[i], frames[i][0], frames[i][1]);
	nothing(0x6F141875, 0xA0, 0x20);	/* the key's sound */
	nothing(0x6F1261DF, 0x30, 8);		/* debug text */
	nothing(0x6F0DA000, 0xF0, 0x20);	/* moves a label */
	nothing(0x6F0ED26A, 0xF0, 0x10);	/* draws a number, as Contrast's +1 */
	nothing(0x6F127410, 0xF0, 0x4C);	/* tells the drawing that the page is left */
	object[0] = OBJECT_TABLE;
	jump(MN_MAY, (uint32_t)object_may);
	menu[0] = (uint32_t)menu_table;
	for (unsigned int i = 0; i < 12; i++)
		if (OBJECT_TABLE + 4 * i != MN_MAY_SLOT)
			*(volatile uint32_t *)(OBJECT_TABLE + 4 * i) = (uint32_t)(i == 2 ? object_get : object_one);
	for (int i = 0; i < 16; i++)
		menu_table[i] = (uint32_t)object_one;
	*(volatile uint32_t *)0x6062C1A0 = (uint32_t)object;
	*(volatile uint32_t *)0x60629CBC = (uint32_t)menu;

	/* the camera's page as it is: four rows, and drawn at places 3 to 6 */
	const uint16_t *p = page(0x2A);
	check(p[0] == 0x2F && p[3] == 0x32 && store[0x24][0xA0] == 4, 5);
	draw(0x2A, p, 4);
	check(shows_text(2, 0x66) && shows_text(5, 0x94) && shows_text(6, 0), 6);
	check(!item(MN_ID_LOOK), 7);
	check(PAGE_GREY(2) && !PAGE_GREY(0) && !PAGE_GREY(1) && !PAGE_GREY(3), 4);	/* object_may's one */

	/* a table that is not as expected, or a hook that does not go in: nothing changes */
	*(volatile uint32_t *)0x6F431D18 = 0xDF;
	check(menu_start(slots, own, LOOKS) == MENU_ETABLE && untouched(), 8);
	*(volatile uint32_t *)0x6F431D18 = 0xDE;
	*(volatile uint32_t *)MN_MAY_SLOT = 4;
	check(menu_start(slots, own, LOOKS) == MENU_ETABLE, 14);
	*(volatile uint32_t *)MN_MAY_SLOT = MN_MAY;
	refuse = true;
	check(menu_start(slots, own, LOOKS) == OLY_HOOK_EBYTES && untouched(), 9);
	refuse = false;
	memcpy(copy, (const void *)0x6F43498C, 40);
	check(!menu_start(slots, own, LOOKS), 10);
	check(!memcmp(copy, (const void *)0x6F43498C, 40) && *(uint32_t *)0x6F434A54 == 0, 11);	/* the items behind the names */

	/* the camera's own items and names are found as before */
	check(item(0x18) == (uint32_t *)0x6F432FEC && item(0x61) == (uint32_t *)0x6F4332E4 && item(0x23) == (uint32_t *)0x6F433514, 12);
	check(!item(0x1304) && !item(0x130F) && !item(0x1314) && !item(0x7FF) && !item(0x1321), 13);

	for (unsigned int m = 0; m < MENU_MODES; m++) {
		const uint32_t *a = item(MN_ID_LOOK + m), *b = item(0xABCD0000 + MN_ID_GRAIN + m);

		check(a && a[0] == MN_ID_LOOK + m && a[2] == 5 && b && b[0] == MN_ID_GRAIN + m, 30 + m);
		p = page(0x2A + m);
		check(store[0x24][0xA0] == 6 && p[0] == contrast[m] && p[3] == contrast[m] + 3 && p[4] == MN_ID_LOOK + m &&
		      p[5] == MN_ID_GRAIN + m, 34 + m);
		check(p[19] == (looks[m] ? MN_ID_LOOKS + looks[m] : MN_ID_OFF) && p[20] == MN_ID_LEVELS + 3, 38 + m);
		check(!PAGE_GREY(4) && PAGE_GREY(5) == !looks[m], 42 + m);	/* Grain is grey without a look */
		check(!PAGE_GREY(0) && !PAGE_GREY(1) && PAGE_GREY(2) == !m && !PAGE_GREY(3), 81 + m);	/* the others as before */
		check(move(3, true) == 4 && move(4, true) == (looks[m] ? 5 : 0) && move(0, false) == (looks[m] ? 5 : 4), 85 + m);
		draw(0x2A + m, p, 6);
		check(shows_text(0, 0) && shows_text(1, 0x66) && shows_text(4, 0x94) && shows(5, "Film Look") && shows(6, "Grain") &&
		      shows_text(7, 0), 46 + m);
		check(shows(14, "High") && (looks[m] ? shows(13, names[looks[m]]) : shows_text(13, 0x113)), 50 + m);
	}

	/* the pop-up: Off, the 11 looks, and the page's own if it is another; the cursor on the present one */
	static const uint8_t cursor[MENU_MODES] = { 9, 0, 1, 12 };
	for (unsigned int m = 0; m < MENU_MODES; m++) {
		open(MN_ID_LOOK + m);
		check(POP_COUNT == (m == 3 ? 13 : 12) && POP_CURSOR == cursor[m] && POP_IDS[0] == MN_ID_OFF, 54 + m);
		for (unsigned int i = 0; i < POP_COUNT; i++)
			check(!POP_GREY[i] && (!i || POP_IDS[i] == MN_ID_LOOKS + (i < 12 ? (unsigned int)slots[i - 1] : ORTHO)), 58 + m);
		check(!POP_IDS[13] && !POP_IDS[14], 62 + m);
	}

	/* the cursor sets the value at each step, MENU brings the old one back, OK keeps the new one */
	open(MN_ID_LOOK + 3);
	step(false);
	check(looks[3] == 24 && POP_CURSOR == 11, 66);
	step(false);
	step(false);
	check(looks[3] == TEAL && looks[0] == TEAL && looks[2] == PORTRA, 67);
	run(call_restore, 0, 0, MN_ID_LOOK + 3, 0);
	check(looks[3] == ORTHO, 68);
	open(MN_ID_LOOK);
	for (int i = 0; i < 9; i++)
		step(false);
	check(!looks[0] && POP_CURSOR == 0, 69);
	open(MN_ID_LOOK);			/* chosen: Off is now what MENU brings back */
	check(POP_CURSOR == 0, 70);
	step(true);
	check(looks[0] == PORTRA, 71);
	run(call_restore, 0, 0, MN_ID_LOOK, 0);
	check(!looks[0], 72);

	/* the page is filled again after the list: Grain follows the look, and its level stays */
	p = page(0x2A);
	check(PAGE_GREY(5) == 1 && !PAGE_GREY(4) && p[20] == MN_ID_LEVELS + 3, 92);
	open(MN_ID_LOOK);
	step(true);
	p = page(0x2A);
	check(!PAGE_GREY(5) && p[19] == MN_ID_LOOKS + PORTRA && p[20] == MN_ID_LEVELS + 3 && move(4, true) == 5, 93);
	page(0x2B);
	check(PAGE_GREY(5) == 1, 94);		/* each page by its own look */
	page(0x2A);
	check(!PAGE_GREY(5), 95);

	/* the grain, of its own page only */
	open(MN_ID_GRAIN + 2);
	check(POP_COUNT == 4 && POP_CURSOR == 3 && POP_IDS[0] == MN_ID_OFF && POP_IDS[1] == MN_ID_LEVELS + 1, 73);
	step(false);
	check(grains[2] == 2 && grains[0] == 3 && grains[1] == 3 && grains[3] == 3, 74);
	step(false);
	step(false);
	check(!grains[2], 75);
	run(call_restore, 0, 0, MN_ID_GRAIN + 2, 0);
	check(grains[2] == 3 && menu_changes, 76);

	/* the pop-up's lines, 8 at a time (FUN_6f0effd9), and a label that had one of ours gets the camera's text again */
	open(MN_ID_LOOK + 3);
	*(uint16_t *)(dialog + 0x652) = 8;
	run(call_values, (uint32_t)dialog, (uint32_t)POP_IDS, POP_COUNT, 0);
	check(shows_text(16, 0x113) && shows(17, "Portra") && shows(23, "Classic"), 77);
	run(call_values, (uint32_t)dialog, (uint32_t)POP_IDS, POP_COUNT, 12);
	check(shows(16, "Cinestill") && shows(19, "Acros") && shows(20, "Ortho") && shows(23, "Classic"), 78);
	open(MN_ID_GRAIN + 1);
	run(call_values, (uint32_t)dialog, (uint32_t)POP_IDS, POP_COUNT, 0);
	check(shows_text(16, 0x113) && shows(17, "Low") && shows(18, "Standard") && shows(19, "High"), 79);
	run(call_label, (uint32_t)label[17], 0, 0x66, 0);
	check(shows_text(17, 0x66), 80);
	check(0, 0);
}
