/*
 * The XZ-1's menu screens, drawn by the camera's own code in the GDB simulator (tests/xz1_screens.py).
 *
 * The GUI is started as the camera's GUI task starts it (FUN_6f0a640e): its heaps, its queue of events, the language's texts, font
 * and pictures, its window manager. Then plugin/xzlook/menu.c adds its rows, the menu fills a page, and the page's own dialog is made
 * and painted. What is replaced: the operating system (locks, tasks), the settings, the flash, the display's switching, and the one
 * routine that every drawing ends in (0x6F055E01). That one's requests are kept and go to standard output; the script does them.
 *
 * PAGE, ROW: the page (0x2A Vivid to 0x2D Portrait) and its row with the cursor. LOOK, GRAIN: what the page has. LIST: the look that
 * the cursor of the open Film Look list is moved to, or -1 for the page alone. LANGUAGE: the camera's number for it.
 */
#include <oly.h>

#include "camera.h"		/* made by the script: CALL_<address>, REPLACE_<address> (address, registers, frame), SYSTEM_CALLS */
#include "menu.h"
#include "../filmlook/film_looks.h"

#define FLASH_AT 0x410E0020u	/* where block 1 of the image is in the camera's flash, and where it is here */
#define BLOCK 0x90000000u
#define NEW 0x9B000000u		/* memory for "new", the drawing's work, and the requests */
#define WORK 0x9C000000u
#define LOG 0x9E000000u
#define REQUEST 0x80u
#define SCREENS 0xC0000000u	/* + 1 MB * number: the frame buffers, never touched */
#define DIALOG_PAGE 0x19u	/* the dialog of a menu page */
#define SETTINGS_TABLE 0x6F43866Cu
#define LANGUAGE_SETTING 0x3F4u
#define GRADATION_SETTING 0x204u	/* + 0 to 3: each page's */

uint32_t camera(uint32_t at, const uint32_t *r);
void stand_in(void);
uint32_t camera_a0, stand_in_r[5], stand_in_back;

typedef uint32_t stand_in_fn(const uint32_t *r);	/* a0, a1, d0, d1; returned in D0 and A0 */
static stand_in_fn *stand_ins[96];
static uint8_t code[96][64] __attribute__((aligned(4)));
static uint32_t n_stand_ins, n_requests, n_loads, loads[16][3];

static uint32_t look = LOOK, grain = GRAIN;
unsigned int menu_look(unsigned int m) { return m == PAGE - 0x2A ? look : 0; }
void menu_look_set(unsigned int m, unsigned int v) { if (m == PAGE - 0x2A) look = v; }
unsigned int menu_grain(unsigned int m) { (void)m; return grain; }
void menu_grain_set(unsigned int m, unsigned int v) { (void)m; grain = v; }
const char *menu_label(unsigned int n) { return n == 5 ? "Kodachrome" : main_film_labels[n]; }	/* as main.c */

void plugin_main(uint32_t base, uint32_t size) { (void)base, (void)size; }

static uint32_t r32(uint32_t a) { return *(volatile uint32_t *)a; }
static void w32(uint32_t a, uint32_t v) { *(volatile uint32_t *)a = v; }

static void quit(unsigned int n)
{
	__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

static void check(bool ok, unsigned int n)
{
	if (!ok)
		quit(n);
}

static void put(const volatile void *at, uint32_t n)
{
	register uint32_t d0 __asm__("d0") = 5, d1 __asm__("d1") = 1;

	__asm__ volatile("add -20,sp\n\tmov %2,(12,sp)\n\tmov %3,(16,sp)\n\tsyscall\n\tadd 20,sp"
			 : "+d"(d0) : "d"(d1), "a"(at), "a"(n) : "memory");
}

#define RUN(at, ...) camera(at, (const uint32_t[8]){ __VA_ARGS__ })

static uint8_t *word(uint8_t *p, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		*p++ = (uint8_t)(v >> 8 * i);
	return p;
}

static uint8_t *op(uint8_t *p, uint8_t code0, uint8_t code1, uint32_t v)
{
	*p++ = code0;
	*p++ = code1;
	return word(p, v);
}

static void jump(uint32_t at, uint32_t to)
{
	*(volatile uint8_t *)at = 0xDC;
	word((uint8_t *)at + 1, to - at);
}

/* The camera's function at this address is f from now on, for a CALL with these registers and this frame (both 0: for a CALLS).
   Returns where its new code is. */
static uint32_t replace(uint32_t at, uint32_t regs, uint32_t frame, stand_in_fn *f)
{
	uint32_t n = n_stand_ins++;
	uint8_t *p = code[n], *back;

	stand_ins[n] = f;
	p = op(p, 0xFC, 0x80, (uint32_t)&stand_in_r[0]);	/* mov a0,(stand_in_r) */
	p = op(p, 0xFC, 0x84, (uint32_t)&stand_in_r[1]);	/* mov a1, */
	p = op(p, 0xFC, 0x81, (uint32_t)&stand_in_r[2]);	/* mov d0, */
	p = op(p, 0xFC, 0x85, (uint32_t)&stand_in_r[3]);	/* mov d1, */
	back = p;
	p = op(p, 0xFC, 0xDC, 0);				/* mov way back,a0 */
	p = op(p, 0xFC, 0x80, (uint32_t)&stand_in_back);	/* mov a0,(stand_in_back) */
	p = op(p, 0xFC, 0xDD, n);				/* mov n,a1 */
	jump((uint32_t)p, (uint32_t)stand_in);
	p += 5;
	op(back, 0xFC, 0xDC, (uint32_t)p);
	*p++ = 0xDF;						/* ret [regs],frame */
	*p++ = (uint8_t)regs;
	*p++ = (uint8_t)frame;
	if (at)
		jump(at, (uint32_t)code[n]);
	return (uint32_t)code[n];
}

uint32_t stand_in_run(uint32_t n)
{
	uint32_t r[5], back = stand_in_back, v;	/* one may come while another runs */

	memcpy(r, stand_in_r, sizeof(r));
	v = stand_ins[n](r);
	stand_in_back = back;
	return v;
}

int __wrap_oly_hook_install(struct oly_hook *h)
{
	for (int i = 0; i < h->length; i++)
		check(((const volatile uint8_t *)h->entry)[i] == h->original[i], 3);
	jump(h->entry, h->stub);
	return 0;
}

static uint32_t none(const uint32_t *r) { (void)r; return 0; }
static uint32_t one(const uint32_t *r) { (void)r; return 1; }
static uint32_t first(const uint32_t *r) { return r[0]; }

/* a lock, a task, a buffer: its number goes where A0 points */
static uint32_t numbered(const uint32_t *r)
{
	static uint32_t n;

	w32(r[0], ++n);
	return 0;
}

static uint32_t new(const uint32_t *r)
{
	static uint32_t at = NEW;
	uint32_t a = at;

	at += (r[2] + 31) & ~15u;
	return a;
}

static uint32_t work(const uint32_t *r)
{
	static uint32_t at = WORK;

	(void)r;
	check(at < LOG, 4);
	return at += 1024;
}

static uint32_t buffer_number;
static uint32_t buffer(const uint32_t *r) { *(volatile uint16_t *)r[0] = (uint16_t)++buffer_number; return 0; }
static uint32_t buffer_at(const uint32_t *r) { return SCREENS + ((r[2] & 15) << 20); }

/* to A0 from flash address A1, D0 bytes; other parts of the flash than block 1 are not needed */
static uint32_t flash(const uint32_t *r)
{
	uint32_t skip = r[1] < FLASH_AT ? FLASH_AT - r[1] : 0;

	if (r[1] + 0x20 < FLASH_AT || r[1] >= FLASH_AT + BLOCK_SIZE)
		return 0;
	check(n_loads < 16 && r[1] + r[2] <= FLASH_AT + BLOCK_SIZE, 5);
	memcpy((void *)(r[0] + skip), (const void *)(BLOCK + r[1] + skip - FLASH_AT), r[2] - skip);
	loads[n_loads][0] = r[0], loads[n_loads][1] = r[1] - FLASH_AT, loads[n_loads++][2] = r[2];
	return 0;
}

static uint32_t request(const uint32_t *r)
{
	memcpy((void *)(LOG + REQUEST * n_requests++), (const void *)r[0], REQUEST);
	return 0;
}

/* the settings object: each setting is 0 (Contrast and the like: +-0), but these */
static uint32_t setting(const uint32_t *r)
{
	uint32_t id = r[2] & 0xFFFF;

	w32(r[1], id == LANGUAGE_SETTING ? LANGUAGE : id - GRADATION_SETTING < 4 ? GRADATION : 0);
	return 0;
}

/* its texts, font and pictures: D0 = which, D1 = kind */
static uint32_t resource(const uint32_t *r)
{
	static const uint8_t kind[3] = { 0, 11, 12 };

	check(r[3] < 3, 6);
	RUN(CALL_6ede57eb, 0, 0, r[2] & 0xFFFF, kind[r[3]]);
	return camera_a0;
}

static void stand_ins_start(void)
{
	static const uint32_t nothing[][3] = {	/* locks, tasks, timers; the display; traces; the picture behind the menu; the keys' sound */
		{ REPLACE_6f193d26 }, { REPLACE_6f16302f }, { REPLACE_6f16303f }, { REPLACE_6f155c35 }, { REPLACE_6f155be2 },
		{ REPLACE_6f155c62 }, { REPLACE_6f155cb8 }, { REPLACE_6f155b35 }, { REPLACE_6f155c88 }, { REPLACE_6f155b9b },
		{ REPLACE_6f155bbb }, { REPLACE_6f155bf3 }, { REPLACE_6f155cdc }, { REPLACE_6f155baa }, { REPLACE_6f155b46 },
		{ REPLACE_6f155b68 }, { REPLACE_6f155c19 }, { REPLACE_6f155cc9 }, { REPLACE_6f155b79 }, { REPLACE_6f155c73 },
		{ REPLACE_6f15ea4b }, { REPLACE_6f372b14 }, { REPLACE_6f372b1c }, { REPLACE_6ed06eb1 }, { REPLACE_6f055cef },
		{ REPLACE_6f055dbc }, { REPLACE_6f055e5a }, { REPLACE_6f055eca }, { REPLACE_6ede3247 }, { REPLACE_6ede3226 },
		{ REPLACE_6f1a9c32 }, { REPLACE_6f1624e3 }, { REPLACE_6f150890 }, { REPLACE_6f15efbb }, { REPLACE_6f15f08a },
		{ REPLACE_6f1261df }, { REPLACE_6f12805a }, { REPLACE_6f141875 },
	};
	static const uint32_t system[][3] = { SYSTEM_CALLS };
	uint32_t get, other = replace(0, 0, 0, none);

	for (unsigned int i = 0; i < sizeof(nothing) / sizeof(nothing[0]); i++)
		replace(nothing[i][0], nothing[i][1], nothing[i][2], none);
	for (unsigned int i = 0; i < sizeof(system) / sizeof(system[0]); i++) {	/* some are 4 bytes long, so no jump */
		volatile uint8_t *p = (volatile uint8_t *)system[i][0];

		p[0] = 0x00, p[1] = 0xDF, p[2] = (uint8_t)system[i][1], p[3] = (uint8_t)system[i][2];	/* clr d0, ret */
	}
	replace(REPLACE_6f155bcc, numbered);
	replace(REPLACE_6f155c9d, numbered);
	replace(REPLACE_6f155b1d, numbered);
	replace(REPLACE_6f155c47, numbered);
	replace(REPLACE_6f0a0e4e, one);			/* the timer task */
	replace(REPLACE_6f15ea3f, one);
	replace(REPLACE_6f15de4c, first);
	replace(REPLACE_6f372b04, new);
	replace(REPLACE_6f372b0c, new);
	replace(REPLACE_6ed06ea2, work);
	replace(REPLACE_6ed4d2fd, buffer);
	replace(REPLACE_6ed4d416, buffer_at);
	replace(REPLACE_6ec9d3ec, flash);
	replace(REPLACE_6f055e01, request);

	static uint32_t settings[1] = { SETTINGS_TABLE }, else_table[80], elses[1] = { (uint32_t)else_table };
	for (unsigned int i = 0; i < 80; i++)
		else_table[i] = other;
	for (unsigned int i = 0; i < 16; i++)
		if (i != 5)
			w32(SETTINGS_TABLE + 4 * i, other);
	get = replace(0, 0, 0, setting);
	w32(SETTINGS_TABLE + 4 * 2, get);
	w32(SETTINGS_TABLE + 4 * 4, get);
	w32(SETTINGS_TABLE + 4 * 13, replace(0, 0, 0, resource));
	replace(MN_MAY, 0, 0, one);			/* "may be changed", at the address that menu.c asks */
	w32(0x6062C1A0, (uint32_t)settings);
	w32(0x6062C1A4, (uint32_t)elses);
}

static uint32_t manager;

/* the GUI task's loop, until its queue is empty */
static void events(void)
{
	static uint32_t event[8];

	for (unsigned int n = 0; *(volatile uint16_t *)0x609A5EDC != *(volatile uint16_t *)0x609A5EDE; n++) {
		check(n < 100 && (uint16_t)RUN(CALL_6f0a07b1, (uint32_t)event, 0, 0xFFFFFFFF), 7);
		if (event[0] && event[0] < 0x8000)
			RUN(r32(r32(manager) + 0x24C), manager, (uint32_t)event);
	}
}

static void gui_start(void)
{
	uint32_t table;

	RUN(CALL_6edda8f5, 0);					/* where the flash has the pictures and texts */
	check(RUN(CALL_6f0b7baa, 0x6F3BC280, 0, 0x12) == 0x12, 10);	/* from here on as FUN_6f0a640e */
	check(RUN(CALL_6f0a053f, 0) == 1, 11);
	check(RUN(CALL_6f13cea3, 0, 0, 0, 0) == 1, 12);
	check(RUN(CALL_6f0a1466, 0) == 1, 13);
	check(RUN(CALL_6f0a7d45, 0x60626DBC, 0, 0x4F) == 1, 14);
	RUN(CALL_6f1099bb, 0x60A14B0C);
	w32(0x60627340, 0x60A14B0C);
	RUN(CALL_6f1099d3, 0x60A14B0C);
	RUN(CALL_6f0a8729, 0, 0, 0xB3C);
	RUN(CALL_6f0ba5a6, camera_a0);
	manager = camera_a0;
	check(manager != 0, 15);
	RUN(CALL_6f0b876c, manager);
	table = r32(manager);
	RUN(r32(table + 0x8C), manager, 0x6F3BC234);
	RUN(r32(table + 0x94), manager);
	RUN(r32(table + 0x4C), manager, 0, 1);
	events();
}

void harness_main(void)
{
	static uint16_t selected[4] = { PAGE, 0, ROW };
	uint32_t menu, dialog;

	stand_ins_start();
	gui_start();
	static const int32_t slots[MENU_SLOTS] = { 1, 2, 3, 7, 5, 8, 12, 13, 19, 22, 24 };	/* as main.c */
	static const uint8_t own[MENU_MODES] = { 19, 0, 1, 2 };
	check(!menu_start(slots, own, MAIN_FILM_N), 20);
	RUN(CALL_6f13d14f, 0);
	menu = camera_a0;
	w32(0x60629CBC, menu);
	RUN(CALL_6f0a7da4, (uint32_t)selected, 0, 0x22, 6);	/* the page and its cursor, in the message store */
	RUN(CALL_6f13058b, menu);				/* the menu fills the page */
	check(RUN(CALL_6f0b96f6, manager, 0, DIALOG_PAGE) == 1, 21);
	dialog = r32(manager + 0x19C);
	events();
	if (LIST >= 0) {
		static uint8_t page[0xB4] __attribute__((aligned(4)));

		RUN(CALL_6f1294d9, (uint32_t)page);	/* as the OK key's 0x6F113853: the page's message says that a list is open */
		page[0xB1] = 1;
		RUN(CALL_6f1294e6, (uint32_t)page, 0, 1);
		*(volatile uint16_t *)0x6062B164 = MN_ID_LOOK + PAGE - 0x2A;
		check(RUN(CALL_6f12f823, menu, 0, 0xFF) == 1, 22);
		RUN(r32(r32(dialog) + 0x190), dialog);
		events();
		for (unsigned int n = 0; look != LIST; n++) {	/* the up key, until the cursor is there; each step sets the look */
			check(n < 16, 23);
			RUN(r32(r32(menu) + 8), menu, 1, 0, *(volatile uint8_t *)0x6062B178);
			events();
		}
	}
	put(&n_loads, 4);
	put(loads, 12 * n_loads);
	put((const void *)0x60994A19, 1024);			/* the 256-colour layer's palette: R, G, B, opacity to 15 */
	put(&n_requests, 4);
	put((const void *)LOG, REQUEST * n_requests);
	quit(0);
}
