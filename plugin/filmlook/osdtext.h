/* A line of outlined text as 4-bit OSD pixels (osdtext.c). No firmware calls. */
#include <stdint.h>

#define OSDTEXT_SCALE 2			/* of the 5 x 7 font */
#define OSDTEXT_MAX 16			/* characters; the rest are dropped */
#define OSDTEXT_W (OSDTEXT_MAX * 6 * OSDTEXT_SCALE + 2)
#define OSDTEXT_H (7 * OSDTEXT_SCALE + 2)

#define OSDTEXT_SAMPLE 11		/* osdtext_intact reads every n-th ink pixel */
#define OSDTEXT_MARGIN 4		/* osdtext_full_screen reads this far from the sides */
#define OSDTEXT_SCREEN_W 320
#define OSDTEXT_COVERED 90		/* per cent, osdtext_covered and osdtext_menu */
#define OSDTEXT_BOX 120			/* width of the middle box osdtext_opaque reads */

/* The look tag (osdname.c): which screens take it, read on the camera (test 44). The shooting
   screens have the white mode box at the top left, and the two points are in it. The Super Control
   Panel has it too, but its grid fills the middle: opaque in that box for at least this much. */
#define OSDTEXT_MODE_X0 8
#define OSDTEXT_MODE_X1 34
#define OSDTEXT_MODE_Y 8
#define OSDTEXT_GRID_X 100
#define OSDTEXT_GRID_Y 90
#define OSDTEXT_GRID_W 120
#define OSDTEXT_GRID_H 16
#define OSDTEXT_GRID_STEP 3		/* every n-th pixel of every n-th line is read */

#define OSDTEXT_CLEAR 0			/* the layer's colours, read from the camera's own text */
#define OSDTEXT_EDGE 1			/* black */
#define OSDTEXT_BODY 2			/* white */

/* RAW Data Edit's Execute / Cancel dialog (test 44, dump 19): the parts of it that
   osdtext_raw_dialog found, all of them on the dialog. Read from the title bar, the two buttons
   (either one selected), the clear space above them and the footer; no letters, so the camera's
   language does not matter. */
#define OSDTEXT_DIALOG_TITLE 1u
#define OSDTEXT_DIALOG_BUTTONS 2u
#define OSDTEXT_DIALOG_ABOVE 4u
#define OSDTEXT_DIALOG_FOOTER 8u
#define OSDTEXT_DIALOG_ALL 15u
unsigned int osdtext_raw_dialog(const volatile uint8_t *layer, unsigned int pitch);

/* The dialog's title starts with "RAW", in the camera's own letters (test 48, dumps 4 and 5): what
   tells it from the erase confirm, which is the same screen otherwise. The text left of the title
   is not looked at, so the rest of the title may be in any language. Row j's bit i is column i. */
#define OSDTEXT_RAW_W 31u
#define OSDTEXT_RAW_H 14u
#define OSDTEXT_RAW_Y 17u
#define OSDTEXT_RAW_INK 7u		/* a title's colour; the erase confirm's is 3 */
extern const uint32_t osdtext_raw_glyphs[OSDTEXT_RAW_H];
int osdtext_raw_title(const volatile uint8_t *layer, unsigned int pitch);

struct osdtext {
	uint16_t w;			/* 0: nothing to draw */
	uint8_t pix[OSDTEXT_H][OSDTEXT_W];
};

/* Renders s (letters, either case, digits, space, '.', '-', '<', '>', '%', '/'; anything else is
   a blank). */
void osdtext_render(struct osdtext *t, const char *s);

/* What lay under the ink, one for each layer buffer. Zero is all clear, which is what a new line
   starts from. */
struct osdunder {
	uint8_t pix[OSDTEXT_H][OSDTEXT_W];
};

/* The layer calls take a layer of `pitch` bytes a line, left pixel in the low half of a byte, and
   the line's place (x, y) in it. Clear pixels of the line leave the layer alone. */

/* Writes the ink, noting in u what it covers: every ink pixel on the `first` paint of a line, later
   only those that no longer hold the ink. */
void osdtext_paint(const struct osdtext *t, struct osdunder *u, volatile uint8_t *layer,
		   unsigned int pitch, unsigned int x, unsigned int y, int first);

/* Puts back what was under each pixel of the ink that still holds it. */
void osdtext_restore(const struct osdtext *t, const struct osdunder *u, volatile uint8_t *layer,
		     unsigned int pitch, unsigned int x, unsigned int y);

/* Turns line `from`, painted at (fx, y), into line `to` at (tx, y) in one pass: a pixel that stays
   inked is never put back in between, so the line does not blink. u is rewritten for `to`. Not to
   be entered twice at once. */
void osdtext_swap(const struct osdtext *from, unsigned int fx, const struct osdtext *to,
		  unsigned int tx, struct osdunder *u, volatile uint8_t *layer,
		  unsigned int pitch, unsigned int y);

/* A quick look at one ink pixel in OSDTEXT_SAMPLE: false if the layer was drawn over. */
int osdtext_intact(const struct osdtext *t, const volatile uint8_t *layer, unsigned int pitch,
		   unsigned int x, unsigned int y);

/* True if nearly all the ink has something opaque under it. A menu does that, and so can a box such
   as the histogram: see osdtext_full_screen. */
int osdtext_covered(const struct osdtext *t, const struct osdunder *u);

/* For a covered line: a pixel noted as clear was one the new screen drew in the ink's own colour.
   It takes the commonest colour noted elsewhere, so that removing the line leaves no holes. */
void osdtext_fill(const struct osdtext *t, struct osdunder *u);

/* True if the layer is opaque at both edges of the screen on the line's middle row, outside any
   line's reach: with osdtext_covered, a menu or another full screen has taken over. */
int osdtext_full_screen(const volatile uint8_t *layer, unsigned int pitch, unsigned int y);

/* Per cent of the box in the middle of the screen, OSDTEXT_BOX wide and a line high from row y,
   that is opaque. */
unsigned int osdtext_opaque(const volatile uint8_t *layer, unsigned int pitch, unsigned int y);

/* True if the layer shows a menu or another full screen at row y: the middle box and both edges are
   opaque. Needs no line painted, and a line's own ink does not make it true. */
int osdtext_menu(const volatile uint8_t *layer, unsigned int pitch, unsigned int y);

/* The tag calls. The tag only ever goes where nothing is, so nothing has to be put back. */

/* True if the layer shows a shooting screen with the middle clear enough for the tag to belong. */
int osdtext_tag_screen(const volatile uint8_t *layer, unsigned int pitch);

/* True if the line's rectangle holds nothing but the line's own ink, or nothing at all. */
int osdtext_tag_free(const struct osdtext *t, const volatile uint8_t *layer, unsigned int pitch,
		     unsigned int x, unsigned int y);

/* Writes the ink. */
void osdtext_tag_paint(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
		       unsigned int x, unsigned int y);

/* Clears the ink, but only while the rectangle is still the line's own: once something else has
   drawn there, its black and white pixels cannot be told from the ink, and all of it stays. */
void osdtext_tag_erase(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
		       unsigned int x, unsigned int y);

/* Takes t out column by column: a column the camera has drawn in since is left as it is. For a line
   a later screen covers in part (the playback menu over RAW Data Edit's dialog, test 54), which
   osdtext_tag_erase would leave whole. */
void osdtext_column_erase(const struct osdtext *t, volatile uint8_t *layer, unsigned int pitch,
			  unsigned int x, unsigned int y);
