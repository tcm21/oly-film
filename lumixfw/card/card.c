/* Film looks from the card, and their names on the screen, on the GF1. stubs.S calls these functions from Panasonic's code. */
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

static const struct look *held(u32 film)
{
	const struct look *l = film < MODES ? numbered(state.slot[film]) : 0;

	return l && l->bw == (film >= FIRST_BW) ? l : 0;
}

/* The look to use, or 0 for Panasonic's own. The film mode is the photographer's choice only in P, A, S and M and on the movie
   position; scene modes, My Color and iA bring one of their own, and keep what Panasonic gives them. */
static const struct look *used(u32 film, u32 shooting)
{
	switch (shooting) {
	case 0x0B: case 0x10: case 0x11: case 0x12:	/* P, A, S, M */
	case 0x0D: case 0x45: case 0x47: case 0x48:	/* movies */
		return held(film);
	}
	return 0;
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

/* A character of a text on the screen: FUN_4007db98, with a look's name in place of its film mode's. */
u32 card_text(u32 id, u32 at)
{
	static const u8 film_of[] = { 0, 1, 2, 3, 6, 7, 8, 0xFF, 0xFF, 4, 5 };	/* texts 0x168 to 0x172 */
	const u16 *const *text;

	id &= 0xFFFF;
	at &= 0xFF;
	if (id >= 0x168 && id <= 0x172 && state.names) {
		const struct look *l = held(film_of[id - 0x168]);

		if (l) {
			u32 n = 0;

			while (n < NAME && l->label[n])
				n++;
			if (at < n)
				return (u8)l->label[at];
			return at == n && l->sign ? 0x0F1C : 3;
		}
	}
	if (id > 0x1B86)
		id = 0x1B86;
	text = ((const u16 *const *const *)0x40372D44)[AT(u32, 0x74133778)];
	return text[id][at];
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

/* A line of the settings file, ended by 0. What it does not know belongs to another camera. */
static void setting(char *line)
{
	static const char modes[MODES][11] = { "standard", "dynamic", "nature", "smooth", "nostalgic", "vibrant", "standardbw", "dynamicbw", "smoothbw" };
	const char *p = "gf1look.";
	char *value;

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
	for (u32 film = 0; film < MODES; film++)
		if (same(line, modes[film])) {
			u32 n = number_of(value);

			/* Off, a look it does not know and one of the wrong kind: Panasonic's own */
			state.slot[film] = n && numbered(n)->bw == (film >= FIRST_BW) ? n : 0;
		}
}

static void read_settings(void *file)
{
	int n = fw_read(BUFFER, file, SETTINGS_MOST);
	char *line = BUFFER;

	if (n <= 0 || (u32)n >= SETTINGS_MOST)
		return;
	BUFFER[n] = '\n';
	for (int i = 0; i <= n; i++)
		if (BUFFER[i] == '\n') {
			BUFFER[i] = 0;
			if (i && BUFFER[i - 1] == '\r')
				BUFFER[i - 1] = 0;
			setting(line);
			line = BUFFER + i + 1;
		}
}

static void with_file(const char *path, void (*read)(void *))
{
	void *file = fw_open(path, "rb");

	if (file) {
		read(file);
		fw_close(file);
	}
}

/* Every film mode starts as Panasonic's own (the image's `state`), and only a line of the settings file gives it a look: no card,
   no file or a wrong line leaves it so. In the startup task, after the recovery keys and the battery test, the way recovery reads its file (FUN_400c89f0). */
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
	fw_unmount(0);
	fw_give(5);
	for (int task = 1; task < 0x35; task++)
		if (task != 2)
			fw_go_on(task);
}
