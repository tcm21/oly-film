/* plugin/filmlook's rows on the Picture Mode pages (pages.c, main.c, kept.c) in the GDB simulator, in the camera's own menu and
   settings code (entry.S, tests/test_pages.py): a page is run by FUN_6f40b95e, the keys do what its states say, by the
   camera's handlers, and the settings are the camera's. Exit status 0, or the check's number.
   LOOKS is how many looks the list has. */
#define plugin_main filmlook_main
#include "main.c"
#undef plugin_main

typedef unsigned int fwcall(const uint32_t *r);
fwcall call_settings, call_lists, call_copies, call_page_run, call_page_enter, call_page_note;
unsigned int call_key(uint32_t handler, void *app);
void stub_keys(void);
void stub_draw(void);

/* what the rest of the plugin would do */
struct grain_state gr_st;
int grain_start(void) { return 0; }
bool grain_own(const void *c) { (void)c; return false; }
bool grain_after_develop(const void *c) { (void)c; return false; }
bool grain_quiet(void) { return true; }
int preview_start(void) { return 0; }
void preview_note(const void *c) { (void)c; }
bool preview_hold(const uint32_t k[3], unsigned int t) { (void)k, (void)t; return false; }
bool preview_own(const void *c) { (void)c; return false; }
bool preview_convert(const void *c) { (void)c; return false; }
bool preview_busy(void) { return false; }
const char *preview_status(void) { return 0; }
int osdname_start(void) { return 0; }
void osdname_tag(const char *(*text)(void)) { (void)text; }
unsigned int osdname_dialog_seen(void) { return 0; }
void osdname_dialog(bool (*up)(void), void (*text)(const char *line[2])) { (void)up, (void)text; }
void osdname_tag_counts(struct osdname_tag_counts *c) { (void)c; }
void osdname_show(const char *s) { (void)s; }
bool osdname_menu(struct osdname_screen *s) { (void)s; return false; }
int panel_start(void) { return 0; }
bool panel_ready(void) { return false; }
bool panel_open(void) { return false; }
void panel_toggle(void) { }

void plugin_main(uint32_t base, uint32_t size)
{
	(void)base, (void)size;
}


static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void jump(uint32_t at, uint32_t to)
{
	volatile uint8_t *p = (volatile uint8_t *)at;

	p[0] = 0xDC;
	for (int i = 0; i < 4; i++)
		p[1 + i] = (to - at) >> (8 * i);
}

static bool refuse;		/* a hook that does not go in */

int __wrap_oly_hook_install(struct oly_hook *h)
{
	const volatile uint8_t *at = (const volatile uint8_t *)h->entry;

	if (refuse)
		return OLY_HOOK_EBYTES;
	for (int i = 0; i < h->length; i++)
		check(at[i] == h->original[i], 1);
	jump(h->entry, h->stub);
	return 0;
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

static unsigned int run(fwcall *f)
{
	static const uint32_t none[5];

	return f(none);
}

#define SETTING(id) (fw_camera_info_get(id) & 0xFFFF)
#define PENDING(id) (*(volatile uint32_t *)(0x60455498u + 4 * (id)))
#define DEPTH (*(volatile uint32_t *)0x6038F5B4u)
#define SCREEN(s) ((volatile uint32_t *)(0x6F4A5F5Cu + 24 * (s)))
enum { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_OK, KEY_MENU, KEY_HALF, KEY_END };

static uint8_t app[0x400] __attribute__((aligned(4)));
static const uint8_t *script;	/* the keys of the page that is run */
static void (*look)(unsigned int step, unsigned int state, unsigned int setting);

/* What the camera draws for the rows of the open page, by its own function (FUN_6f394ee6), from the record of the page's element. */
static uint16_t drawn[16];
static unsigned int drawn_n;

void page_draws(unsigned int layer, unsigned int element)
{
	(void)layer;
	if (drawn_n < 16)
		drawn[drawn_n++] = (uint16_t)element;
}

static void draw_rows(unsigned int element)
{
	drawn_n = 0;
	call_key(0x6F394EE6, (void *)(oly_rd32(0x6F487FF0u + 4 * element) + 24));
}

/* The keys of an open page. */
int page_keys(void)
{
	uint32_t top = oly_rd32(0x60458464u + 4 * (DEPTH - 1)), states = oly_rd32(top);

	run(call_page_enter);
	run(call_page_note);
	for (unsigned int i = 0;; i++) {
		unsigned int state = oly_rd16(top + 12), key = script[i], next;
		uint32_t map = oly_rd32(oly_rd32(0x60452C14u) + 0x28), place = oly_rd32(map + 4 * state);
		uint32_t group = oly_rd32(oly_rd32(0x60452C14u));
		uint32_t at, handler;

		check(state && state < 13, 2);
		if (look)
			look(i, state, oly_rd16(oly_rd32(group + 4) + 2 * ((place >> 8 & 0xFF) - 1)) | (place & 0xFF) << 16);
		if (key == KEY_END || key == KEY_HALF)
			return key == KEY_HALF ? 1 : 2;		/* 1: left without a choice */
		at = states + 4 * (13 * state + 2 * key);
		next = oly_rd16(at);
		handler = oly_rd32(at + 4);
		if (handler) {
			unsigned int r = call_key(handler, app);

			if (r == 2)		/* the page is left */
				return 2;
			check(!r, 3);
		}
		if (next != 0xFFFF)
			*(volatile uint16_t *)(top + 12) = (uint16_t)next;
	}
}

/* Setting 175 stands for several: a value is a row of 16 words, one for each (0x6F4A9770), in the order of the codes. */
static const uint32_t *picture(unsigned int v)
{
	const uint32_t *code = (const uint32_t *)oly_rd32(0x6F4D4954u + 8);
	unsigned int i = 0;

	while (code[i] != v)
		i++;
	return (const uint32_t *)oly_rd32(0x6F4D4954u + 4) + 16 * i;
}

static const uint16_t *parts(void)
{
	const uint16_t *p = (const uint16_t *)0x6F4A9770u;

	while (*p != 175)
		p += 17;
	return p + 1;
}

static void cursor(unsigned int v)
{
	for (unsigned int i = 0; parts()[i] != 2000; i++)
		PENDING(parts()[i]) = picture(v)[i];
}

/* The page of picture mode v, under the cursor of the list, with these keys. */
static unsigned int page(unsigned int v, const uint8_t *keys)
{
	const uint32_t r[5] = { (uint32_t)app, 0, 175, 5, 0x2000085 };

	*(volatile uint32_t *)0x60454888 = 4;	/* places for open pages: what stub_keys replaces would give them back */
	run(call_copies);		/* the list was opened */
	cursor(v);			/* and the cursor moved */
	script = keys;
	return call_page_run(r);
}

static const uint8_t value_of[4] = { 0, 1, 2, 5 };	/* the menu's numbers */
static const uint8_t screen_of[4] = { 11, 12, 13, 15 };
static const uint16_t element_of[4] = { 1426, 1433, 1440, 1882 };	/* what draws each page */
static const uint16_t first_drawn[4] = { 1427, 1434, 1441, 1883 };
static uint8_t want_look[4], want_grain[4];

/* Every mode has what it should; the rows show the current one's. */
static void all(int n)
{
	for (unsigned int m = 0; m < 4; m++)
		check(fl_row_of[m] == want_look[m] && fl_grain_of[m] == want_grain[m], n + (int)m);
	check(!fl_paged && SETTING(266) == want_look[1] && SETTING(89) == want_grain[1] && SETTING(175) == 2, n + 4);
}

static uint16_t seen[16];
static uint8_t seen_list[16];
static uint32_t seen_look, seen_grain;

static void note(unsigned int step, unsigned int state, unsigned int setting)
{
	(void)state;
	if (step < 16) {
		seen[step] = (uint16_t)setting;
		seen_list[step] = (uint8_t)(setting >> 16);
	}
	if (!step) {
		seen_look = SETTING(266) | PENDING(266) << 16;
		seen_grain = SETTING(89) | PENDING(89) << 16;
		if (fl_paged)		/* the menu's second copy */
			check(oly_rd32(FL_MENU_COPY2 + 4 * 266) == SETTING(266) && oly_rd32(FL_MENU_COPY2 + 4 * 89) == SETTING(89), 29);
	}
}

static unsigned int draws_page;

static void note_draw(unsigned int step, unsigned int state, unsigned int setting)
{
	(void)step, (void)state, (void)setting;
	draw_rows(element_of[draws_page]);
}

static unsigned int other;

static void note_other(unsigned int step, unsigned int state, unsigned int setting)
{
	(void)step, (void)state, (void)setting;
	draw_rows(other);
}

static uint32_t step_look[32];

static void note_values(unsigned int step, unsigned int state, unsigned int setting)
{
	(void)state, (void)setting;
	if (step < 32)
		step_look[step] = PENDING(266);
}

static const uint16_t *record(unsigned int element, unsigned int k)
{
	return (const uint16_t *)oly_rd32(0x6F487FF0u + 4 * element) + 12 * k;
}

/* The text with this number in an element, in both languages: true if it reads so. */
static bool reads(unsigned int gui, const char *want)
{
	for (unsigned int t = 0; t < 2; t++) {
		const volatile uint16_t *r = (const volatile uint16_t *)oly_rd32((t ? 0xAFF3A9F4u : 0xAFEBF29Cu) + 16 * (gui - 58));
		unsigned int n = 0;

		for (; want[n]; n++)
			if (r[2 + n] != (uint8_t)want[n])
				return false;
		if (r[0] != n || r[1] != 1 || r[2 + n])
			return false;
	}
	return true;
}

static uint16_t image_popup[40][12];

void harness_main(void)
{
	static const uint8_t none[] = { KEY_END };
	static const uint8_t rows[] = { KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_UP, KEY_UP, KEY_RIGHT, KEY_LEFT, KEY_END };
	static const uint16_t first_row[4] = { 183, 186, 189, 283 };
	static const uint8_t to_look[] = { KEY_DOWN, KEY_DOWN, KEY_DOWN };
	uint8_t keys[64];
	unsigned int k;

	nothing(0x6F1A7B5B, 0, 0);		/* the kernel is not there: which task asks, */
	nothing(0x6F1A2D36, 0x20, 12);		/* task switching off */
	nothing(0x6F1A2E18, 0x20, 12);		/* and on */
	nothing(0x6F1A3070, 0x20, 4);		/* its number */
	nothing(0x6F2A3B31, 0, 0);		/* a word of the small block, which a chip of its own keeps */
	nothing(0x6F2A3E45, 0x80, 8);		/* the cache, which is not there either */
	nothing(0x6F1908CF, 0, 0);		/* a character of debug text */
	nothing(0x6F1E3463, 0xF0, 0x2C);	/* error log */
	nothing(0x6F3851BE, 0xF0, 0x18);	/* is this row grey? no */
	nothing(0x6F3BF4AF, 0xF0, 0x48);	/* what one setting rules out of another: nothing */
	nothing(0x6F3C8EA5, 0, 4);		/* tells the rest of the camera of a change */
	nothing(0x6F40CF20, 0xC0, 12);		/* the display's mode for a page */
	nothing(0x6F40CF55, 0, 4);
	jump(0x6F401BD4, (uint32_t)stub_keys);
	jump(0x6F3C6CAF, (uint32_t)stub_draw);
	nothing(0x6F38A5FE, 0, 0);		/* keeps the place for the next thing drawn */
	run(call_settings);
	run(call_lists);
	fw_camera_info_set(175, (uint32_t)picture(1));	/* as the menu does */
	check(SETTING(175) == 2, 4);	/* Natural, as it is stored */

	/* the camera's own page, run by this harness: three rows, a list of numbers */
	look = note;
	check(page(0, (const uint8_t[]){ KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_END }) == 2 && !DEPTH, 5);
	check(seen[0] == 183 && seen[1] == 184 && seen[2] == 185 && seen[3] == 183, 6);
	check(!SETTING(183), 7);
	page(0, (const uint8_t[]){ KEY_RIGHT, KEY_UP, KEY_OK, KEY_MENU });
	check((SETTING(183) & 0xFF) == 1 && seen_list[1] == 1 && !seen_list[3], 8);

	/* and as the camera draws it */
	look = note_draw;
	page(0, none);
	check(drawn_n == 3 && drawn[0] == 1427 && drawn[1] == 1429 && drawn[2] == 1431, 120);

	for (k = 0; k < 40; k++)
		for (unsigned int i = 0; i < 12; i++)
			image_popup[k][i] = record(590, 0)[12 * k + i];

	/* main.c's start, without what needs more of the camera */
	fl_has_row = oly_rd16(FL_MENU_COUNT) == FL_MENU_N && oly_rd16(FL_GRAIN_COUNT) == FL_GRAIN_N;
	check(fl_has_row, 9);
	fl_looks_load();
#if LOOKS < 25
	static int32_t *const slot[8] = { &fl_slot1, &fl_slot2, &fl_slot3, &fl_slot4, &fl_slot5, &fl_slot6, &fl_slot7, &fl_slot8 };
	static const uint8_t with[8] = { 1, 8, 22, 3, 5, 12, 13, 24 };

	for (k = 0; k < LOOKS; k++)
		*slot[k] = with[k];
#endif
	fl_list_make();
	check(fl_list_n == LOOKS + 1, 10);
	fl_choices_load();
	check(fl_kept_state == KEPT_NONE, 11);
	check(!oly_hook_install(&oly_hook_camera_info_set), 12);

	/* a table that is not as expected, or no hook: nothing changes */
	SCREEN(13)[5] = 0;
	check(fl_pages_start() == PAGES_ETABLE && SCREEN(11)[0] == 7 && fl_rows_n == 9, 13);
	SCREEN(13)[5] = 1;
	*(volatile uint32_t *)(0x6F487FF0 + 4 * 4001) += 4;
	check(fl_pages_start() == PAGES_ETABLE, 14);
	*(volatile uint32_t *)(0x6F487FF0 + 4 * 4001) -= 4;
	*(volatile uint16_t *)0x6F48F4F2 = 7;
	check(fl_pages_start() == PAGES_ETABLE && oly_rd16(0x6F48F486) == 2000, 122);
	*(volatile uint16_t *)0x6F48F4F2 = 2000;
	refuse = true;
	check(fl_pages_start() == OLY_HOOK_EBYTES && SCREEN(11)[0] == 7 && oly_rd16(FL_MENU_COUNT) == 9 && !pages_names(), 15);
	refuse = false;
	check(!fl_pages_start() && fl_rows_n == LOOKS + 1 && oly_rd16(FL_MENU_COUNT) == LOOKS + 1, 16);
	check(pages_names() == 2, 17);
	fl_mode_read();

	/* the pop-up and the row's values: the image's own, for eight; every name in both languages */
	const unsigned int n = LOOKS + 1;

	check(record(590, 0)[0] == 21 && record(590, 0)[1] == 941 && reads(record(590, 1)[1], "FILM LOOK"), 18);
	for (k = 0; k < n; k++) {
		const uint16_t *a = record(590, 2 + k), *b = record(590, 2 + n + k), *t = record(590, 2 + 2 * n + k);
		const uint32_t *shown = (const uint32_t *)oly_rd32(0x6F48EAB8 + 4) + 3 * k;
		const char *name = k ? fl_tab[fl_list[k]].menu : "OFF";

		check(a[3] == 38 + 32 * (k % 5) && a[4] == k && a[6] == 5 && b[3] == a[3] && b[4] == k, 19);
		check(t[3] == 54 + 32 * (k % 5) && t[6] == k && reads(t[4], name), 20);
		check(shown[1] == k && record(shown[2] & 0xFFFF, 0)[4] == t[4] && !record(shown[2] & 0xFFFF, 1)[0], 21);
		check(((const uint8_t *)oly_rd32(0x6F4D578C + 4))[k] == k, 22);
	}
	check(record(590, 2 + 3 * n)[1] == 1112 && !record(590, 3 + 3 * n)[0] && oly_rd32(0x6F48EAB8 + 8) == n, 23);
#if LOOKS == 8
	/* the places and numbers are those of the image's own pop-up, whose style is the other menu's (the last two words) */
	for (k = 2; k < 29; k++)
		for (unsigned int i = 0; i < 10; i++)
			check(record(590, k)[i] == image_popup[k][i], 24);
#endif
	/* both rows, their values and pop-ups look as the camera's on such a page: GRADATION's row, PICTURE MODE's list */
	static const uint16_t own[2][6] = { { 589, 591, 590, 266, 305 + 58, 1236 }, { 263, 264, 265, 89, 304 + 58, 3992 } };
	for (unsigned int s = 0; s < 2; s++) {
		const uint16_t *o = own[s];
		unsigned int count = s ? 4 : n;

		for (unsigned int i = 0; i < 12; i++) {
			for (k = 0; k < 5; k++)
				check(record(o[0], k)[i] == (k == 1 && i == 4 ? o[4] : k == 2 && i == 4 ? o[1] : k == 2 && i == 5 ? o[2] :
				      record(1903, k)[i] == 289 ? o[3] : record(1903, k)[i]), 26);
			for (k = 0; k < 4; k++)
				check(record(o[1], k)[i] == (record(1908, k)[i] == 289 ? o[3] : record(1908, k)[i]), 27);
			check(i == 4 || record(o[5], 0)[i] == (i == 6 ? o[3] : record(1909, 0)[i]), 28);
			for (k = 0; k < 3 * count; k++)
				check(i == 4 || i == 6 || record(o[2], 2 + k)[i] == record(1890, 2 + k / count * 6 + k % count % 5)[i], 116);
		}
		check(record(o[2], 1)[1] == o[4] && record(o[2], 2 + 3 * count)[1] == 1112 && !record(o[2], 3 + 3 * count)[0], 117);
	}
	for (k = 0; k < 4; k++)
		check(record(265, 10 + k)[4] == record(3992 + k, 0)[4] && record(265, 10 + k)[6] == k && record(265, 2 + k)[4] == k, 118);
	check(reads(record(263, 1)[4], "FILM GRAIN") && record(3992, 0)[4] == 103 + 58 && record(3995, 0)[4] == 324 + 58, 119);
	/* the camera loads its texts anew: the names come back */
	*(volatile uint32_t *)(0xAFEBF29C + 16 * 295) = oly_rd32(0xAFEBF29C + 16 * 305);
	check(!reads(295 + 58, fl_tab[fl_list[1]].menu) && pages_names() == 2 && reads(295 + 58, fl_tab[fl_list[1]].menu), 25);

	/* a look and grain of its own for each mode; Natural is set in the camera */
	for (unsigned int m = 0; m < 4; m++) {
		want_look[m] = (uint8_t)((m + 1) % n);
		want_grain[m] = (uint8_t)(3 - m);
		fl_choose_look(m, want_look[m]);
		fl_choose_grain(m, want_grain[m]);
	}
	fl_mode_read();
	all(30);

	for (unsigned int m = 0; m < 4; m++) {
		uint32_t last = SCREEN(screen_of[m])[2];

		/* five rows, down round, up again, a list and back; every way out leaves all four as they are */
		look = note;
		check(page(value_of[m], rows) == 2 && !DEPTH, 40);
		check(seen[0] == first_row[m] && seen[1] == first_row[m] + 1 && seen[2] == first_row[m] + 2 && seen[3] == 266 &&
		      seen[4] == 89 && seen[5] == first_row[m] && seen[6] == 89 && seen[7] == 266, 41);
		check(seen[8] == 266 && seen_list[8] == 1 && seen[9] == 266 && !seen_list[9] && !seen_list[7], 42);
		check(seen_look == (want_look[m] | (uint32_t)want_look[m] << 16) &&
		      seen_grain == (want_grain[m] | (uint32_t)want_grain[m] << 16), 43);	/* the page shows its own mode's */
		for (unsigned int s = 0; s < 11; s++)
			check(oly_rd32(last + 4 * (13 * s + 12)) == oly_rd32(last + 48), 44);
		all(45);
		page(value_of[m], none);
		all(50);
		page(value_of[m], (const uint8_t[]){ KEY_OK });
		all(55);
		page(value_of[m], (const uint8_t[]){ KEY_MENU });
		all(60);
		check(page(value_of[m], (const uint8_t[]){ KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_HALF }) == 1, 65);
		all(66);

		/* the camera draws all five, the page's own first, whichever row the cursor is on */
		look = note_draw;
		draws_page = m;
		for (k = 0; k < 5; k++) {
			for (unsigned int i = 0; i < k; i++)
				keys[i] = KEY_DOWN;
			keys[k] = KEY_END;
			page(value_of[m], keys);
			check(drawn_n == 5 && drawn[0] == first_drawn[m] && drawn[3] == 589 && drawn[4] == 263, 121);
		}

		/* the list, once round: each value under the cursor, and nothing chosen by moving or by going back */
		for (k = 0; k < 3; k++)
			keys[k] = to_look[k];
		keys[k++] = KEY_RIGHT;
		for (unsigned int i = 0; i < n; i++)
			keys[k++] = KEY_DOWN;
		keys[k++] = KEY_LEFT;
		keys[k++] = KEY_OK;
		look = note_values;
		page(value_of[m], keys);
		for (unsigned int i = 0; i <= n && 4 + i < 32; i++)
			check(step_look[4 + i] == (want_look[m] + i) % n, 71);
		all(72);
		/* half-pressed with the list open */
		keys[k - 2] = KEY_HALF;
		page(value_of[m], keys);
		all(77);

		/* the look three further, chosen; then up to the last one; the grain; each in its own mode only */
		look = 0;
		k = 4;
		keys[k++] = KEY_DOWN;
		keys[k++] = KEY_DOWN;
		keys[k++] = KEY_DOWN;
		keys[k++] = KEY_OK;
		keys[k] = KEY_OK;
		page(value_of[m], keys);
		want_look[m] = (uint8_t)((want_look[m] + 3) % n);
		all(82);
		for (k = 4; k < 4 + want_look[m] + 1u; k++)
			keys[k] = KEY_UP;
		keys[k++] = KEY_OK;
		keys[k] = KEY_MENU;
		page(value_of[m], keys);
		want_look[m] = (uint8_t)(n - 1);
		all(87);
		page(value_of[m], (const uint8_t[]){ KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_OK, KEY_MENU });
		want_grain[m] = (uint8_t)((want_grain[m] + 1) % 4);
		all(92);
		/* the camera's own row still works, and is no choice of ours */
		page(value_of[m], (const uint8_t[]){ KEY_RIGHT, KEY_DOWN, KEY_OK, KEY_OK });
		all(97);
	}
	check((SETTING(183) & 0xFF) == 0 && (SETTING(186) & 0xFF) == 0xFF && (SETTING(283) & 0xFF) == 0xFF, 102);

	/* a page that is not ours: Monotone's, as before */
	look = note;
	page(3, (const uint8_t[]){ KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_OK });
	check(seen[0] == 192 && seen[3] == 195 && seen[4] == 192, 103);
	all(104);
	/* it and i-Enhance's are drawn as before too, and nothing for a row that no list has */
	look = note_other;
	other = 1447;
	page(3, none);
	check(drawn_n == 4 && drawn[0] == 1448 && drawn[1] == 1450 && drawn[2] == 1452 && drawn[3] == 1454, 123);
	other = 2817;
	page(7, none);
	check(drawn_n == 4 && drawn[0] == 2818 && drawn[1] == 2821 && drawn[2] == 2824 && drawn[3] == 2827, 124);
	other = 1899;		/* Custom's list has none of i-Enhance's rows */
	page(7, none);
	check(drawn_n == 4 && !drawn[0] && !drawn[3], 126);

	/* kept, by the camera's own block */
	uint32_t kept[KEPT_MODES];

	check(kept_load(kept) == KEPT_FOUND, 109);
	for (unsigned int m = 0; m < 4; m++)
		check(kept[m] == KEPT_WORD(want_look[m] ? kept_id(fl_tab[fl_list[want_look[m]]].id) : 0, want_grain[m]), 110);
	check(0, 0);
}
