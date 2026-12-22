/* RAW Data Edit's dialog: the photo behind it in the picked look (preview.c). */
#ifndef FILMLOOK_PREVIEW_H
#define FILMLOOK_PREVIEW_H

#include <stdbool.h>
#include <stdint.h>

int preview_start(void);		/* the task: its id, or an error */
/* From the hook on img_exec, before each pass: notes the camera's picture passes. */
void preview_note(const void *ctrl);
/* From the hook on the key driver's posts, for each: true if the camera gets this one later. OK (Execute or
   Cancel) waits until our read or develop is over and all memory is back. RAM only. */
bool preview_hold(const uint32_t key[3], unsigned int timeout);
/* A pass of ours: the develop into our buffer, or the convert out of it. */
bool preview_own(const void *ctrl);
/* The convert out of our buffer: the look is in the picture already. */
bool preview_convert(const void *ctrl);
/* The dialog is up or was a moment ago: we may read the card, or Execute read and write it. No log now. */
bool preview_busy(void);
/* For camera tests: what it is doing or why there is no preview, short enough for the dialog; or null. */
const char *preview_status(void);
void preview_tick(void);		/* one turn of the task */

/* main.c: whether the plugin has a look to give the dialog, its pick (0: CURRENT), and the live view
   builds so far */
bool fl_raw_allowed(void);
unsigned int fl_raw_pick(void);
uint32_t fl_live_builds(void);
/* panel.c: posts a held key to the camera, past our hook */
void panel_post(const uint32_t key[3], unsigned int timeout);

/* The rest is for the simulator test (tests/sim/preview). */
#define PV_BLOCK 0x278C00u		/* of the JPEG heap */
#define PV_BLOCKS 3u			/* one for the develop, two for the photo as it was */
#define PV_W 1280u			/* the largest develop: 1280 x 960 fits a block */
#define PV_H 960u
#define PV_FRAMES 4u			/* the display's picture frames */
#define PV_FRAME_LOW 0xADE1E400u
#define PV_FRAME_SIZE 0x3F4800u
#define PV_PITCH 1920u			/* pixels, 2 bytes each */
#define PV_ROWS 1080u
_Static_assert(PV_W * PV_H * 2u <= PV_BLOCK, "the develop fits its block");
#define PV_GONE 3u			/* turns without the dialog before it counts as gone */
#define PV_QUIET_US 15000000u		/* no log for this long after the dialog */
#define PV_LEFT_US 2000000u		/* after a dialog left without OK */
#define PV_STOP_US 500000u		/* for a load of the camera's to stop */
#define PV_TURNS 8u
#define PV_TURN_W 960u			/* the develop of a photo to be turned: all multiples of 16 */
#define PV_TURN_H 720u
#define PV_NOTES 8u
#define PV_REDRAWS 5u			/* times the camera may draw over us in one dialog */

enum pv_state { PV_IDLE, PV_LOADED, PV_SKIP };
enum pv_why {
	PV_OK, PV_NO_FRAME, PV_NO_PASS, PV_SHAPE, PV_RATIO, PV_CARD, PV_NO_RAW, PV_NO_FRAMES, PV_NO_HEAP,
	PV_LOAD, PV_DEVELOP, PV_TURN, PV_CONVERT, PV_REDRAWN, PV_WHYS
};

/* the camera's last pass into a display frame */
struct pv_pass {
	volatile uint32_t n;		/* counts up by 2; odd while the rest is written */
	uint32_t flags;
	uint16_t src_w, src_h, box_w, box_h;
	uint16_t x, y, w, h;		/* where in the frame */
	uint8_t mode;
	uint8_t turn;			/* its source was turned: 3, 6 or 8 as in EXIF; else 0 */
};

/* pictures the camera has turned in memory */
struct pv_turned {
	uint32_t at;
	uint8_t turn;
};

struct pv_note {			/* the last passes into any of the frames, for the log */
	uint32_t out, at, size;
	uint8_t mode;
};

struct preview_state {
	struct pv_pass pass[PV_FRAMES];
	struct pv_pass on;		/* a copy: the photo we draw over */
	uint32_t shown_at;		/* the display's address then */
	uint32_t buf;			/* our blocks, or 0 */
	uint32_t live;			/* live view builds when the dialog came up */
	uint32_t cancel;		/* stays 0 */
	uint32_t us[4];			/* load, develop, save, convert */
	uint16_t raw;			/* the raw frame's id, or 0 */
	uint16_t dw, dh;
	const char *volatile step;	/* what the task is in the middle of */
	uint8_t state, why, shown, missed, redraws;
	bool have;			/* the photo as it was is in our buffer */
	volatile bool up, leave, busy;
	bool stopping;			/* the camera's stop flag was set; since when */
	uint32_t stop_at;
	volatile bool held, released;	/* OK waits here, and its release */
	volatile bool after;		/* PV_QUIET_US from last are not over */
	uint32_t last;			/* timer when the dialog was last up */
	uint32_t key[2][3];		/* OK's press and release as the key driver posted them */
	unsigned int timeout;
	struct pv_turned turned[PV_TURNS];
	uint32_t turns;
	struct pv_note note[PV_NOTES];
	uint32_t notes;
};
extern struct preview_state pv;

#endif
