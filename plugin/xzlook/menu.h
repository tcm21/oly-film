/* Film Look and Grain rows in the XZ-1's Picture Mode pages (menu.c). */
#ifndef XZLOOK_MENU_H
#define XZLOOK_MENU_H

#include <stdbool.h>
#include <stdint.h>

#define MENU_MODES 4u		/* the pages: Vivid, Natural, Muted (Flat), Portrait */
#define MENU_SLOTS 11u		/* looks every page offers */
#define MENU_NAME 20u		/* characters of a name, with the 0 */

/* main.c: a page's two choices, and the names. Grain: 0 off to 3 high. */
unsigned int menu_look(unsigned int mode);
void menu_look_set(unsigned int mode, unsigned int look);
unsigned int menu_grain(unsigned int mode);
void menu_grain_set(unsigned int mode, unsigned int level);
const char *menu_label(unsigned int look);

/* Adds the rows. slots: MENU_SLOTS looks for every page; own: one more for each page; looks: how many there are, 0 being off.
   What a page has now must be among its looks. 0, or why nothing was changed. */
#define MENU_ETABLE (-10)	/* a table of the camera's is not as expected */
int menu_start(const int32_t *slots, const uint8_t *own, unsigned int looks);

extern volatile uint32_t menu_changes;	/* choices made on the camera since start */

/* The rest is for the simulator test. */
#define MN_ITEMS 0x6F43281Cu	/* the menu's items, 40 bytes each */
#define MN_ITEM_WORDS 10u
#define MN_NAMES 0x6F42C910u	/* {u16 id, u16 text}: the names on the sub-pages */
#define MN_LAYOUT 0x6F3E58F8u	/* {u16 page, u16 place[8]}: which of the 8 lines a sub-page's rows take */
#define MN_MAY_SLOT 0x6F438680u	/* the settings object's table, +0x14: "may be changed" */
#define MN_MAY 0x6F15A46Au	/* the camera's function there */
#define MN_ID_LOOK 0x1300u	/* + mode: our items */
#define MN_ID_GRAIN 0x1310u
#define MN_ID_LOOKS 0x1320u	/* + look: values */
#define MN_ID_LEVELS 0x1340u	/* + level */
#define MN_ID_OFF 0x10D5u	/* the camera's own "Off" */
#define MN_TEXT 0x2000u		/* our text numbers: past the camera's 768, below 0x26FC, where the picture sizes begin */

#endif
