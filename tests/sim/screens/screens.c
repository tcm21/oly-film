
/*
 * The E-P2's menu screens, drawn by the camera's own code (tests/ep2_screens.py; added to the first part of pages/harness.c).
 *
 * The GUI makes a screen of fills and picture copies, all through one routine (0x6F553BAF) that sets the drawing hardware up. That
 * routine is replaced by blit_note: each request is kept as it is, and goes to standard output with the palettes after each key.
 * The script does the copies.
 *
 * CUSTOM_MENU: the first page of Custom Menu instead, as camera test 44 read it from the camera, to compare.
 */
fwcall call_gui_start, call_screen;
void stub_blit(void);
void stub_heap(void);
void stub_area(void);

#define SHOT_LOG 0xAEC00000u
#define SHOT_REQUEST 0x78u
#define SHOT_MAGIC 0x544F4853u
#define SHOT_WRITE 5u			/* the simulator's system call */
#define SHOT_COLOURS 0x6F38DFD4u	/* sets the rows' colours, from a menu's element */
#define SHOT_SCREEN_CUSTOM 110u
#define SHOT_SCREEN_NATURAL 112u

uint32_t heap_at = 0xAED10000u;
static uint32_t shot_requests;
static unsigned int shot_screen = SHOT_SCREEN_NATURAL;

void blit_note(const uint32_t *r)
{
	volatile uint32_t *d = (volatile uint32_t *)(SHOT_LOG + SHOT_REQUEST * shot_requests++);

	for (unsigned int i = 0; i < SHOT_REQUEST / 4; i++)
		d[i] = r[i];
}

static void put(uint32_t at, uint32_t n)
{
	register uint32_t d0 __asm__("d0") = SHOT_WRITE, d1 __asm__("d1") = 1;

	__asm__ volatile("add -20,sp\n\tmov %2,(12,sp)\n\tmov %3,(16,sp)\n\tsyscall\n\tadd 20,sp"
			 : "+d"(d0) : "d"(d1), "a"(at), "a"(n) : "memory");
}

static void w32(uint32_t a, uint32_t v) { *(volatile uint32_t *)a = v; }
static void w16(uint32_t a, uint32_t v) { *(volatile uint16_t *)a = (uint16_t)v; }

/* The three layers' two buffers each, both free. */
static void layers(void)
{
	static const uint32_t bufs[3][2] = {
		{ 0xAF0B8C00, 0xAF10D200 }, { 0xAF010000, 0xAF064600 }, { 0xAEEBE800, 0xAEF67400 }
	};

	for (unsigned int l = 0; l < 3; l++) {
		uint32_t pool = 0x604707D8u + 16 * l, table = 0x603F7AD8u + 16 * l;

		w32(pool, 0x1101 + 0x100 * l), w32(pool + 4, 0x1102 + 0x100 * l);
		w16(pool + 8, 0), w16(pool + 10, 0), w16(pool + 12, 2), w16(pool + 14, 2);
		w32(table, bufs[l][0]), w32(table + 4, bufs[l][1]);
		w32(0x6038B1ACu + 4 * (0x11 + l), table);
	}
}

/* page()'s look: draws the open page and writes it out. */
static void shoot(unsigned int step, unsigned int state, unsigned int setting)
{
	const uint32_t r[5] = { (uint32_t)app, 0, shot_screen };
	static uint32_t head[4];
	uint32_t heap = heap_at;

	(void)state, (void)setting;
	shot_requests = 0;
	layers();
	for (unsigned int i = 0; i < 0xCC; i += 4)	/* what is on each layer: nothing */
		w32(0x60457174 + i, i % 0x44 == 0x40 ? 0xFFFF0000 : 0);
	w32(0x60457080, 0), w16(0x60457084, 0);
	call_screen(r);
	heap_at = heap;
	head[0] = SHOT_MAGIC, head[1] = step, head[2] = shot_requests;
	put((uint32_t)head, 16);
	put(0x60470368u, 64);		/* palette of the 16-colour layer: R, G, B, opacity */
	put(0x60470220u, 256);		/* what a value of a 256-colour picture is in its layer */
	put(0x604703A8u, 1024);		/* that layer's palette */
	put(SHOT_LOG, SHOT_REQUEST * shot_requests);
}

static void screens_start(void)
{
	layers();
	w32(0x6038D718, 0xAFE8FE40);			/* the language's texts */
	for (unsigned int i = 0; i < 34; i++)
		w32(0x6046FBA4 + 16 * i, i), w16(0x6046FBAC + 16 * i, 1);
	w16(0x60453ECC, 0), w16(0x60453ECE, 0), w16(0x60453ED0, 320), w16(0x60453ED2, 240);
	jump(0x6F553BAF, (uint32_t)stub_blit);
	jump(0x6F1BD4B3, (uint32_t)stub_heap);
	nothing(0x6F1BD4C3, 0, 4);
	jump(0x6F1BD513, (uint32_t)stub_area);
	nothing(0x6F1BD523, 0, 4);
	nothing(0x6F371DA4, 0xF0, 100);
	run(call_gui_start);
	/* as the menu before the page does it: record 6 of its element 34 */
	call_key(SHOT_COLOURS, (void *)(oly_rd32(0x6F487FF0u + 4 * 34) + 24 * 6));
}

#ifdef CUSTOM_MENU
static void shoot_custom(unsigned int step, unsigned int state, unsigned int setting)
{
	w16(oly_rd32(0x60458464u + 4 * (DEPTH - 1)) + 12, 9);	/* the cursor on the first row of page A */
	shoot(step, state, setting);
}
#endif

void harness_main(void)
{
	/* as pages/harness.c */
	nothing(0x6F1A7B5B, 0, 0);
	nothing(0x6F1A2D36, 0x20, 12);
	nothing(0x6F1A2E18, 0x20, 12);
	nothing(0x6F1A3070, 0x20, 4);
	nothing(0x6F2A3B31, 0, 0);
	nothing(0x6F2A3E45, 0x80, 8);
	nothing(0x6F1908CF, 0, 0);
	nothing(0x6F1E3463, 0xF0, 0x2C);
	nothing(0x6F3851BE, 0xF0, 0x18);
	nothing(0x6F3BF4AF, 0xF0, 0x48);
	nothing(0x6F3C8EA5, 0, 4);
	nothing(0x6F40CF20, 0xC0, 12);
	nothing(0x6F40CF55, 0, 4);
	jump(0x6F401BD4, (uint32_t)stub_keys);
	run(call_settings);
	run(call_lists);
	screens_start();
	fw_camera_info_set(175, (uint32_t)picture(1));		/* Natural */
#ifdef CUSTOM_MENU
	/* the settings the camera had in test 44 */
	fw_camera_info_set(258, 1), fw_camera_info_set(259, 2), fw_camera_info_set(119, 1), fw_camera_info_set(269, 1);
	w16(0x6F4EEDFC + 24 * 7, 5);		/* what page() opens: screen 5 in Natural's place */
	shot_screen = SHOT_SCREEN_CUSTOM;
	look = shoot_custom;
	page(1, (const uint8_t[]){ KEY_END });
#else
	fl_has_row = oly_rd16(FL_MENU_COUNT) == FL_MENU_N && oly_rd16(FL_GRAIN_COUNT) == FL_GRAIN_N;
	check(fl_has_row, 9);
	fl_looks_load();
	fl_list_make();
	check(fl_list_n == LOOKS + 1, 10);
	fl_choices_load();
	check(!oly_hook_install(&oly_hook_camera_info_set), 12);
	check(!fl_pages_start(), 16);
	check(pages_names() == 2, 17);
	fl_choose_look(1, 1), fl_choose_grain(1, 1);		/* Natural: the list's first look, LOW */
	fl_mode_read();
	look = shoot;
	page(1, (const uint8_t[]){ KEY_DOWN, KEY_DOWN, KEY_DOWN, KEY_RIGHT, KEY_END });
#endif
	check(0, 0);
}
