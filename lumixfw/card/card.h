/* The film looks of the GF1 (firmware 1.22) and what the camera keeps about them. lumixfw/card.py writes the same layouts.
   Design: docs/notes/gf1/16-card-looks.md. */
#ifndef CARD_H
#define CARD_H

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;

#define MARK 0x314B4C47u	/* "GLK1" */
#define MODES 9u		/* film modes: Standard, Dynamic, Nature, Smooth, Nostalgic, Vibrant, then Standard, Dynamic, Smooth B&W */
#define FIRST_BW 6u
#define MOST 40u		/* looks */
#define NAME 14u		/* letters of an id or a label */
#define LEVELS 5u		/* contrast -2 to +2 */

struct look {
	u32 mark;
	char id[NAME + 2], label[NAME + 2];
	u8 bw;			/* 1: for the black and white film modes, with a curve only */
	u8 sign;		/* 1: the B&W sign fits after the name */
	u8 gain[2];		/* red, blue; 128 is 1 */
	s16 level[2];		/* red, blue black level of photos */
	u16 curve[LEVELS][35];
	u16 colour[LEVELS][2][8];	/* tungsten, daylight */
	s8 hue[LEVELS][2][24];
};

struct looks {			/* in flash */
	u32 mark, count;
	struct look look[];	/* number 1 is look[0]; number 0 is Off */
};

struct state {			/* in the RAM that starts as a copy of the image */
	u8 first[MODES];	/* the number of each film mode's look while nothing was picked: the image's */
	u8 slot[MODES];		/* and now; right only when `ready` is 1 */
	u8 names;		/* show the looks' names */
	u8 ready;
	u8 offered;		/* how many looks the dial offers, 0: all of them */
	u8 spare;
	u8 order[MOST];		/* their numbers, in the dial's order */
	u8 spare2[2];
	const struct look *own[MOST + 1];	/* a look from the card in place of the flashed one, or 0 */
};

struct kept {			/* in the camera's own settings, which it saves at power-off */
	u32 mark;
	u32 look[MODES];	/* `name_of` each film mode's look, 0: Panasonic's own */
	u32 sum;
};

extern const struct looks flashed;	/* link.ld gives the addresses */
extern volatile struct state state;
extern struct look room[MOST];
extern volatile struct kept kept;

/* Panasonic's functions, by way of stubs.S */
void *fw_open(const char *path, const char *mode);
int fw_read(void *to, void *file, u32 bytes);
int fw_close(void *file);
int fw_card_in(int card);
int fw_card_start(void);
int fw_mount(void *out);
int fw_unmount(int card);
int fw_take(int semaphore);
int fw_give(int semaphore);
int fw_hold(int task);
int fw_go_on(int task);
void fw_send_settings(void);
void fw_draw(u32 text, u32 font, u32 x, u32 y, u32 colour, u32 layer);
void fw_panel(u32 width, u32 height, u32 x, u32 y, u32 round, u32 colour, u32 layer);
u32 fw_width(u32 text, u32 font);

#endif
