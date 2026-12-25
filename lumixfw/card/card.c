/* Film looks on the GF1: picked with the dial, their names on the screen, more of them from the card. stubs.S calls these functions from Panasonic's code. */
#include "card.h"

#define AT(type, address) (*(volatile type *)(address))

/* --- which look ------------------------------------------------------------------------------- */

static const struct look *numbered(u32 n)
{
	const struct look *l;

	if (!n || flashed.mark != MARK || n > flashed.count || n > MOST)
		return 0;
	l = state.own[n];
	if (!l)
		return &flashed.look[n - 1];
	/* only a whole look in our own room */
	if (l < room || l >= room + MOST || l->mark != MARK)
		return 0;
	return l;
}

static int fits(u32 n, u32 film)
{
	const struct look *l = numbered(n);

	return l && l->bw == (film >= FIRST_BW);
}

/* Look number `at` of the list that the dial goes through, or 0 past its end. */
static u32 offered(u32 at)
{
	const u32 count = state.offered;

	if (count && count <= MOST)
		return at < count ? state.order[at] : 0;
	return at < flashed.count && at < MOST ? at + 1 : 0;
}

static int is_offered(u32 n)
{
	for (u32 at = 0, look; (look = offered(at)); at++)
		if (look == n)
			return 1;
	return 0;
}

/* A look by its id, so that a choice outlives another image or list. Never 0. */
static u32 name_of(const struct look *l)
{
	u32 sum = 5381;

	for (u32 i = 0; i < NAME && l->id[i]; i++)
		sum = sum * 33 + (u8)l->id[i];
	return sum ? sum : 1;
}

static u32 sum_of_kept(void)
{
	u32 sum = MARK;

	for (u32 film = 0; film < MODES; film++)
		sum = sum * 33 + kept.look[film];
	return sum;
}

/* What was picked in the camera, or the image's choice if nothing was. A look that is gone, or no longer offered, is Panasonic's.
   At the first use, not at switch-on; both cores may do it at once, with the same result. */
static void settle(void)
{
	if (state.ready == 1)
		return;
	const int picked = kept.mark == MARK && kept.sum == sum_of_kept();

	for (u32 film = 0; film < MODES; film++) {
		u32 n = picked ? 0 : state.first[film];

		if (picked && kept.look[film])
			for (u32 at = 0, look; (look = offered(at)); at++)
				if (fits(look, film) && name_of(numbered(look)) == kept.look[film]) {
					n = look;
					break;
				}
		state.slot[film] = fits(n, film) && is_offered(n) ? n : 0;
	}
	state.ready = 1;
}

static const struct look *held(u32 film)
{
	if (film >= MODES)
		return 0;
	settle();
	return fits(state.slot[film], film) ? numbered(state.slot[film]) : 0;
}

static int chosen_by_hand(u32 shooting)
{
	switch (shooting) {
	case 0x0B: case 0x10: case 0x11: case 0x12:	/* P, A, S, M */
	case 0x0D: case 0x45: case 0x47: case 0x48:	/* movies */
		return 1;
	}
	return 0;
}

/* The look to use, or 0 for Panasonic's own. The film mode is the photographer's choice only in P, A, S and M and on the movie
   position; scene modes, My Color and iA bring one of their own, and keep what Panasonic gives them. */
static const struct look *used(u32 film, u32 shooting)
{
	return chosen_by_hand(shooting) ? held(film) : 0;
}

/* --- where Panasonic's code asks -------------------------------------------------------------- */

/* After FUN_7bc86360, which has put the film mode's tables in the block. */
void card_tables(const u8 *settings, u8 *block)
{
	const struct look *l = used(settings[0x1E], block[0]);
	const u32 level = block[2];

	if (!l || level >= LEVELS || (AT(u16, 0x74276CB2) & 0x40))
		return;
	*(const void **)(block + 0x08) = l->curve[level];
	if (l->bw)
		return;
	*(const void **)(block + 0x14) = l->colour[level][0];
	*(const void **)(block + 0x18) = l->colour[level][1];
	*(const void **)(block + 0x24) = l->hue[level][0];
	*(const void **)(block + 0x28) = l->hue[level][1];
}

/* The last two factors on the red and blue white balance gain. */
void card_gains(u16 *red, u16 *blue)
{
	const struct look *l = used((*(const u8 **)0x7428749C)[0x1E], **(const u8 **)0x742874A0);

	if (l) {
		*red = *red * l->gain[0] >> 7;
		*blue = *blue * l->gain[1] >> 7;
	}
}

/* The four black levels of a photo: green, blue, red, green. 0 is a photo without one. */
void card_levels(u16 *level)
{
	const struct look *l = used(AT(u8, 0x74276E4E), AT(u8, 0x74276BC8));

	if (l && level[0]) {
		level[2] += l->level[0];
		level[1] += l->level[1];
	}
}

/* The film mode, or Standard if it holds a look: for the two things Panasonic does by film mode alone, the exposure shift and
   Nostalgic's warmth. */
u32 card_film(u32 film, u32 shooting)
{
	return used(film, shooting) ? 0 : film;
}

/* The screen being drawn, from the copy of the menu's state that the drawing task has. */
#define FILM_SCREEN 0x1005u	/* the FILM MODE button's, and its variants up to 0x1009; 0x1006 explains the film mode */

static u32 screen_now(void)
{
	const u32 state = AT(u32, 0x74134524);

	return state ? AT(u16, state + 4) : 0;
}

/* Texts of our own, past the end of Panasonic's: the dial, and the look of each film mode. */
#define TEXT_DIAL 0x2000u
#define TEXT_LOOK 0x2010u

static u32 label_letter(const char *label, u32 at)
{
	u32 n = 0;

	while (n < NAME && label[n])
		n++;
	return at < n ? (u8)label[at] : 3;
}

/* A character of a text on the screen: FUN_4007db98, with a look's name in place of its film mode's. Not on the FILM MODE button's
   screens: those show the film mode's own name, and the look beside it (card_screen). */
u32 card_text(u32 id, u32 at)
{
	static const u8 film_of[] = { 0, 1, 2, 3, 6, 7, 8, 0xFF, 0xFF, 4, 5 };	/* texts 0x168 to 0x172 */
	const u16 *const *text;

	id &= 0xFFFF;
	at &= 0xFF;
	if (id == TEXT_DIAL)
		return at ? 3 : 0x1615;
	if (id >= TEXT_LOOK && id < TEXT_LOOK + MODES) {
		const struct look *l = held(id - TEXT_LOOK);

		return label_letter(l ? l->label : "Original", at);
	}
	if (id >= 0x168 && id <= 0x172 && state.names && screen_now() - FILM_SCREEN > 4) {
		const struct look *l = held(film_of[id - 0x168]);

		if (l) {
			u32 letter = label_letter(l->label, at);

			return letter == 3 && l->sign && (!at || label_letter(l->label, at - 1) != 3) ? 0x0F1C : letter;
		}
	}
	if (id > 0x1B86)
		id = 0x1B86;
	text = ((const u16 *const *const *)0x40372D44)[AT(u32, 0x74133778)];
	return text[id][at];
}

/* --- the dial ---------------------------------------------------------------------------------- */

/* A click of the rear dial on the FILM MODE button's screen, over live view: the next look in this film mode, or the one before, with
   Panasonic's own as the first. 0: not ours, and the dial does what it does in Panasonic's firmware. */
int card_dial(int back)
{
	const u32 film = AT(u8, 0x7412E820);
	u32 list[MOST + 1], count = 1, now = 0;

	if (AT(u16, 0x7412F88A) || film >= MODES || !chosen_by_hand(AT(u8, 0x7412E7F4)))	/* the row, the film mode, the shooting mode */
		return 0;
	settle();
	list[0] = 0;
	for (u32 at = 0, look; (look = offered(at)); at++)
		if (fits(look, film)) {
			if (look == state.slot[film])
				now = count;
			list[count++] = look;
		}
	if (count == 1)
		return 0;
	now = back ? (now ? now : count) - 1 : now + 1 == count ? 0 : now + 1;
	state.slot[film] = list[now];
	for (u32 i = 0; i < MODES; i++)
		kept.look[i] = state.slot[i] ? name_of(numbered(state.slot[i])) : 0;
	kept.mark = MARK;
	kept.sum = sum_of_kept();
	fw_send_settings();	/* live view follows */
	return 1;
}

/* The end of FUN_40062a94, which has drawn the box with the film mode's name and the arrows for left and right: the look goes at the
   right edge of the same line, or of the next if there is no room. The dial stands before it while it is the dial that picks it. */
void card_screen(void)
{
	const u32 menu = AT(u32, 0x74134528), film = AT(u8, menu + 0x2C);
	const u32 row = AT(u16, AT(u32, 0x74134530) + 2), screen = screen_now();
	const u32 right = AT(u16, 0x7413376E), left = AT(u16, 0x74133758) + 0x1D;	/* of the texts; of the box */
	u32 y = AT(u16, 0x7413375C) + 0x24, x, width, dial;

	if ((screen != FILM_SCREEN && screen != FILM_SCREEN + 1) || film >= MODES || !chosen_by_hand(AT(u8, menu + 0x34)))
		return;
	dial = screen == FILM_SCREEN && !row ? fw_width(TEXT_DIAL, 4) + 1 : 0;
	width = dial + fw_width(TEXT_LOOK + film, 4);
	x = right - 6 - width;
	/* the names of the film modes, by number, as texts */
	static const u16 name[MODES] = { 0x168, 0x169, 0x16A, 0x16B, 0x171, 0x172, 0x16C, 0x16D, 0x16E };
	if (x < left + fw_width(name[film], 4) + 24) {	/* the box, its arrow, and the panel's edge */
		if (screen != FILM_SCREEN)
			return;
		y += 0x22;
	}
	fw_panel(width + 4, 0x14, x - 2, y + 3, 3, 0x81, 0);	/* it comes out 3 larger on every side */
	if (dial)
		fw_draw(TEXT_DIAL, 4, x, y + 1, 6, 0);
	fw_draw(TEXT_LOOK + film, 4, x + dial, y + 1, 2, 0);
}

/* --- the card, once at switch-on --------------------------------------------------------------- */

#define BUFFER ((char *)0x740114B8)	/* what the firmware's own updater and recovery read into */
#define PIECE 0x1E00u
#define SETTINGS_MOST 4096u
#define LOOKS_MOST 0x12000u		/* 40 looks are 63 KB */

struct input {
	void *file;
	u32 at, have, left;
};

static int next(struct input *in)
{
	if (in->at == in->have) {
		u32 want = in->left < PIECE ? in->left : PIECE;
		int got = want ? fw_read(BUFFER, in->file, want) : 0;

		if (got <= 0 || (u32)got > want) {
			in->left = 0;
			return -1;
		}
		in->left -= got;
		in->have = got;
		in->at = 0;
	}
	return (u8)BUFFER[in->at++];
}

static int same(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

static u32 number_of(const char *id)
{
	for (u32 n = 1; n <= flashed.count && n <= MOST; n++) {
		const struct look *l = numbered(n);

		if (l && same(l->id, id))
			return n;
	}
	return 0;
}

static u32 flashed_number(const char *id)
{
	for (u32 n = 1; n <= flashed.count && n <= MOST; n++)
		if (same(flashed.look[n - 1].id, id))
			return n;
	return 0;
}

static int hex(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* 1 to NAME letters up to a `|`; `*c` is the last character read. */
static int word(struct input *in, int *c, char *to)
{
	u32 n = 0;

	for (; (*c = next(in)) >= ' ' && *c < 0x7F && *c != '|'; to[n++] = *c)
		if (n == NAME)
			return 0;
	for (u32 i = n; i < NAME + 2; i++)
		to[i] = 0;
	return n && *c == '|';
}

/* An entry of the looks file: replace|id|label|the look from `bw` on, in hex|sum. Whole, or nothing changes. */
static void entry(struct input *in, int *c, struct look *l, u32 *used_room)
{
	char replaces[NAME + 2];
	u8 *to = &l->bw, *const end = (u8 *)&l->hue[LEVELS];
	u32 sum = 0, want = 0, n;

	l->mark = 0;
	/* the first letter was read to see that this is an entry */
	for (n = 0; *c >= ' ' && *c < 0x7F && *c != '|'; *c = next(in)) {
		if (n == NAME)
			return;
		replaces[n++] = *c;
	}
	replaces[n] = 0;
	if (*c != '|' || !word(in, c, l->id) || !word(in, c, l->label))
		return;
	for (; to < end; to++) {
		int high = hex(*c = next(in)), low = high < 0 ? -1 : hex(*c = next(in));

		if (low < 0)
			return;
		*to = high << 4 | low;
	}
	if ((*c = next(in)) != '|')
		return;
	for (u32 i = 0; i < 8; i++) {
		int digit = hex(*c = next(in));

		if (digit < 0)
			return;
		want = want << 4 | digit;
	}
	*c = next(in);
	if (*c == '\r')
		*c = next(in);
	if (*c >= 0 && *c != '\n')
		return;
	for (const u8 *p = (u8 *)l->id; p < end; p++)
		sum = sum * 33 + *p;
	n = flashed_number(replaces);
	if (sum != want || !n || state.own[n] || l->bw != flashed.look[n - 1].bw || l->sign > 1)
		return;
	for (u32 i = 0; i < 2; i++)
		if (l->gain[i] < 64 || l->gain[i] > 192 || l->level[i] < -32 || l->level[i] > 32)
			return;
	/* an id of its own: no other look's, flashed or from the card */
	if (same(l->id, "Off") || (number_of(l->id) && number_of(l->id) != n) || (flashed_number(l->id) && flashed_number(l->id) != n))
		return;
	l->mark = MARK;
	state.own[n] = l;
	++*used_room;
}

static void read_looks(void *file)
{
	struct input in = { file, 0, 0, LOOKS_MOST };
	const char *version = "looks=1";
	u32 used_room = 0;
	int known = 0, c;

	while ((c = next(&in)) >= 0) {
		if (c == '\n' || c == '\r')
			continue;
		if (c != '#') {
			if (known) {
				if (used_room == MOST)
					return;
				entry(&in, &c, &room[used_room], &used_room);
			} else {
				const char *v = version;

				for (; *v && c == *v; v++)
					c = next(&in);
				if (*v || (c >= 0 && c != '\n' && c != '\r'))
					return;		/* another version: none of it */
				known = 1;
			}
		}
		while (c >= 0 && c != '\n')
			c = next(&in);
	}
}

/* A line of the settings file, ended by 0: gf1look.menu1=Portra400 is the first look the dial offers. What it does not know belongs to
   another camera, or is left out. */
static void setting(char *line, u8 *place)
{
	const char *p = "gf1look.";
	char *value;
	u32 n = 0;

	for (; *p; p++, line++)
		if (*line != *p)
			return;
	for (value = line; *value != '='; value++)
		if (!*value)
			return;
	*value++ = 0;
	if (same(line, "name")) {
		if (same(value, "on"))
			state.names = 1;
		else if (same(value, "off"))
			state.names = 0;
		return;
	}
	for (p = "menu"; *p; p++, line++)
		if (*line != *p)
			return;
	if (*line < '1')
		return;
	for (; *line >= '0' && *line <= '9' && n <= MOST; line++)
		n = n * 10 + *line - '0';
	if (!*line && n && n <= MOST)
		place[n - 1] = number_of(value);
}

static void read_settings(void *file)
{
	int n = fw_read(BUFFER, file, SETTINGS_MOST);
	char *line = BUFFER;
	u8 place[MOST];
	u32 count = 0;

	for (u32 i = 0; i < MOST; i++)
		place[i] = 0;
	if (n <= 0 || (u32)n >= SETTINGS_MOST)
		return;
	BUFFER[n] = '\n';
	for (int i = 0; i <= n; i++)
		if (BUFFER[i] == '\n') {
			BUFFER[i] = 0;
			if (i && BUFFER[i - 1] == '\r')
				BUFFER[i - 1] = 0;
			setting(line, place);
			line = BUFFER + i + 1;
		}
	for (u32 i = 0; i < MOST; i++) {
		int twice = 0;

		for (u32 k = 0; k < i; k++)
			twice |= place[k] == place[i];
		if (place[i] && !twice)
			state.order[count++] = place[i];
	}
	state.offered = count;		/* none: all of them */
}

static void with_file(const char *path, void (*read)(void *))
{
	void *file = fw_open(path, "rb");

	if (file) {
		read(file);
		fw_close(file);
	}
}

/* Looks of your own, and which looks the dial offers. No card or no files: every look of the image. In the startup task, after the
   recovery keys and the battery test, the way recovery reads its file (FUN_400c89f0). */
void card_load(void)
{
	u32 disk[4];

	if (flashed.mark != MARK || !(fw_card_in(0) & 0xFF))
		return;
	for (int task = 1; task < 0x35; task++)
		if (task != 2)
			fw_hold(task);
	fw_take(5);
	fw_card_start();
	for (int go = 0; go < 3; go++) {
		u32 got = fw_mount(disk) & 0xFFFF;

		if (!got || (got & 0xFF00) == 0xA000) {
			with_file("A:\\FILMFX.LKG", read_looks);
			with_file("A:\\FILMFX.CFG", read_settings);
			break;
		}
	}
	state.ready = 0;
	fw_unmount(0);
	fw_give(5);
	for (int task = 1; task < 0x35; task++)
		if (task != 2)
			fw_go_on(task);
}
