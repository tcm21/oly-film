/* Text over live view (osdname.c): the look's name, the look panel's lines and the look tag. */
#include <stdbool.h>
#include <stdint.h>

void osdname_start(void);
/* The tag that stays at the bottom left of the shooting screens: the task asks `text` for it, which
   returns NULL for none; the string must stay valid. Call before osdname_start. */
void osdname_tag(const char *(*text)(void));
/* RAW Data Edit's two lines, left of its Execute and Cancel buttons. `up` says whether that dialog
   is on screen; it is also asked from the display job, so it only reads RAM. While it is, the task
   asks `text` for the lines (the second may be NULL), which are copied. Call before
   osdname_start. */
/* RAW Data Edit's dialog, read off the screen: the parts of the shown buffer that are its
   (OSDTEXT_DIALOG_*, and OSDNAME_DIALOG_RAW for the title's letters once the rest is there). The
   dialog is up when all are. */
#define OSDNAME_DIALOG_RAW 16u
#define OSDNAME_DIALOG (OSDTEXT_DIALOG_ALL | OSDNAME_DIALOG_RAW)
unsigned int osdname_dialog_seen(void);
void osdname_dialog(bool (*up)(void), void (*text)(const char *line[2]));
/* Since the start, for the log: times the tag was found missing and painted again, by the task in
   the buffer on screen (seen as a flicker) and in the other one, and at a flip; times it was taken
   out for the screen, and times its text went away. */
struct osdname_tag_counts {
	uint32_t shown, other, flip, erased, lost;
};
void osdname_tag_counts(struct osdname_tag_counts *c);
/* Shows s, which must stay valid, for a moment. Safe in the Fn hook: it only notes the request. */
void osdname_show(const char *s);
/* Shows three lines until osdname_hide or a menu. All must stay valid while they are shown. */
void osdname_pin(const char *top, const char *middle, const char *bottom);
/* Takes the text off. Safe in a hook: it only notes the request. */
void osdname_hide(void);
/* True if the layer buffers are where they should be: without that nothing is drawn. */
bool osdname_ready(void);
/* How many times a menu took the screen from shown text. */
uint32_t osdname_covers(void);

/* What osdname_menu saw: the address on screen (0 before the first flip) and, if it is one of the
   two buffers, the opaque part of the middle box in per cent and whether both edges are opaque. */
struct osdname_screen {
	uint32_t shown;
	uint8_t opaque, edges;
};
/* True if a menu is on screen. False also when it cannot be told. Safe in the Fn hook. */
bool osdname_menu(struct osdname_screen *s);
/* True if the last flip was to the first buffer, which is when a directional menu (ISO, AF, WB,
   Drive) is up (camera test 74, from one run: not a menu flag). Used only by the Fn hook, which
   ignores Fn then. Not for the panel's own checks: its own drawing flips the buffers. */
bool osdname_dirmenu(void);
