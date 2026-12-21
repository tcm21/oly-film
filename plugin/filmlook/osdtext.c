/*
 * A line of outlined text as 4-bit OSD pixels, for the look's name (osdname.c): an own 5 x 7 font,
 * scaled, with a one-pixel outline as the camera's own text has. No firmware calls, so it also
 * builds and runs on the host (tests/test_osdtext.py).
 */
#include "osdtext.h"

#define GW 5
#define GH 7

/* Space, '-', '.', '0'-'9', 'A'-'Z', '<', '>', '%', '/': a row a byte, bit 4 the left pixel. */
static const uint8_t font[43][GH] = {
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },	/* space */
	{ 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 },	/* - */
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C },	/* . */
	{ 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },	/* 0 */
	{ 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },	/* 1 */
	{ 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },	/* 2 */
	{ 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E },	/* 3 */
	{ 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },	/* 4 */
	{ 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },	/* 5 */
	{ 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },	/* 6 */
	{ 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },	/* 7 */
	{ 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },	/* 8 */
	{ 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C },	/* 9 */
	{ 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },	/* A */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },	/* B */
	{ 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },	/* C */
	{ 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C },	/* D */
	{ 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F },	/* E */
	{ 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },	/* F */
	{ 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F },	/* G */
	{ 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },	/* H */
	{ 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },	/* I */
	{ 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C },	/* J */
	{ 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },	/* K */
	{ 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },	/* L */
	{ 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 },	/* M */
	{ 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 },	/* N */
	{ 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },	/* O */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 },	/* P */
	{ 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D },	/* Q */
	{ 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },	/* R */
	{ 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E },	/* S */
	{ 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },	/* T */
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },	/* U */
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 },	/* V */
	{ 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 },	/* W */
	{ 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },	/* X */
	{ 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 },	/* Y */
	{ 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },	/* Z */
	{ 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 },	/* < */
	{ 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 },	/* > */
	{ 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },	/* % */
	{ 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 },	/* / */
};

static const uint8_t *glyph(char c)
{
	if (c >= 'a' && c <= 'z')
		c -= 'a' - 'A';
	if (c >= 'A' && c <= 'Z')
		return font[13 + (c - 'A')];
	if (c >= '0' && c <= '9')
		return font[3 + (c - '0')];
	if (c == '<' || c == '>' || c == '%')
		return font[c == '<' ? 39 : c == '>' ? 40 : 41];
	if (c == '/')
		return font[42];
	return font[c == '-' ? 1 : c == '.' ? 2 : 0];
}

void osdtext_render(struct osdtext *t, const char *s)
{
	unsigned int n = 0;

	for (unsigned int y = 0; y < OSDTEXT_H; y++)
		for (unsigned int x = 0; x < OSDTEXT_W; x++)
			t->pix[y][x] = OSDTEXT_CLEAR;
	for (; n < OSDTEXT_MAX && s[n]; n++) {
		const uint8_t *g = glyph(s[n]);

		for (unsigned int y = 0; y < GH * OSDTEXT_SCALE; y++)
			for (unsigned int x = 0; x < GW * OSDTEXT_SCALE; x++)
				if (g[y / OSDTEXT_SCALE] & (0x10 >> (x / OSDTEXT_SCALE)))
					t->pix[y + 1][n * (GW + 1) * OSDTEXT_SCALE + x + 1] = OSDTEXT_BODY;
	}
	/* the last glyph's spacing column is not part of the line */
	t->w = n ? (uint16_t)(n * (GW + 1) * OSDTEXT_SCALE - OSDTEXT_SCALE + 2) : 0;
	for (int y = 0; y < OSDTEXT_H; y++)
		for (int x = 0; x < t->w; x++) {
			if (t->pix[y][x] == OSDTEXT_BODY)
				continue;
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++)
					if (y + dy >= 0 && y + dy < OSDTEXT_H && x + dx >= 0 &&
					    x + dx < t->w && t->pix[y + dy][x + dx] == OSDTEXT_BODY)
						t->pix[y][x] = OSDTEXT_EDGE;
		}
}

static volatile uint8_t *byte_at(const volatile uint8_t *layer, unsigned int pitch, unsigned int x,
				 unsigned int y)
{
	return (volatile uint8_t *)layer + y * pitch + x / 2;
}

static unsigned int get(const volatile uint8_t *layer, unsigned int pitch, unsigned int x,
			unsigned int y)
{
	return (*byte_at(layer, pitch, x, y) >> (x & 1 ? 4 : 0)) & 0xFu;
}

static void put(volatile uint8_t *layer, unsigned int pitch, unsigned int x, unsigned int y,
		unsigned int v)
{
	volatile uint8_t *p = byte_at(layer, pitch, x, y);
	unsigned int shift = x & 1 ? 4 : 0;

	*p = (uint8_t)((*p & ~(0xFu << shift)) | v << shift);
}

void osdtext_paint(const struct osdtext *t, struct osdunder *u, volatile uint8_t *layer,
		   unsigned int pitch, unsigned int x, unsigned int y, int first)
{
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++) {
			unsigned int ink = t->pix[j][i], now;

			if (ink == OSDTEXT_CLEAR)
				continue;
			now = get(layer, pitch, x + i, y + j);
			if (now == ink && !first)
				continue;
			u->pix[j][i] = (uint8_t)now;
			put(layer, pitch, x + i, y + j, ink);
		}
}

void osdtext_restore(const struct osdtext *t, const struct osdunder *u, volatile uint8_t *layer,
		     unsigned int pitch, unsigned int x, unsigned int y)
{
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++) {
			unsigned int ink = t->pix[j][i];

			if (ink != OSDTEXT_CLEAR && get(layer, pitch, x + i, y + j) == ink)
				put(layer, pitch, x + i, y + j, u->pix[j][i]);
		}
}

void osdtext_swap(const struct osdtext *from, unsigned int fx, const struct osdtext *to,
		  unsigned int tx, struct osdunder *u, volatile uint8_t *layer,
		  unsigned int pitch, unsigned int y)
{
	static struct osdunder was;	/* too large for the task's stack; one caller */
	unsigned int x0 = fx < tx ? fx : tx;
	unsigned int x1 = fx + from->w > tx + to->w ? fx + from->w : tx + to->w;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < OSDTEXT_W; i++)
			was.pix[j][i] = u->pix[j][i];
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int x = x0; x < x1; x++) {
			/* unsigned: left of a line is past its width too */
			unsigned int i = x - fx, k = x - tx;
			unsigned int old = i < from->w ? from->pix[j][i] : OSDTEXT_CLEAR;
			unsigned int ink = k < to->w ? to->pix[j][k] : OSDTEXT_CLEAR;
			unsigned int now, under;
			int ours;

			if (old == OSDTEXT_CLEAR && ink == OSDTEXT_CLEAR)
				continue;
			now = get(layer, pitch, x, y + j);
			ours = old != OSDTEXT_CLEAR && now == old;
			under = ours ? was.pix[j][i] : now;
			if (ink != OSDTEXT_CLEAR) {
				u->pix[j][k] = (uint8_t)under;
				if (now != ink)
					put(layer, pitch, x, y + j, ink);
			} else if (ours) {
				put(layer, pitch, x, y + j, under);
			}
		}
}

int osdtext_intact(const struct osdtext *t, const volatile uint8_t *layer, unsigned int pitch,
		   unsigned int x, unsigned int y)
{
	unsigned int n = 0;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++) {
			unsigned int ink = t->pix[j][i];

			if (ink == OSDTEXT_CLEAR || n++ % OSDTEXT_SAMPLE)
				continue;
			if (get(layer, pitch, x + i, y + j) != ink)
				return 0;
		}
	return 1;
}

int osdtext_covered(const struct osdtext *t, const struct osdunder *u)
{
	unsigned int ink = 0, under = 0;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++)
			if (t->pix[j][i] != OSDTEXT_CLEAR) {
				ink++;
				under += u->pix[j][i] != OSDTEXT_CLEAR;
			}
	return ink && under * 100 >= ink * OSDTEXT_COVERED;
}

void osdtext_fill(const struct osdtext *t, struct osdunder *u)
{
	unsigned int count[16] = { 0 }, best = OSDTEXT_CLEAR;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++)
			if (t->pix[j][i] != OSDTEXT_CLEAR)
				count[u->pix[j][i] & 0xFu]++;
	count[OSDTEXT_CLEAR] = 0;
	for (unsigned int v = 1; v < 16; v++)
		if (count[v] > count[best])
			best = v;
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++)
			if (t->pix[j][i] != OSDTEXT_CLEAR && u->pix[j][i] == OSDTEXT_CLEAR)
				u->pix[j][i] = (uint8_t)best;
}

int osdtext_full_screen(const volatile uint8_t *layer, unsigned int pitch, unsigned int y)
{
	return get(layer, pitch, OSDTEXT_MARGIN, y + OSDTEXT_H / 2) != OSDTEXT_CLEAR &&
	       get(layer, pitch, OSDTEXT_SCREEN_W - 1 - OSDTEXT_MARGIN, y + OSDTEXT_H / 2) !=
		       OSDTEXT_CLEAR;
}

unsigned int osdtext_opaque(const volatile uint8_t *layer, unsigned int pitch, unsigned int y)
{
	unsigned int n = 0;

	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < OSDTEXT_BOX; i++)
			n += get(layer, pitch, (OSDTEXT_SCREEN_W - OSDTEXT_BOX) / 2 + i, y + j) !=
			     OSDTEXT_CLEAR;
	return n * 100 / (OSDTEXT_BOX * OSDTEXT_H);
}

int osdtext_menu(const volatile uint8_t *layer, unsigned int pitch, unsigned int y)
{
	return osdtext_full_screen(layer, pitch, y) &&
	       osdtext_opaque(layer, pitch, y) >= OSDTEXT_COVERED;
}

int osdtext_tag_screen(const volatile uint8_t *layer, unsigned int pitch)
{
	unsigned int n = 0, of = 0;

	if (get(layer, pitch, OSDTEXT_MODE_X0, OSDTEXT_MODE_Y) != OSDTEXT_BODY ||
	    get(layer, pitch, OSDTEXT_MODE_X1, OSDTEXT_MODE_Y) != OSDTEXT_BODY)
		return 0;
	for (unsigned int j = 0; j < OSDTEXT_GRID_H; j += OSDTEXT_GRID_STEP)
		for (unsigned int i = 0; i < OSDTEXT_GRID_W; i += OSDTEXT_GRID_STEP, of++)
			n += get(layer, pitch, OSDTEXT_GRID_X + i, OSDTEXT_GRID_Y + j) !=
			     OSDTEXT_CLEAR;
	return n * 100 < of * OSDTEXT_COVERED;
}

int osdtext_tag_free(const struct osdtext *t, const volatile uint8_t *layer, unsigned int pitch,
		     unsigned int x, unsigned int y)
{
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++) {
			unsigned int now = get(layer, pitch, x + i, y + j);

			if (now != OSDTEXT_CLEAR && now != t->pix[j][i])
				return 0;
		}
	return 1;
}

void osdtext_tag_paint(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
		       unsigned int x, unsigned int y)
{
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++)
			if (t->pix[j][i] != OSDTEXT_CLEAR)
				put(layer, pitch, x + i, y + j, t->pix[j][i]);
}

void osdtext_tag_erase(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
		       unsigned int x, unsigned int y)
{
	if (!osdtext_tag_free(t, layer, pitch, x, y))
		return;
	for (unsigned int j = 0; j < OSDTEXT_H; j++)
		for (unsigned int i = 0; i < t->w; i++)
			if (t->pix[j][i] != OSDTEXT_CLEAR)
				put(layer, pitch, x + i, y + j, OSDTEXT_CLEAR);
}

void osdtext_column_erase(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
			  unsigned int x, unsigned int y)
{
	for (unsigned int i = 0; i < t->w; i++) {
		unsigned int j;

		for (j = 0; j < OSDTEXT_H; j++) {
			unsigned int now = get(layer, pitch, x + i, y + j);

			if (now != OSDTEXT_CLEAR && now != t->pix[j][i])
				break;
		}
		if (j < OSDTEXT_H)
			continue;
		for (j = 0; j < OSDTEXT_H; j++)
			if (t->pix[j][i] != OSDTEXT_CLEAR)
				put(layer, pitch, x + i, y + j, OSDTEXT_CLEAR);
	}
}

/* True if the n points (x, y pairs) all hold colour c. */
static int points(const volatile uint8_t *layer, unsigned int pitch, const uint16_t (*at)[2],
		  unsigned int n, unsigned int c)
{
	for (unsigned int i = 0; i < n; i++)
		if (get(layer, pitch, at[i][0], at[i][1]) != c)
			return 0;
	return 1;
}

const uint32_t osdtext_raw_glyphs[OSDTEXT_RAW_H] = {
	0x6660C07Fu, 0x6660C0FFu, 0x6661E1C3u, 0x6661E183u,
	0x76E3F183u, 0x36C33183u, 0x36C331C3u, 0x36C738FFu,
	0x3FC6187Fu, 0x3FC61873u, 0x198FFCE3u, 0x198FFCC3u,
	0x198C0DC3u, 0x198C0D83u
};

static int raw_at(const volatile uint8_t *layer, unsigned int pitch, unsigned int x)
{
	for (unsigned int j = 0; j < OSDTEXT_RAW_H; j++)
		for (unsigned int i = 0; i < OSDTEXT_RAW_W; i++)
			if ((get(layer, pitch, x + i, OSDTEXT_RAW_Y + j) == OSDTEXT_RAW_INK) !=
			    ((osdtext_raw_glyphs[j] >> i) & 1u))
				return 0;
	return 1;
}

int osdtext_raw_title(const volatile uint8_t *layer, unsigned int pitch)
{
	/* the title is centred, so its start depends on the language */
	for (unsigned int x = 8; x + OSDTEXT_RAW_W <= 312; x++)
		if (raw_at(layer, pitch, x))
			return 1;
	return 0;
}

unsigned int osdtext_raw_dialog(const volatile uint8_t *layer, unsigned int pitch)
{
	/* left of the title only: a low battery's icon is drawn at the bar's right end */
	static const uint16_t title[4][2] = { { 8, 8 }, { 60, 8 }, { 8, 32 }, { 60, 32 } };
	static const uint16_t upper[2][2] = { { 206, 142 }, { 306, 142 } };
	static const uint16_t lower[2][2] = { { 206, 175 }, { 306, 175 } };
	static const uint16_t above[3][2] = { { 206, 80 }, { 206, 120 }, { 306, 120 } };
	static const uint16_t footer[2][2] = { { 8, 213 }, { 310, 213 } };
	unsigned int found = 0;

	if (points(layer, pitch, title, 4, 10))
		found |= OSDTEXT_DIALOG_TITLE;
	/* the selected button is colour 12, the other 9 */
	if ((points(layer, pitch, upper, 2, 12) && points(layer, pitch, lower, 2, 9)) ||
	    (points(layer, pitch, upper, 2, 9) && points(layer, pitch, lower, 2, 12)))
		found |= OSDTEXT_DIALOG_BUTTONS;
	if (points(layer, pitch, above, 3, OSDTEXT_CLEAR))
		found |= OSDTEXT_DIALOG_ABOVE;
	if (points(layer, pitch, footer, 2, 14))
		found |= OSDTEXT_DIALOG_FOOTER;
	return found;
}
