/* plugin/filmlook/preview.c in the GDB simulator, run by tests/test_preview.py: the task's turns, with stand-ins
   for the camera's raw frames, JPEG heap, ORF reading, develop and convert, and a photo in the display frame.
   Exit status 0, or the check's number. */
#include <oly.h>

#include "osdname.h"
#include "osdtext.h"
#include "preview.h"

#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define PICTURE_REG (*(volatile uint32_t *)0x9BE00028u)
#define USED ((volatile uint8_t *)0x603F7C84u)
#define RAW_COUNT (*(volatile uint8_t *)0x603F7968u)
#define CANCEL (*(volatile uint32_t *)0x60472FC8u)
#define MOUNTED (*(volatile uint16_t *)0x60415CF8u)
#define HEAP 0xAA53BAE0u
#define BLOCK 0x278C00u
#define FRAME(k) (0xADE1E400u + (k) * 0x3F4800u)
#define FILE_OBJ 0x603F1000u

static uint32_t dialog, allowed = 1, pick, live;
static uint32_t loads, develops, converts, takes, gives, finds, frees, adds, purges, held, sem;
static uint32_t raw_id = 4, find_none, find_bad, load_status, develop_status, convert_status, add_status, check_status, no_file;
static uint32_t after_load, after_develop, during_convert, new_pick, look;
static uint32_t turn, turned, turn_status;	/* the photo's EXIF orientation when the camera turns it */
static uint32_t posts, post[2], ok_held;
static uint32_t X, Y, W, H, DW, DH, at_frame;
enum { NOTHING, PICK, OK, GONE, REDRAW, LIVE };

static void check(int ok, int n)
{
	if (!ok)
		__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
}

/* main.c's and osdname.c's side */
bool fl_raw_allowed(void) { return allowed; }
unsigned int fl_raw_pick(void) { return pick; }
uint32_t fl_live_builds(void) { return live; }
unsigned int osdname_dialog_seen(void) { return dialog ? OSDNAME_DIALOG : 7; }

static volatile uint32_t *word(uint32_t frame, uint32_t x, uint32_t y)
{
	return (volatile uint32_t *)(frame + (y * 1920 + x) * 2);
}

static uint32_t photo(uint32_t x, uint32_t y)
{
	return 0x80000000u | y << 12 | x;
}

/* the camera's pass that puts the photo on screen, by way of the hook */
static uint32_t ctrl[40];
static void pass(uint32_t k, uint32_t flags)
{
	uint16_t *h = (uint16_t *)ctrl;

	for (int i = 0; i < 40; i++)
		ctrl[i] = 0;
	ctrl[0] = 0xA0AE1EE0u;
	ctrl[4] = FRAME(k);
	ctrl[0x34 / 4] = flags;
	h[0x48 / 2] = 1600;
	h[0x4A / 2] = 1200;
	h[0x4E / 2] = 1600;
	h[0x50 / 2] = 1200;
	h[0x70 / 2] = X;
	h[0x72 / 2] = Y;
	h[0x74 / 2] = W;
	h[0x76 / 2] = H;
	((uint8_t *)ctrl)[0x9B] = 23;
}

/* the camera's turn of a photo in memory, or its scaling to the same place (mode 0x17, other flags) */
static void turn_pass(uint32_t at, uint32_t how)
{
	uint32_t c[40] = { 0 };

	c[0] = 0xA0AE1EE0u;
	c[4] = at;
	c[0x34 / 4] = how == 8 ? 0x200 : how == 6 ? 0x100 : how == 3 ? 0x400 : 0x200000;
	((uint8_t *)c)[0x9B] = how == 8 || how == 6 ? 0x1D : 0x17;
	preview_note(c);
}

static void draw(uint32_t k)
{
	if (turn)
		turn_pass(0xA5000000u, turn);
	pass(k, 0);
	if (turn) {
		uint16_t *h = (uint16_t *)ctrl;

		ctrl[0] = 0xA5000000u;
		h[0x4E / 2] = W;		/* scaled for the screen before */
		h[0x50 / 2] = H;
	}
	preview_note(ctrl);
	for (uint32_t y = 0; y < 1080; y += y == 0 && Y > 1 ? Y - 1 : 1) {
		if (y > Y + H)
			break;
		for (uint32_t x = X ? X - 2 : 0; x <= X + W && x < 1920; x += 2)
			*word(FRAME(k), x, y) = photo(x, y);
	}
	at_frame = k;
	PICTURE_REG = FRAME(k) - 0x80000000u;
}

/* the key driver posts OK's press or release: 1 if the preview keeps it */
static int ok_key(uint32_t release)
{
	const uint32_t key[3] = { 0xC0DE0000u, 0x02000004u | release << 16, 0xC0DE0002u };

	return preview_hold(key, 55);
}

/* panel.c: a held key goes to the camera, only once nothing of its is with us */
void panel_post(const uint32_t key[3], unsigned int timeout)
{
	check(!held && !sem && timeout == 55 && posts < 2 && preview_busy(), 25);
	check(key[0] == 0xC0DE0000u && key[2] == 0xC0DE0002u, 26);
	post[posts++] = key[1];
}

static void event(uint32_t e)
{
	if (e == PICK)
		pick = new_pick;
	if (e == OK)
		ok_held = ok_key(0);
	if (e == GONE)
		dialog = 0;
	if (e == REDRAW)
		draw(at_frame);
	if (e == LIVE)
		live++;
}

/* the box in the frame: the photo (0) or the develop with a look; around it always the photo */
static int box(uint32_t want)
{
	uint32_t f = FRAME(at_frame);

	for (uint32_t y = Y ? Y - 1 : 0; y <= Y + H && y < 1080; y++)
		for (uint32_t x = X ? X - 2 : 0; x <= X + W && x < 1920; x += 2) {
			int in = x >= X && x < X + W && y >= Y && y < Y + H;

			if (*word(f, x, y) != (in && want ? want * 0x01010101u : photo(x, y)))
				return 0;
		}
	return 1;
}

unsigned int mock_raw_frame_take(unsigned int kind)
{
	check(kind == 5 && !sem && !(held & 1), 1);
	if (raw_id != 0xFF) {
		takes++;
		held |= 1;
	}
	return raw_id | 0xABCD0000u;		/* a u16: the rest is not its */
}

void mock_raw_frame_give(unsigned int id)
{
	check(id == raw_id && (held & 1), 2);
	gives++;
	held &= ~1u;
}

uint32_t mock_play_file(unsigned int list, unsigned int number)
{
	check(list == 0x12 && number == 77, 3);
	return no_file ? 0 : FILE_OBJ;
}

unsigned int mock_play_file_check(uint32_t file)
{
	check(file == FILE_OBJ, 4);
	return check_status;
}

unsigned int mock_play_number(void) { return 77; }

unsigned int mock_camera_info_get(unsigned int id)
{
	check(id == 34, 5);
	return 0x12;
}

unsigned int mock_raw_load(const uint32_t *r)
{
	check(r[0] == FILE_OBJ && r[1] == (6u | raw_id << 16) && held == 3 && preview_busy(), 6);
	loads++;
	TIMER -= 900000;
	event(after_load);
	return load_status;
}

unsigned int mock_image_buffer_add(unsigned short *id, uint32_t at)
{
	check(at == HEAP + 2 * BLOCK && !(held & 4), 7);
	if (add_status)
		return add_status;
	adds++;
	held |= 4;
	*id = 9;
	return 0;
}

unsigned int mock_image_buffer_remove(unsigned int id)
{
	check(id == 9 && (held & 4), 8);
	held &= ~4u;
	return 0;
}

unsigned int mock_raw_develop(const uint16_t *r)
{
	uint32_t c[40] = { 0 };

	check(*(const uint32_t *)r == raw_id && r[2] == 9 && held == 7, 9);
	check(r[3] == ((DW + 15) & ~15u) && r[4] == DH && r[5] == DW && r[6] == DH && r[7] == 1, 10);
	check(r[3] * r[4] * 2u <= BLOCK, 11);
	/* its pass, by way of the hooks: not a photo of the camera's, and the look belongs in it */
	c[0] = 0xA0AE1EE0u;
	c[4] = HEAP + 2 * BLOCK;
	((uint8_t *)c)[0x9B] = 4;
	check(preview_own(c) && !preview_convert(c), 12);
	preview_note(c);
	develops++;
	look = pick;
	TIMER -= 400000;
	event(after_develop);
	return develop_status;
}

unsigned int mock_image_turn(const uint32_t *r)
{
	const uint32_t *src = (const uint32_t *)r[0], *dst = (const uint32_t *)r[1];
	const uint16_t *s = (const uint16_t *)src, *d = (const uint16_t *)dst;
	uint32_t c[40] = { 0 }, side = turn != 3;

	check(turn && *(const uint8_t *)&r[3] == turn && held == 3 && r[2] == (uint32_t)&pv.cancel, 101);
	check(src[0] == HEAP + 2 * BLOCK && s[2] == 960 && s[3] == 720 && s[6] == 960 && s[7] == 720, 102);
	check(s[4] == 480 && s[5] == 360 && dst[0] == HEAP + 4 * BLOCK, 103);
	check(d[2] == (side ? 720 : 960) && d[3] == (side ? 960 : 720) && d[6] == d[2] && d[7] == d[3], 104);
	check(d[4] == d[2] / 2 && d[5] == d[3] / 2 && 720 * 960 * 2 <= BLOCK, 105);
	c[0] = src[0];
	c[4] = dst[0];
	c[0x34 / 4] = 0x100;
	((uint8_t *)c)[0x9B] = 0x1D;
	check(preview_own(c) && preview_convert(c), 106);
	preview_note(c);
	turned++;
	return turn_status;
}

unsigned int mock_image_convert(const uint32_t *src, const uint32_t *dst, unsigned int mono, uint32_t cancel)
{
	const uint16_t *s = (const uint16_t *)src, *d = (const uint16_t *)dst;
	uint32_t c[40] = { 0 };

	check(held == 3 && !mono && cancel == (uint32_t)&pv.cancel && !pv.cancel, 13);
	if (turn) {
		uint32_t w = turn == 3 ? 960 : 720, h = turn == 3 ? 720 : 960;

		check(turned == develops, 107);
		check(src[0] == HEAP + 4 * BLOCK && s[2] == w && s[3] == h && s[4] == w / 2 && s[5] == h / 2 &&
		      s[6] == w && s[7] == h, 14);
	} else {
		check(!turned, 107);
		check(src[0] == HEAP + 2 * BLOCK && s[2] == ((DW + 15) & ~15u) && s[3] == DH, 14);
		check(s[4] == DW / 2 && s[5] == DH / 2 && s[6] == DW && s[7] == DH, 15);
	}
	check(dst[0] == FRAME(at_frame) && d[2] == 1920 && d[3] == 1080, 16);
	check(d[4] == X + W / 2 && d[5] == Y + H / 2 && d[6] == W && d[7] == H, 17);
	c[0] = src[0];
	c[4] = dst[0];
	((uint8_t *)c)[0x9B] = 22;
	check(preview_own(c) && preview_convert(c), 18);
	preview_note(c);		/* not the camera's: must not count */
	converts++;
	for (uint32_t y = Y; y < Y + H; y++)
		for (uint32_t x = X; x < X + W; x += 2)
			*word(dst[0], x, y) = look * 0x01010101u;
	TIMER -= 30000;
	event(during_convert);
	return convert_status;
}

int mock_sem_wait(int id, int timeout)
{
	check(id == 16 && timeout == -1 && !sem, 19);
	sem = 1;
	return 0;
}

int mock_sem_signal(int id)
{
	check(id == 16 && sem, 20);
	sem = 0;
	return 0;
}

unsigned int mock_jpeg_heap_find(unsigned int bytes)
{
	check(sem && bytes == 3 * BLOCK && !(held & 2), 21);
	finds++;
	if (find_none)
		return 0;
	held |= 2;
	if (find_bad)
		return HEAP + 14 * BLOCK;	/* the third would be past the heap's end */
	for (int i = 2; i < 5; i++)
		USED[i] = 1;
	return HEAP + 2 * BLOCK;
}

void mock_jpeg_heap_free(unsigned int a)
{
	check(!sem && (held & 2) && !(held & 1) && a == HEAP + (find_bad ? 14 : 2) * BLOCK, 22);
	frees++;
	held &= ~2u;
	for (int i = 2; i < 5; i++)
		USED[i] = 0;
}

unsigned int mock_key_state(void) { return 1; }
void mock_dcache_purge_all(void) { purges++; }

void plugin_main(uint32_t load_base, uint32_t image_size);	/* the runtime links it; never called */
void plugin_main(uint32_t load_base, uint32_t image_size)
{
	(void)load_base;
	(void)image_size;
}

static void turns(int n)
{
	while (n--) {
		preview_tick();
		check(!sem && !(held & 4) && (preview_busy() || !(held || dialog)), 23);
	}
}

/* out of any dialog, everything given back; then the photo on screen, and the dialog */
static void fresh(uint32_t p)
{
	after_load = after_develop = during_convert = NOTHING;
	dialog = 0;
	turns(5);
	check(!held && takes - gives == 0 && !pv.buf && !pv.raw, 24);
	draw(2);
	posts = ok_held = turned = 0;
	loads = develops = converts = takes = gives = finds = frees = adds = purges = 0;
	pick = p;
	dialog = 1;
}

static void size(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t dw, uint32_t dh)
{
	X = x, Y = y, W = w, H = h, DW = dw, DH = dh;
}

/* nothing but the name: the photo stands, nothing is held, and it is not tried again */
static void refused(int n, uint32_t most_loads)
{
	uint32_t l, f;

	turns(1);
	l = loads;
	f = finds;
	check(!held && box(0) && pv.state == PV_SKIP && preview_status(), n);
	turns(4);
	pick++;
	turns(2);
	check(!held && loads == l && finds == f && loads <= most_loads && !converts, n);
}

void harness_main(void)
{
	TIMER = 0x100;
	*(volatile int16_t *)0x6F1AC6ECu = 16;
	MOUNTED = 1;
	RAW_COUNT = 1;
	*(volatile uint32_t *)(FILE_OBJ + 0x40) = 12000000;
	size(240, 60, 320, 240, 320, 240);

	/* no dialog, then a dialog with CURRENT: nothing is read */
	fresh(0);
	dialog = 0;
	pick = 3;
	turns(4);
	pick = 0;
	dialog = 1;
	turns(5);
	check(!loads && !finds && !takes && box(0), 30);

	/* a look, another, and CURRENT again: one load, a develop each */
	pick = 3;
	turns(1);
	check(loads == 1 && develops == 1 && converts == 1 && box(3) && held == 3, 31);
	turns(5);
	check(develops == 1 && converts == 1, 32);
	pick = 4;
	turns(2);
	check(loads == 1 && develops == 2 && box(4) && adds == 2, 33);
	pick = 0;
	turns(2);
	check(loads == 1 && develops == 3 && converts == 3, 34);
	check(pv.us[0] >= 900000 && pv.us[1] >= 400000 && pv.us[1] < 500000, 35);

	/* a turn or two without the dialog (it is being drawn) change nothing; then it is gone */
	pick = 5;
	turns(1);
	dialog = 0;
	turns(2);
	dialog = 1;
	turns(2);
	check(held == 3 && develops == 4 && box(5), 36);
	dialog = 0;
	turns(2);
	check(held == 3 && box(5), 37);
	turns(1);
	check(!held && gives == 1 && frees == 1 && box(0), 38);
	check(purges >= 4, 39);
	turns(5);
	check(finds == 1 && loads == 1, 40);

	/* the pick stays for the next dialog: shown at once */
	fresh(5);
	turns(1);
	check(loads == 1 && box(5), 41);

	/* OK: the camera gets it when all is given back and the photo is back; nothing more while the dialog goes */
	check(ok_key(0) && held == 3 && !posts, 42);
	check(ok_key(0) && ok_key(1), 42);			/* pressed again; its release */
	turns(1);
	check(!held && box(0) && gives == 1 && frees == 1, 43);
	check(posts == 2 && post[0] == 0x02000004u && post[1] == 0x02010004u, 43);
	/* from then on OK is the camera's, and no log goes to the card for 15 s after the dialog, for Execute runs */
	check(!ok_key(0) && !ok_key(1), 43);
	pick = 6;
	turns(4);
	check(loads == 1 && develops == 1 && !held && posts == 2, 44);
	dialog = 0;
	turns(3);
	TIMER -= 14000000;
	turns(1);
	check(preview_busy(), 44);
	TIMER -= 2000000;
	turns(1);
	check(!preview_busy(), 44);
	/* other keys, and OK with no dialog or before any look, are the camera's */
	static const uint32_t left[3] = { 0, 0x02000007u, 0 };
	fresh(5);
	turns(1);
	check(!preview_hold(left, 55), 44);
	/* the release after the press was passed on; MENU before that: dropped */
	check(ok_key(0), 44);
	turns(1);
	check(posts == 1 && !ok_key(1), 44);
	fresh(5);
	turns(1);
	check(ok_key(0), 44);
	dialog = 0;
	turns(1);
	check(!posts && !held, 44);
	dialog = 1;		/* a blink of it */
	turns(1);
	check(posts == 1, 44);
	fresh(5);
	turns(1);
	check(ok_key(0), 44);
	dialog = 0;
	turns(6);
	dialog = 1;
	turns(1);
	check(!posts && !ok_key(1), 44);
	fresh(0);
	turns(2);
	check(!ok_key(0), 44);
	pick = 3;		/* Execute runs: no load now */
	turns(3);
	check(!loads && !finds, 44);

	/* OK that opens the dialog does not stop it */
	fresh(2);
	dialog = 0;
	turns(1);
	check(!ok_key(0), 45);
	dialog = 1;
	turns(1);
	check(box(2), 45);

	/* OK, or live view, while it reads or develops: nothing is drawn */
	for (int k = 0; k < 4; k++) {
		fresh(3);
		*(k & 1 ? &after_develop : &after_load) = k & 2 ? LIVE : OK;
		turns(2);
		check(loads == 1 && develops == (uint32_t)(k & 1) && !converts && !held && box(0), 46);
		check(ok_held == !(k & 2) && posts == ok_held, 46);
	}
	/* the dialog goes while it reads */
	fresh(3);
	after_load = GONE;
	turns(4);
	check(!held && box(0), 47);

	/* another pick while it develops: that one is shown, the first never */
	fresh(3);
	after_develop = PICK;
	new_pick = 7;
	turns(1);
	check(develops == 1 && !converts && box(0), 48);
	turns(1);
	check(loads == 1 && develops == 2 && converts == 1 && box(7), 49);

	/* the dialog goes with another frame on screen, or the camera's own picture in ours: hands off */
	fresh(3);
	turns(1);
	PICTURE_REG = FRAME(1) - 0x80000000u;
	dialog = 0;
	turns(4);
	check(!held && box(3), 50);
	fresh(3);
	turns(1);
	pass(2, 0);
	preview_note(ctrl);
	dialog = 0;
	turns(4);
	check(!held && box(3), 51);
	/* live view is back before the dialog was missed */
	fresh(3);
	turns(1);
	live++;
	turns(1);
	check(!held && box(3), 52);

	/* the camera draws the photo again, there or in another frame: the look again, without another load */
	fresh(3);
	turns(1);
	draw(2);
	turns(1);
	check(loads == 1 && develops == 2 && box(3), 53);
	draw(1);
	turns(1);
	check(loads == 1 && develops == 3 && box(3), 54);
	dialog = 0;
	turns(3);
	check(!held && box(0), 55);
	/* while it develops */
	fresh(3);
	after_develop = REDRAW;
	turns(1);
	check(!converts && held == 3, 56);
	after_develop = NOTHING;
	turns(1);
	check(converts == 1 && box(3), 57);
	/* each time: given up */
	fresh(3);
	for (int k = 0; k < 10; k++) {
		turns(1);
		draw(2);
	}
	turns(1);
	check(!held && loads == 1 && converts < 8 && box(0) && pv.why == PV_REDRAWN, 58);
	/* with CURRENT picked, one redraw is one */
	fresh(3);
	turns(1);
	pick = 0;
	draw(2);
	turns(20);
	check(held == 3 && pv.redraws == 1 && develops == 1, 59);

	/* sizes: small with INFO, one row of pixels not even; larger than a block; pixels not square */
	size(0, 0, 480, 360, 480, 360);
	fresh(3);
	turns(1);
	check(box(3), 60);
	pick = 1;
	turns(1);
	check(ok_key(0), 60);
	turns(1);
	check(box(0) && develops == 2, 61);
	size(240, 0, 1440, 1080, 1280, 960);
	fresh(3);
	turns(1);
	check(box(3), 62);
	dialog = 0;
	turns(3);
	check(box(0) && !held, 63);
	size(100, 20, 632, 474, 632, 474);
	fresh(3);
	turns(1);
	check(box(3), 64);
	size(0, 0, 960, 540, 960, 720);
	fresh(3);
	turns(1);
	check(box(3), 65);
	size(240, 60, 320, 240, 320, 240);

	/* the display's rotation flags, and a source buffer larger than the photo, as playback has: drawn all the same */
	for (int k = 0; k < 3; k++) {
		uint16_t *h = (uint16_t *)ctrl;

		fresh(3);
		pass(2, k == 0 ? 0x18000 : k == 1 ? 0x48000 : 0x8000);
		h[0x48 / 2] = 2048;
		h[0x4A / 2] = 1536;
		preview_note(ctrl);
		check(!preview_status(), 69);
		turns(1);
		check(box(3) && !preview_status(), 69);
	}

	/* photos the camera shows turned: as on its screen (test 90), upside down, on a television; each put back */
	static const struct { uint16_t turn, x, y, w, h; } way[] = {
		{ 6, 210, 0, 540, 240 }, { 8, 210, 0, 540, 240 }, { 3, 0, 0, 960, 240 }, { 8, 550, 0, 810, 1080 },
	};
	for (int k = 0; k < 4; k++) {
		turn = way[k].turn;
		size(way[k].x, way[k].y, way[k].w, way[k].h, 960, 720);
		fresh(3);
		turns(1);
		check(turned == 1 && box(3), 108);
		pick = 4;
		turns(1);
		check(turned == 2 && loads == 1 && box(4), 108);
		dialog = 0;
		turns(3);
		check(!held && box(0), 109);
	}
	/* the turn fails: the photo stands */
	size(210, 0, 540, 240, 960, 720);
	turn = 6;
	fresh(3);
	turn_status = 0x2D10;
	refused(110, 1);
	turn_status = 0;
	/* upright 3:2 */
	size(240, 0, 480, 240, 960, 720);
	fresh(3);
	refused(111, 0);
	/* many other turned pictures since; the same place then holds one not turned */
	size(210, 0, 540, 240, 960, 720);
	fresh(3);
	for (uint32_t i = 0; i < 7; i++)
		turn_pass(0xA6000000u + i * 0x1000u, 8);
	preview_note(ctrl);
	turns(1);
	check(turned == 1 && box(3), 112);
	turn = 0;
	size(240, 60, 320, 240, 320, 240);
	fresh(3);
	turn_pass(0xA5000000u, 1);
	pass(2, 0);
	ctrl[0] = 0xA5000000u;
	preview_note(ctrl);
	turns(1);
	check(!turned && box(3), 113);

	/* what cannot be drawn over */
	for (int k = 0; k < 9; k++) {
		uint16_t *h = (uint16_t *)ctrl;

		fresh(3);
		pass(2, 0);
		if (k < 2)
			h[0x74 / 2 + k] = 32;				/* tiny */
		if (k == 2)
			h[0x74 / 2] = 360, h[0x76 / 2] = 480;		/* upright */
		if (k == 3)
			h[0x4E / 2] = 900;				/* 3:2 */
		if (k == 4)
			h[0x4A / 2] = h[0x50 / 2] = 900;		/* 16:9 */
		if (k == 5)
			h[0x70 / 2] = 1700;				/* past the row */
		if (k == 6)
			ctrl[4] += 0x1000;				/* not the photo */
		if (k == 7)
			pv.pass[2].n = 0;
		else
			preview_note(ctrl);
		if (k == 8)
			PICTURE_REG = 0x2D000000u;
		else if (k > 8)
			break;
		refused(70 + k, 0);
		check(!takes && !finds, 70 + k);
	}

	/* the camera's stop flag, left set: cleared after half a second, then the load; not touched when the camera clears it, nor with
	   no look picked, nor after the dialog has gone */
	fresh(3);
	CANCEL = 1;
	turns(1);
	TIMER -= 400000;
	turns(1);
	check(CANCEL && !loads && !held && box(0), 80);
	TIMER -= 101000;
	turns(1);
	check(!CANCEL && loads == 1 && box(3), 80);
	fresh(3);
	CANCEL = 1;
	turns(1);
	CANCEL = 0;
	turns(1);
	check(loads == 1 && box(3), 80);
	fresh(3);
	CANCEL = 1;
	turns(1);
	dialog = 0;
	TIMER -= 600000;
	turns(4);
	check(CANCEL && !loads, 80);
	dialog = 1;		/* a new dialog waits anew */
	turns(1);
	check(CANCEL && !loads, 80);
	pick = 0;
	TIMER -= 600000;
	turns(2);
	check(CANCEL && !loads, 80);
	CANCEL = 0;

	/* no card, no ORF, no room: no load */
	for (int k = 1; k < 11; k++) {
		fresh(3);
		MOUNTED = k != 1;
		no_file = k == 2;
		check_status = k == 3 ? 0x57A0 : 0;
		*(volatile uint32_t *)(FILE_OBJ + 0x40) = k == 4 ? 0 : 12000000;
		RAW_COUNT = k == 5 ? 7 : 1;
		find_none = k == 6;
		find_bad = k == 7;
		if (k == 8)
			USED[9] = 1;		/* 4 and 6 in a row left */
		if (k == 9)
			USED[13] = 1;		/* 8 in a row, but raw_load's first block may be one of them */
		raw_id = k == 10 ? 0xFF : 4;
		if (k == 9)
			USED[0] = USED[1] = USED[14] = USED[15] = 1;
		refused(80 + k, 0);
		for (int i = 0; i < 16; i++)
			USED[i] = 0;
		no_file = check_status = find_none = find_bad = 0;
		MOUNTED = 1;
		RAW_COUNT = 1;
		raw_id = 4;
		*(volatile uint32_t *)(FILE_OBJ + 0x40) = 12000000;
	}

	/* a step fails: all given back; after a failed convert the photo too */
	for (int k = 0; k < 3; k++) {
		fresh(3);
		load_status = k == 0 ? 0x1800 : 0;
		add_status = k == 1 ? 0xFF : 0;
		develop_status = k == 2 ? 0x2D10 : 0;
		refused(95 + k, 1);
		load_status = add_status = develop_status = 0;
	}
	fresh(3);
	convert_status = 0x2D10;
	turns(1);
	check(!held && converts == 1 && box(0), 98);
	turns(4);
	check(converts == 1 && loads == 1, 98);
	convert_status = 0;

	/* ART and SCN: no dialog of ours */
	fresh(3);
	allowed = 0;
	turns(4);
	check(!loads && !finds, 99);
	allowed = 1;
	turns(1);
	check(box(3), 100);
	fresh(0);
	check(0, 0);	/* all passed: exit status 0 */
}
