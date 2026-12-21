/* The look panel (panel.c): Look, Strength and Grain over live view, worked with the arrows. */
#include <stdbool.h>

struct osdname_screen;

/* Hooks the key driver's posts and starts the panel's task: 0, or the hook's error. */
int panel_start(void);
/* True once panel_start has succeeded. */
bool panel_ready(void);
/* The panel's lines are up. */
bool panel_open(void);
/* Opens or closes the panel. Safe in the Fn hook: it only notes the request. */
void panel_toggle(void);
/* One turn of the panel's task: queued keys, closing, drawing. */
void panel_tick(void);

/* The plugin's side (main.c): whether a menu is up or the mode locks the rows, the FILM LOOK row,
   and the strength and grain settings. */
bool fl_menu_up(struct osdname_screen *s);
bool fl_mode_locked(void);
unsigned int fl_row_count(void);
unsigned int fl_row_get(void);
void fl_row_set(unsigned int v);
const char *fl_row_label(unsigned int v);
int fl_amount_get(void);		/* 0..100 */
void fl_amount_step(int dir);		/* one step down (-1) or up (+1) */
/* RAW Data Edit's Execute / Cancel dialog: if it is up, steps its look pick by dir (-1, 1) and
   returns true, and the camera is not to get the key. Reads and writes RAM only. */
bool fl_raw_key(int dir);
int fl_grain_get(void);			/* thirds, 0..3 */
void fl_grain_step(int dir);
