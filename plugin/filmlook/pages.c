/*
 * Two more rows on the pages of Vivid, Natural, Muted and Portrait: MENU, Shooting Menu 1, Picture Mode, right arrow. The
 * map of the menu is in docs/notes/ep2/21-looks-by-picture-mode.md and docs/menurow.md.
 *
 * A page is a screen of the menu: a descriptor names its states (13 words each: where each key goes and what it calls), its
 * group of rows, and which state is which setting's row or list. All of it is data in RAM by now, so the plugin makes
 * longer copies and points the descriptors at them. The rows are settings 266 (the look) and 89 (the grain), for which the
 * image has the labels and the grain's list (olyfw/menurow.py).
 *
 * Which element draws a row is in lists of their own, one a page, whose addresses are in the camera's code (FUN_6f394ee6): a row
 * that its page's list lacks takes the cursor but is not drawn (camera test 94). See pg_drawn.
 *
 * The same two settings are on all four pages. FUN_6f40b95e runs a page from opening to closing, so the hook on it tells
 * main.c whose values they have to be, before and after.
 *
 * What is drawn is made here too: these pages have a style of their own, so both rows are after GRADATION on Custom's
 * page, and their pop-ups after PICTURE MODE's there, five lines a page. The look's list depends on the card: the values,
 * the element that shows each in the row and the names, which take the place of texts of direct printing. The
 * names are read past the cache, so they are written back to memory once they are there.
 */
#include <oly.h>

#include "pages.h"

#define PG_LOOK 266u
#define PG_GRAIN 89u
#define PG_PICTURE 175u
#define PG_PAGES 4u
#define PG_SCREENS 0x6F4A5F5Cu	/* {states, template, state table, rows, lists, flag}, 24 bytes a screen */
#define PG_STATE 13u		/* words of a state */
#define PG_WAS 7u		/* states of a page: nothing, three rows, their lists */
#define PG_STATES (PG_WAS + 4u)
#define PG_TEMPLATE 12u		/* words; the first is the group of rows, +0x28 the states' places */
#define PG_END 2000u
#define PG_STAY 0x200000u	/* on a state's number: as the camera's own rows have it */

/* what the keys of a page's row and of its list call, as on the row EFFECT of i-Enhance's page */
#define PG_ROW_MOVE 0x6F3BA878u
#define PG_ROW_OPEN 0x6F3BA25Fu
#define PG_ROW_BACK 0x6F40BF95u
#define PG_ROW_OK 0x6F40BF09u
#define PG_LIST_UP 0x6F3BA41Au
#define PG_LIST_DOWN 0x6F3BA3ECu
#define PG_LIST_LEFT 0x6F3BA5C2u
#define PG_LIST_OK 0x6F3BA55Eu

#define PG_VALUES 0x6F4D578Cu	/* setting 266's values: {u16 setting, u16 0x80, u32 values, u32 0, u16 count, ...} */
#define PG_SHOWN 0x6F48EAB8u	/* which element shows each: {u32 setting, u32 list, u32 count} */
#define PG_ELEMENTS 0x6F487FF0u	/* pointers to the elements' records of 12 u16 */
#define PG_EMPTY 0x6F4878D4u
#define PG_IMAGE_FROM 0x6F338430u	/* where the image keeps what menurow.py added */
#define PG_IMAGE_TO 0x6F33C400u
/* the camera's elements ours are made after */
#define PG_ROW_SHAPE 1903u	/* GRADATION's row: setting 289, label, {value, pop-up}, a mark */
#define PG_FIELD_SHAPE 1908u	/* its value's place, */
#define PG_VALUE_SHAPE 1909u	/* and one value: a text */
#define PG_SHAPE_SETTING 289u
#define PG_POPUP_SHAPE 1890u	/* PICTURE MODE's pop-up: frame, title, two sets of 6 cursors, 6 texts, page arrows */
#define PG_SHAPE_SET 6u
#define PG_RECORD 12u		/* u16 of a record */
#define PG_PAGE 5u		/* lines of the pop-up */
#define PG_POPUP_RECORDS(n) (4u + 3u * (n))
#define PG_GUI 58u		/* a text's number in the elements, less its place in the text table */
#define PG_LABEL 305u		/* the texts FILM LOOK and FILM GRAIN */
#define PG_LABEL_GRAIN 304u
#define PG_GRAINS 4u
#define PG_OFF 103u		/* the camera's OFF */
#define PG_NAME 8u		/* characters */

/* elements that point at the empty list, or that the image gave to its own list */
static const uint16_t pg_element[PAGES_LOOKS + 1u] = {
	1236, 1237, 1238, 1239, 1240, 1241, 538, 539, 3980, 3981, 3982, 3983, 3984,
	3985, 3986, 3987, 3988, 3989, 3990, 3991, 3996, 3997, 3998, 3999, 4000, 4001,
};
static const uint16_t pg_grain_element[PG_GRAINS] = { 3992, 3993, 3994, 3995 };
static const uint16_t pg_grain_text[PG_GRAINS] = { PG_OFF, 325, 176, 324 };	/* the camera's OFF, LOW, STANDARD, HIGH */
/* texts of direct printing: print styles, layouts and sizes, which the image has replaced, then paper sizes A7 to B2 */
static const uint16_t pg_text[PAGES_LOOKS] = {
	295, 296, 297, 298, 299, 300, 301, 302, 303, 306, 307, 308, 309,
	291, 292, 293, 310, 312, 313, 560, 561, 562, 563, 564, 565,
};
/* the English and the Japanese text table: 16 bytes a text, first the address of its record */
static const uint32_t pg_tables[] = { 0xAFEBF29Cu, 0xAFF3A9F4u };

/* The camera's pages: screen, settings of the rows, last word of the states; in main.c's order. */
static const struct {
	uint8_t screen, last;
	uint16_t setting[3];
} pg_stock[PG_PAGES] = {
	{ 11, 0x6F, { 183, 184, 185 } },
	{ 12, 0x70, { 186, 187, 188 } },
	{ 13, 0x72, { 189, 190, 191 } },
	{ 15, 0x76, { 283, 284, 285 } },
};

/* The lists {u16 setting, u16 element} that say what draws each row, back to back, each up to its {2000, 0}. A row is looked up from
   its page's list on until its setting or 2000 is found. So the ends of these six become our two rows, and a look-up runs on into
   the next list, where the other one is: Vivid's, Natural's, Muted's and Monotone's ends in turn, and Portrait's and
   i-Enhance's. A setting is in one list only, so the camera's own rows are found as before. */
static const struct {
	uint32_t at;
	uint16_t n, first, own;		/* rows, the first one's setting, which of pg_own its end becomes */
} pg_drawn[] = {
	{ 0x6F48F47Au, 3, 183, 0 },
	{ 0x6F48F48Au, 3, 186, 1 },
	{ 0x6F48F49Au, 3, 189, 0 },
	{ 0x6F48F4AAu, 4, 192, 1 },
	{ 0x6F48F4D2u, 3, 283, 0 },
	{ 0x6F48F4E2u, 4, 433, 1 },
};
#define PG_DRAWN (sizeof(pg_drawn) / sizeof(pg_drawn[0]))

static struct {
	uint32_t template[PG_TEMPLATE], group[8], map[PG_STATES], rows[6], lists[6];
	uint32_t state[PG_STATES][PG_STATE];
	uint16_t items[6], flags[6];
} pg_page[PG_PAGES];

static struct {
	uint8_t values[PAGES_LOOKS + 1u];
	struct {
		uint16_t kind, zero;
		uint32_t value;
		uint16_t element, end;
	} shown[PAGES_LOOKS + 1u];
	uint16_t value[PAGES_LOOKS + 1u][2][PG_RECORD], grain_value[PG_GRAINS][2][PG_RECORD];
	uint16_t popup[PG_POPUP_RECORDS(PAGES_LOOKS + 1u)][PG_RECORD], grain_popup[PG_POPUP_RECORDS(PG_GRAINS)][PG_RECORD];
	uint16_t row[2][5][PG_RECORD], field[2][4][PG_RECORD];
	/* {length, style 1, the characters, 0} */
	uint16_t name[PAGES_LOOKS][2u + PG_NAME + 2u] __attribute__((aligned(16)));
} pg_list;
_Static_assert(sizeof(pg_list.shown[0]) == 12, "as the camera has them");
static unsigned int pg_names;

/* The two rows' own elements: the row, the place of its value, the pop-up; as the camera has them for these settings. */
static const struct {
	uint16_t setting, label, row, field, popup;
} pg_own[2] = {
	{ PG_LOOK, PG_LABEL, 589, 591, 590 },
	{ PG_GRAIN, PG_LABEL_GRAIN, 263, 264, 265 },
};

static uint32_t pg_screen(unsigned int page)
{
	return PG_SCREENS + 24u * pg_stock[page].screen;
}

static bool pg_page_ok(unsigned int page)
{
	uint32_t at = pg_screen(page), last = pg_stock[page].last;
	uint32_t template = oly_rd32(at + 4), states = oly_rd32(at + 8), rows = oly_rd32(at + 12), lists = oly_rd32(at + 16);
	uint32_t group, map;

	if (oly_rd32(at) != PG_WAS || oly_rd32(at + 20) != 1 || template >> 20 != 0x6F4 || states >> 20 != 0x6F4 ||
	    rows >> 20 != 0x6F4 || lists >> 20 != 0x6F4)
		return false;
	group = oly_rd32(template);
	map = oly_rd32(template + 0x28);
	if (group >> 20 != 0x6F4 || map >> 20 != 0x6F4 || oly_rd32(template + 0x24) != 1 || oly_rd32(group + 8) != 3 ||
	    oly_rd32(map) != 0x10000 || oly_rd32(rows + 12) != PG_END || oly_rd32(lists + 12) != PG_END)
		return false;
	for (unsigned int k = 0; k < 3; k++) {
		uint32_t row = states + 4 * PG_STATE * (1 + k), list = states + 4 * PG_STATE * (4 + k);
		uint32_t setting = pg_stock[page].setting[k];

		if (oly_rd16(oly_rd32(group + 4) + 2 * k) != setting || oly_rd16(oly_rd32(group + 12) + 2 * k) != 1 ||
		    oly_rd32(rows + 4 * k) != ((1 + k) << 16 | setting) || oly_rd32(lists + 4 * k) != ((4 + k) << 16 | setting) ||
		    oly_rd32(map + 4 * (1 + k)) != (0x10000 | (1 + k) << 8) ||
		    oly_rd32(map + 4 * (4 + k)) != (0x10001 | (1 + k) << 8))
			return false;
		if (oly_rd32(row) != (PG_STAY | (k ? k : 3)) || oly_rd32(row + 8) != (PG_STAY | (k < 2 ? k + 2 : 1)) ||
		    oly_rd32(row + 4) != PG_ROW_MOVE || oly_rd32(row + 12) != PG_ROW_MOVE || oly_rd32(row + 20) != PG_ROW_BACK ||
		    oly_rd32(row + 28) != PG_ROW_OPEN || oly_rd32(row + 36) != PG_ROW_OK || oly_rd32(row + 44) != PG_ROW_BACK ||
		    oly_rd32(row + 48) != last)
			return false;
		if (oly_rd32(list + 20) != PG_LIST_LEFT || oly_rd32(list + 36) != PG_LIST_OK || oly_rd32(list + 48) != last)
			return false;
	}
	return true;
}

static bool pg_drawn_ok(void)
{
	for (unsigned int i = 0; i < PG_DRAWN; i++) {
		uint32_t end = pg_drawn[i].at + 4 * pg_drawn[i].n;

		for (unsigned int k = 0; k < pg_drawn[i].n; k++)
			if (oly_rd16(pg_drawn[i].at + 4 * k) != pg_drawn[i].first + k)
				return false;
		if (oly_rd16(end) != PG_END || oly_rd16(end + 2))
			return false;
	}
	return true;
}

static uint32_t pg_record(unsigned int element, unsigned int k)
{
	return oly_rd32(PG_ELEMENTS + 4 * element) + 2 * PG_RECORD * k;
}

/* Free, or given to the image's list by menurow.py. */
static bool pg_free(unsigned int element)
{
	uint32_t at = oly_rd32(PG_ELEMENTS + 4 * element);

	return at == PG_EMPTY || (at >= PG_IMAGE_FROM && at < PG_IMAGE_TO);
}

/* Record k of an element starts with these two words and has v at word w. */
static bool pg_is(unsigned int element, unsigned int k, unsigned int a, unsigned int b, unsigned int w, unsigned int v)
{
	uint32_t at = pg_record(element, k);

	return at >> 20 == 0x6F4 && oly_rd16(at) == a && oly_rd16(at + 2) == b && oly_rd16(at + 2 * w) == v;
}

static bool pg_list_ok(void)
{
	if (oly_rd32(PG_VALUES) != (0x800000u | PG_LOOK) || oly_rd32(PG_SHOWN) != PG_LOOK)
		return false;
	for (unsigned int v = 0; v <= PAGES_LOOKS; v++)
		if (!pg_free(pg_element[v]))
			return false;
	for (unsigned int v = 0; v < PG_GRAINS; v++)
		if (!pg_free(pg_grain_element[v]))
			return false;
	for (unsigned int i = 0; i < 2; i++)		/* the rows as the camera or the image has them */
		if (!pg_is(pg_own[i].row, 0, 8, 43, 4, pg_own[i].setting) || !pg_is(pg_own[i].row, 2, 8, 49, 4, pg_own[i].field) ||
		    oly_rd16(pg_record(pg_own[i].row, 2) + 10) != pg_own[i].popup)
			return false;
	if (!pg_is(PG_ROW_SHAPE, 0, 8, 43, 4, PG_SHAPE_SETTING) || !pg_is(PG_ROW_SHAPE, 1, 8, 45, 6, PG_SHAPE_SETTING) ||
	    !pg_is(PG_ROW_SHAPE, 2, 8, 49, 4, PG_FIELD_SHAPE) || !pg_is(PG_ROW_SHAPE, 3, 8, 45, 6, PG_SHAPE_SETTING) ||
	    !pg_is(PG_ROW_SHAPE, 4, 0, 0, 2, 0) || !pg_is(PG_FIELD_SHAPE, 0, 8, 43, 4, PG_SHAPE_SETTING) ||
	    !pg_is(PG_FIELD_SHAPE, 1, 21, 950, 2, 0) || !pg_is(PG_FIELD_SHAPE, 2, 8, 52, 4, PG_SHAPE_SETTING) ||
	    !pg_is(PG_FIELD_SHAPE, 3, 0, 0, 2, 0) || !pg_is(PG_VALUE_SHAPE, 0, 8, 45, 6, PG_SHAPE_SETTING) ||
	    !pg_is(PG_VALUE_SHAPE, 1, 0, 0, 2, 0))
		return false;
	if (!pg_is(PG_POPUP_SHAPE, 0, 21, 941, 2, 0) || !pg_is(PG_POPUP_SHAPE, 1, 3, 438, 2, 216) ||
	    !pg_is(PG_POPUP_SHAPE, 2 + 3 * PG_SHAPE_SET, 21, 1112, 2, 0) || !pg_is(PG_POPUP_SHAPE, 3 + 3 * PG_SHAPE_SET, 0, 0, 2, 0))
		return false;
	for (unsigned int k = 0; k < 3 * PG_SHAPE_SET; k++) {
		bool text = k >= 2 * PG_SHAPE_SET;

		if (!pg_is(PG_POPUP_SHAPE, 2 + k, 8, text ? 45 : 43, text ? 6 : 4, k % PG_SHAPE_SET))
			return false;
	}
	return true;
}

/* A longer copy of the camera's page; nothing points at it yet. */
static void pg_page_make(unsigned int page)
{
	uint32_t at = pg_screen(page), template = oly_rd32(at + 4), states = oly_rd32(at + 8);
	uint32_t group = oly_rd32(template), map = oly_rd32(template + 0x28);
	uint32_t rows = oly_rd32(at + 12), lists = oly_rd32(at + 16), last = pg_stock[page].last;

	for (unsigned int i = 0; i < PG_TEMPLATE; i++)
		pg_page[page].template[i] = oly_rd32(template + 4 * i);
	for (unsigned int i = 0; i < PG_WAS; i++) {
		pg_page[page].map[i] = oly_rd32(map + 4 * i);
		for (unsigned int w = 0; w < PG_STATE; w++)
			pg_page[page].state[i][w] = oly_rd32(states + 4 * (PG_STATE * i + w));
	}
	for (unsigned int k = 0; k < 3; k++) {
		pg_page[page].items[k] = oly_rd16(oly_rd32(group + 4) + 2 * k);
		pg_page[page].flags[k] = oly_rd16(oly_rd32(group + 12) + 2 * k);
		pg_page[page].rows[k] = oly_rd32(rows + 4 * k);
		pg_page[page].lists[k] = oly_rd32(lists + 4 * k);
	}
	for (unsigned int k = 0; k < 2; k++) {
		unsigned int row = PG_WAS + 2 * k, list = row + 1, setting = k ? PG_GRAIN : PG_LOOK;
		unsigned int up = k ? PG_WAS : 3, down = k ? 1 : PG_WAS + 2;
		const uint32_t r[PG_STATE] = {
			PG_STAY | up, PG_ROW_MOVE, PG_STAY | down, PG_ROW_MOVE, 0xFFFF, PG_ROW_BACK,
			PG_STAY | list, PG_ROW_OPEN, 0xFFFF, PG_ROW_OK, 0xFFFF, PG_ROW_BACK, last,
		};
		const uint32_t l[PG_STATE] = {
			PG_STAY | list, PG_LIST_UP, PG_STAY | list, PG_LIST_DOWN, row, PG_LIST_LEFT,
			0xFFFF, 0, row, PG_LIST_OK, row, PG_LIST_LEFT, last,
		};

		for (unsigned int w = 0; w < PG_STATE; w++) {
			pg_page[page].state[row][w] = r[w];
			pg_page[page].state[list][w] = l[w];
		}
		pg_page[page].map[row] = 0x10000u | (4 + k) << 8;
		pg_page[page].map[list] = 0x10001u | (4 + k) << 8;
		pg_page[page].items[3 + k] = (uint16_t)setting;
		pg_page[page].flags[3 + k] = 1;
		pg_page[page].rows[3 + k] = row << 16 | setting;
		pg_page[page].lists[3 + k] = list << 16 | setting;
	}
	pg_page[page].state[3][2] = PG_STAY | PG_WAS;		/* down from the camera's last row, up from its first */
	pg_page[page].state[1][0] = PG_STAY | (PG_WAS + 2);
	pg_page[page].rows[5] = pg_page[page].lists[5] = PG_END;
	pg_page[page].group[0] = oly_rd32(group);
	pg_page[page].group[1] = (uint32_t)pg_page[page].items;
	pg_page[page].group[2] = 5;
	pg_page[page].group[3] = (uint32_t)pg_page[page].flags;
	pg_page[page].template[0] = (uint32_t)pg_page[page].group;
	pg_page[page].template[10] = (uint32_t)pg_page[page].map;
}

static uint16_t *pg_copy(uint16_t *to, uint32_t from)
{
	for (unsigned int i = 0; i < PG_RECORD; i++)
		to[i] = oly_rd16(from + 2 * i);
	return to;
}

/* The elements of a row: `n` values, whose texts are `text`. */
static void pg_row_make(unsigned int i, unsigned int n, const uint16_t *text, uint16_t (*value)[2][PG_RECORD],
			uint16_t (*popup)[PG_RECORD])
{
	unsigned int at = 0, setting = pg_own[i].setting;
	uint16_t (*row)[PG_RECORD] = pg_list.row[i], (*field)[PG_RECORD] = pg_list.field[i];

	for (unsigned int k = 0; k < 5; k++)
		pg_copy(row[k], pg_record(PG_ROW_SHAPE, k));
	row[0][4] = row[1][6] = row[2][6] = row[3][6] = (uint16_t)setting;
	row[1][4] = (uint16_t)(pg_own[i].label + PG_GUI);
	row[2][4] = pg_own[i].field;
	row[2][5] = pg_own[i].popup;
	for (unsigned int k = 0; k < 4; k++)
		pg_copy(field[k], pg_record(PG_FIELD_SHAPE, k));
	field[0][4] = field[2][4] = (uint16_t)setting;
	for (unsigned int v = 0; v < n; v++) {
		for (unsigned int k = 0; k < 2; k++)
			pg_copy(value[v][k], pg_record(PG_VALUE_SHAPE, k));
		value[v][0][4] = (uint16_t)(PG_GUI + text[v]);
		value[v][0][6] = (uint16_t)setting;
	}

	pg_copy(popup[at++], pg_record(PG_POPUP_SHAPE, 0));
	pg_copy(popup[at++], pg_record(PG_POPUP_SHAPE, 1))[1] = (uint16_t)(pg_own[i].label + PG_GUI);
	for (unsigned int set = 0; set < 3; set++)
		for (unsigned int v = 0; v < n; v++) {
			uint16_t *r = pg_copy(popup[at++], pg_record(PG_POPUP_SHAPE, 2 + set * PG_SHAPE_SET + v % PG_PAGE));

			if (set < 2) {
				r[4] = (uint16_t)v;
			} else {
				r[4] = (uint16_t)(PG_GUI + text[v]);
				r[6] = (uint16_t)v;
			}
		}
	pg_copy(popup[at++], pg_record(PG_POPUP_SHAPE, 2 + 3 * PG_SHAPE_SET));
	pg_copy(popup[at], pg_record(PG_POPUP_SHAPE, 3 + 3 * PG_SHAPE_SET));
}

static void pg_list_make(const char *const *names, unsigned int n)
{
	static uint16_t text[PAGES_LOOKS + 1u];

	pg_names = n;
	for (unsigned int i = 0; i < n; i++) {
		unsigned int c;

		for (c = 0; c < PG_NAME && names[i][c]; c++)
			pg_list.name[i][2 + c] = (uint8_t)names[i][c];
		pg_list.name[i][0] = (uint16_t)c;
		pg_list.name[i][1] = 1;
	}
	for (unsigned int v = 0; v <= n; v++) {
		text[v] = v ? pg_text[v - 1] : PG_OFF;
		pg_list.values[v] = (uint8_t)v;
		pg_list.shown[v].kind = 1;
		pg_list.shown[v].value = v;
		pg_list.shown[v].element = pg_element[v];
	}
	pg_row_make(0, n + 1, text, pg_list.value, pg_list.popup);
	pg_row_make(1, PG_GRAINS, pg_grain_text, pg_list.grain_value, pg_list.grain_popup);
}

static void pg_point(unsigned int element, const void *at)
{
	*(volatile uint32_t *)(PG_ELEMENTS + 4 * element) = (uint32_t)at;
}

unsigned int pages_names(void)
{
	unsigned int done = 0;

	for (unsigned int t = 0; t < sizeof(pg_tables) / sizeof(pg_tables[0]) && pg_names; t++) {
		uint32_t label = oly_rd32(pg_tables[t] + 16 * PG_LABEL);

		/* the image's table is there: FILM LOOK, {9, 1, "F", ...} */
		if (label >> 24 != 0xAF || (label & 1) || oly_rd16(label) != 9 || oly_rd16(label + 4) != 'F')
			continue;
		for (unsigned int i = 0; i < pg_names; i++) {
			volatile uint32_t *entry = (volatile uint32_t *)(pg_tables[t] + 16 * pg_text[i]);
			uint32_t ours = (uint32_t)OLY_UNCACHED(pg_list.name[i]);

			if (*entry != ours)
				*entry = ours;
		}
		done++;
	}
	return done;
}

/* The picture mode with looks that the menu has under this number (its own, 0x6F4D44E8, not the stored one), or -1. */
static int pg_mode(unsigned int value)
{
	static const int8_t of[] = { 0, 1, 2, -1, -1, 3 };

	return value < sizeof(of) ? of[value] : -1;
}

/* A page of the menu, from opening to closing. */
static int pg_run(void *app, unsigned int arg, unsigned int setting, unsigned int flags, unsigned int event)
{
	int mode = (setting & 0xFFFFu) == PG_PICTURE ? pg_mode(fw_menu_page_value(PG_PICTURE, flags)) : -1;
	int r;

	if (mode >= 0)
		fl_page(mode);
	r = OLY_ORIG(menu_page_run)(app, arg, setting, flags, event);
	if (mode >= 0)
		fl_page(-1);
	return r;
}
OLY_HOOK(menu_page_run, pg_run);

int pages_start(const char *const *names, unsigned int n)
{
	int err;

	if (!n || n > PAGES_LOOKS || !pg_list_ok() || !pg_drawn_ok())
		return PAGES_ETABLE;
	for (unsigned int p = 0; p < PG_PAGES; p++)
		if (!pg_page_ok(p))
			return PAGES_ETABLE;
	for (unsigned int p = 0; p < PG_PAGES; p++)
		pg_page_make(p);
	pg_list_make(names, n);
	oly_dcache_flush();
	/* the hook before the rows: without it a page would show another mode's values */
	err = oly_hook_install(&oly_hook_menu_page_run);
	if (err) {
		pg_names = 0;
		return err;
	}
	for (unsigned int v = 0; v <= n; v++)
		pg_point(pg_element[v], pg_list.value[v]);
	for (unsigned int v = 0; v < PG_GRAINS; v++)
		pg_point(pg_grain_element[v], pg_list.grain_value[v]);
	for (unsigned int i = 0; i < 2; i++) {
		pg_point(pg_own[i].row, pg_list.row[i]);
		pg_point(pg_own[i].field, pg_list.field[i]);
		pg_point(pg_own[i].popup, i ? (const void *)pg_list.grain_popup : (const void *)pg_list.popup);
	}
	for (unsigned int i = 0; i < PG_DRAWN; i++) {
		volatile uint16_t *end = (volatile uint16_t *)(pg_drawn[i].at + 4 * pg_drawn[i].n);

		end[1] = pg_own[pg_drawn[i].own].row;	/* first: until the setting is there it is still an end */
		end[0] = pg_own[pg_drawn[i].own].setting;
	}
	*(volatile uint32_t *)(PG_SHOWN + 4) = (uint32_t)pg_list.shown;
	*(volatile uint32_t *)(PG_SHOWN + 8) = n + 1;
	*(volatile uint32_t *)(PG_VALUES + 4) = (uint32_t)pg_list.values;
	*(volatile uint16_t *)(PG_VALUES + 12) = (uint16_t)(n + 1);
	for (unsigned int p = 0; p < PG_PAGES; p++) {
		volatile uint32_t *at = (volatile uint32_t *)pg_screen(p);

		at[1] = (uint32_t)pg_page[p].template;
		at[2] = (uint32_t)pg_page[p].state;
		at[3] = (uint32_t)pg_page[p].rows;
		at[4] = (uint32_t)pg_page[p].lists;
		at[0] = PG_STATES;
	}
	return 0;
}
