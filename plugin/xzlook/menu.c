/*
 * Film Look and Grain rows in the XZ-1's menu: Camera Menu, Picture Mode, then the page of Vivid, Natural, Muted or
 * Portrait, below Contrast, Sharpness, Saturation and Gradation. The tables and functions are in
 * docs/notes/xz1/11-menu-map.md.
 *
 * The menu is one table of items in RAM, each with a function that tells the value shown and one that takes the value
 * chosen. Ours are in this plugin's memory: the camera finds an item by FUN_6f12c6a2, which returns its index, and an index
 * can reach here as well. The value is set at each step of the cursor, so live view shows the look before OK; MENU sets the
 * old one again.
 *
 * The names on these pages come from a table of {id, text number}, by an index too, but a 16-bit one that does not reach
 * this memory. So ours are written over two items that the camera cannot find (their ids come earlier in the table), and
 * the function that puts a text on a label shows our strings for our numbers.
 *
 * A pop-up holds 15 values, unchecked: Off, 11 looks for all pages and one of the page's own, the look FILMFX.CFG gave it if
 * that is not among the 11. The present value must always be in the list, or MENU could not bring it back.
 *
 * Grain does nothing without a look, so its row is grey while Film Look is Off, and the camera's cursor passes over it. The
 * camera greys a row on a page whose setting the settings object says may not be changed: the row then names a setting that
 * does not exist, and mn_may, in the object's table in place of the camera's function, says no to that one.
 *
 * main.c keeps the choices over power-off (saved.c).
 */
#include <oly.h>

#include "menu.h"

#define MN_VALUES (1u + MENU_SLOTS + 1u)
_Static_assert(MN_VALUES < 15, "a pop-up's room");
#define MN_LEVELS 3u
#define MN_NONE 0xFFFFFFF1u		/* no setting of the camera's: never greyed */
#define MN_GREY 0x7FF2u			/* a setting there is not: grey */
#define MN_STOCK_ROWS 4u
#define MN_ROWS (MN_STOCK_ROWS + 2u)
#define MN_GRAIN_SETTING (2u * (MN_ROWS - 1u) + 1u)	/* the last row's, in a page's list */
#define MN_LAYOUTS 14u
#define MN_STRINGS (2u + MN_LEVELS + MENU_SLOTS + MENU_MODES)
#define MN_DEAD_A 0x6F434964u		/* the two items: ids 0x61 and 0x23 */
#define MN_DEAD_B 0x6F434A2Cu
#define MN_DEAD_ROOM 10u		/* names in each */
_Static_assert(MN_STRINGS <= 2 * MN_DEAD_ROOM, "room for the names");

enum { MN_NAME_LOOK, MN_NAME_GRAIN, MN_NAME_LEVELS, MN_NAME_LOOKS = MN_NAME_LEVELS + MN_LEVELS };

volatile uint32_t menu_changes;

static uint16_t mn_text[MN_STRINGS][MENU_NAME];
static uint8_t mn_name_look[MN_STRINGS - MN_NAME_LOOKS];	/* the look of each name after the first five; 0: free */
static uint32_t mn_looks[MENU_MODES][2 * (MN_VALUES + 1)], mn_grains[2 * (MN_LEVELS + 2)];
static uint32_t mn_page[MENU_MODES][2 * (MN_ROWS + 1)];
static uint32_t mn_room[(2 * MENU_MODES + 1) * MN_ITEM_WORDS];
static uint32_t mn_first;	/* the index of our first item */

/* The camera's side of an item: calls (a2) with A0 = where the value is. */
void mn_get(uint16_t *value, unsigned int item);
void mn_set(const uint32_t *value, unsigned int item);
extern const uint32_t mn_entry[2 * MENU_MODES][2];

/* "May this setting be changed?" of the settings object, called (a2) with A0 = the object, D0 = the setting: ours no, the
   others as the camera says (its function reads neither A1 nor D1). */
_Static_assert(MN_GREY == 0x7FF2 && MN_MAY == 0x6F15A46A, "as below");
extern const uint8_t mn_may[];
__asm__("	.section .text.mn_may,\"ax\"\n	.global	_mn_may\n_mn_may:\n"
	"	mov	d0,d1\n	exthu	d1\n	cmp	0x7ff2,d1\n	beq	1f\n"
	"	mov	0x6f15a46a,a1\n	jmp	(a1)\n1:	clr	d0\n	rets\n	.text\n");

#define MN_ENTRY(n) \
	"1:	mov	a0,d0\n	mov	" #n ",d1\n	add	-12,sp\n	calls	_mn_get\n	add	12,sp\n	rets\n" \
	"2:	mov	a0,d0\n	mov	" #n ",d1\n	add	-12,sp\n	calls	_mn_set\n	add	12,sp\n	rets\n" \
	"	.pushsection .rodata.mn_entry,\"a\"\n	.long	1b,2b\n	.popsection\n"
__asm__(".pushsection .rodata.mn_entry,\"a\"\n	.balign	4\n	.global	_mn_entry\n_mn_entry:\n	.popsection\n"
	"	.section .text.mn_entries,\"ax\"\n"
	MN_ENTRY(0) MN_ENTRY(1) MN_ENTRY(2) MN_ENTRY(3) MN_ENTRY(4) MN_ENTRY(5) MN_ENTRY(6) MN_ENTRY(7)
	"	.text\n");

void mn_get(uint16_t *value, unsigned int item)
{
	unsigned int mode = item % MENU_MODES;
	unsigned int v = item < MENU_MODES ? menu_look(mode) : menu_grain(mode);

	/* a page is filled from the top, so this comes before the camera looks at the Grain row */
	if (item < MENU_MODES)
		mn_page[mode][MN_GRAIN_SETTING] = v ? MN_NONE : MN_GREY;
	*value = (uint16_t)(!v ? MN_ID_OFF : (item < MENU_MODES ? MN_ID_LOOKS : MN_ID_LEVELS) + v);
}

void mn_set(const uint32_t *value, unsigned int item)
{
	unsigned int mode = item % MENU_MODES;

	if (item < MENU_MODES)
		menu_look_set(mode, *value);
	else
		menu_grain_set(mode, *value);
	menu_changes++;
}

static unsigned int mn_find(void *menu, unsigned int id)
{
	id &= 0xFFFF;
	if (id - MN_ID_LOOK < MENU_MODES)
		return mn_first + id - MN_ID_LOOK;
	if (id - MN_ID_GRAIN < MENU_MODES)
		return mn_first + MENU_MODES + id - MN_ID_GRAIN;
	return OLY_ORIG(menu_item_find)(menu, id);
}
OLY_HOOK(menu_item_find, mn_find);

static uint32_t mn_name_at(unsigned int name)
{
	return name < MN_DEAD_ROOM ? MN_DEAD_A + 4 * name : MN_DEAD_B + 4 * (name - MN_DEAD_ROOM);
}

static unsigned int mn_name(unsigned int id)
{
	unsigned int name = MN_STRINGS;

	id &= 0xFFFF;
	if (id - MN_ID_LOOK < MENU_MODES)
		name = MN_NAME_LOOK;
	else if (id - MN_ID_GRAIN < MENU_MODES)
		name = MN_NAME_GRAIN;
	else if (id - MN_ID_LEVELS - 1 < MN_LEVELS)
		name = MN_NAME_LEVELS + id - MN_ID_LEVELS - 1;
	else if (id > MN_ID_LOOKS && id < MN_ID_LEVELS)
		for (unsigned int i = 0; i < sizeof(mn_name_look); i++)
			if (mn_name_look[i] == id - MN_ID_LOOKS)
				name = MN_NAME_LOOKS + i;
	if (name >= MN_STRINGS)
		return OLY_ORIG(menu_name_find)(id);
	return (mn_name_at(name) - MN_NAMES) / 4;
}
OLY_HOOK(menu_name_find, mn_name);

static void mn_label(void *label, unsigned int text)
{
	unsigned int n = (text & 0xFFFF) - MN_TEXT;

	if (n < MN_STRINGS)
		fw_gui_label_string(label, mn_text[n]);
	else
		OLY_ORIG(gui_label_text)(label, text);
}
OLY_HOOK(gui_label_text, mn_label);

static void mn_write(unsigned int name, const char *s)
{
	for (unsigned int i = 0; i < MENU_NAME - 1 && s[i]; i++)
		mn_text[name][i] = (uint8_t)s[i];
}

/* A look's name, once. */
static void mn_add_look(unsigned int look)
{
	unsigned int i = 0;

	while (mn_name_look[i] && mn_name_look[i] != look)	/* never full: MENU_SLOTS and one a mode */
		i++;
	if (mn_name_look[i])
		return;
	mn_name_look[i] = (uint8_t)look;
	mn_write(MN_NAME_LOOKS + i, menu_label(look));
}

static uint32_t *mn_pair(uint32_t *to, uint32_t a, uint32_t b)
{
	to[0] = a;
	to[1] = b;
	return to + 2;
}

/* The pages' item and setting ids as the camera has them: the page, its list, its first row, the settings. */
static const struct {
	uint16_t page, row, setting[MN_STOCK_ROWS];
	uint32_t item, list;
} mn_stock[MENU_MODES] = {
	{ 0x2A, 0x2F, { 0xDE, 0xDF, 0xE0, 0x204 }, 0x6F4336CC, 0x6F431D14 },
	{ 0x2B, 0x33, { 0xE1, 0xE2, 0xE3, 0x205 }, 0x6F4336F4, 0x6F431D3C },
	{ 0x2C, 0x37, { 0xE4, 0xE5, 0xE6, 0x206 }, 0x6F43371C, 0x6F431D64 },
	{ 0x2D, 0x3B, { 0x150, 0x151, 0x152, 0x207 }, 0x6F433744, 0x6F431D8C },
};

static volatile uint16_t *mn_layout(unsigned int page)
{
	volatile uint16_t *at = (volatile uint16_t *)MN_LAYOUT;

	for (unsigned int i = 0; i < MN_LAYOUTS; i++, at += 9)
		if (at[0] == page)
			return at + 1;
	return 0;
}

static bool mn_as_expected(void)
{
	static const uint8_t place[8] = { 0, 0, 1, 1, 1, 1, 0, 0 };

	if (oly_rd32(MN_DEAD_A) != 0x61 || oly_rd32(MN_DEAD_A + 4) != 0x7EB || oly_rd32(MN_DEAD_B) != 0x23 ||
	    oly_rd32(MN_DEAD_B + 4) != 0x14F || oly_rd32(MN_MAY_SLOT) != MN_MAY)
		return false;
	for (unsigned int m = 0; m < MENU_MODES; m++) {
		const volatile uint16_t *at = mn_layout(mn_stock[m].page);
		uint32_t list = mn_stock[m].list;

		if (oly_rd32(mn_stock[m].item) != mn_stock[m].page || oly_rd32(mn_stock[m].item + 0x14) != list || !at)
			return false;
		for (unsigned int i = 0; i < 8; i++)
			if (at[i] != place[i])
				return false;
		for (unsigned int r = 0; r < MN_STOCK_ROWS; r++)
			if (oly_rd32(list + 8 * r) != mn_stock[m].row + r || oly_rd32(list + 8 * r + 4) != mn_stock[m].setting[r])
				return false;
		if (oly_rd32(list + 8 * MN_STOCK_ROWS))
			return false;
	}
	return true;
}

static void mn_build(const int32_t *slots, const uint8_t *own, unsigned int looks)
{
	static const char *const levels[MN_LEVELS] = { "Low", "Standard", "High" };
	uint32_t *item = mn_room, *to;

	while (((uint32_t)item - MN_ITEMS) % (4 * MN_ITEM_WORDS))
		item++;
	mn_first = ((uint32_t)item - MN_ITEMS) / (4 * MN_ITEM_WORDS);
	mn_write(MN_NAME_LOOK, "Film Look");
	mn_write(MN_NAME_GRAIN, "Grain");
	to = mn_pair(mn_grains, MN_ID_OFF, 0);
	for (unsigned int i = 0; i < MN_LEVELS; i++) {
		mn_write(MN_NAME_LEVELS + i, levels[i]);
		to = mn_pair(to, MN_ID_LEVELS + 1 + i, 1 + i);
	}
	mn_pair(to, 0x1000, MN_NONE);

	for (unsigned int m = 0; m < 2 * MENU_MODES; m++, item += MN_ITEM_WORDS) {
		bool look = m < MENU_MODES;

		item[0] = (look ? MN_ID_LOOK : MN_ID_GRAIN) + m % MENU_MODES;
		item[1] = MN_NONE;
		item[2] = 5;			/* a pop-up list; as Digital Zoom: 0 = MENU brings the old value back */
		item[3] = 0;
		item[4] = 1;
		item[5] = (uint32_t)(look ? mn_looks[m] : mn_grains);
		item[6] = mn_entry[m][0];
		item[7] = mn_entry[m][1];
	}
	for (unsigned int m = 0; m < MENU_MODES; m++) {
		to = mn_pair(mn_looks[m], MN_ID_OFF, 0);
		for (unsigned int i = 0; i <= MENU_SLOTS; i++) {
			unsigned int look = i < MENU_SLOTS ? (uint32_t)slots[i] : own[m];
			bool there = !look || look >= looks;

			for (const uint32_t *p = mn_looks[m]; p < to; p += 2)
				there |= p[1] == look;
			if (there)
				continue;
			mn_add_look(look);
			to = mn_pair(to, MN_ID_LOOKS + look, look);
		}
		mn_pair(to, 0x1000, MN_NONE);

		to = mn_page[m];
		for (unsigned int r = 0; r < MN_STOCK_ROWS; r++)
			to = mn_pair(to, mn_stock[m].row + r, mn_stock[m].setting[r]);
		to = mn_pair(to, MN_ID_LOOK + m, MN_NONE);
		to = mn_pair(to, MN_ID_GRAIN + m, MN_NONE);
		mn_pair(to, 0, 0);
	}
}

int menu_start(const int32_t *slots, const uint8_t *own, unsigned int looks)
{
	int err;

	if (!mn_as_expected())
		return MENU_ETABLE;
	mn_build(slots, own, looks);
	/* first what our ids need, then the pages that name them */
	err = oly_hook_install(&oly_hook_gui_label_text);
	if (!err)
		err = oly_hook_install(&oly_hook_menu_name_find);
	if (!err)
		err = oly_hook_install(&oly_hook_menu_item_find);
	if (err)
		return err;		/* a hook without its rows does nothing */
	*(volatile uint32_t *)MN_MAY_SLOT = (uint32_t)mn_may;
	for (unsigned int i = 0; i < MN_STRINGS; i++) {
		*(volatile uint16_t *)(mn_name_at(i) + 2) = (uint16_t)(MN_TEXT + i);
		*(volatile uint16_t *)mn_name_at(i) = 0xFFFF;	/* no id: only our index finds it */
	}
	for (unsigned int m = 0; m < MENU_MODES; m++) {
		volatile uint16_t *at = mn_layout(mn_stock[m].page);

		for (unsigned int i = 0; i < 8; i++)
			at[i] = i >= 1 && i <= MN_ROWS;
		*(volatile uint32_t *)(mn_stock[m].item + 0x14) = (uint32_t)mn_page[m];
	}
	return 0;
}
