/* Film Look and Film Grain on the camera's Picture Mode pages, and the list of looks of any length (pages.c). */
#ifndef FILMLOOK_PAGES_H
#define FILMLOOK_PAGES_H

#include <stdint.h>

#define PAGES_LOOKS 25u		/* the most a list may have, OFF not counted */
#define PAGES_ETABLE (-100)	/* a table of the menu is not as expected: nothing was changed */

/* Puts the rows on the pages of Vivid, Natural, Muted and Portrait and makes setting 266's list OFF and the n names.
   0, PAGES_ETABLE or the hook's error. Once, before the menu is used. The names are copied. */
int pages_start(const char *const *names, unsigned int n);
/* Points the menu's text tables at the names, again if the camera has loaded them anew: how many of the two are right. */
unsigned int pages_names(void);
/* main.c's side: the page of this picture mode (0 Vivid, 1 Natural, 2 Muted, 3 Portrait) is about to open; -1: it has
   closed. In the task of the menu. */
void fl_page(int mode);

#endif
