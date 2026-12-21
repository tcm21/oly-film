/*
 * The looks of the card file C:\FILMFX.LKS, which replace flashed ones in RAM (main.c). Text:
 *
 *   looks=1
 *   # replace|id|label|menu name|matrix, 9 x Q12|sharpness,contrast,saturation[|warmth R,B]
 *   Gold200|MyFilm|My Film|MY FILM|3700,600,-204,150,3800,146,-300,500,3896|127,0,0
 *   Gold200|MyFilm|My Film|MY FILM|3700,600,-204,150,3800,146,-300,500,3896|127,0,0|38,40
 *   ...|127,0,0|38,40|-35,5
 *   ...|127,0,0|38,40|-35,5|0,0,0,0,0,0
 *
 * The last three fields are optional, and each is there only if the ones after it are: warmth (per
 * mille added to the R and B white balance gains, -300..300), Highlight and Shadow (tenths of a
 * step, -40..40), toning (shadow then highlight R, G, B, per mille, -100..100). A file without them
 * gives its look none, so older files stay valid.
 *
 * An entry replaces the flashed look `replace` (not the first, OFF) and is applied whole or not at
 * all. No firmware calls, so it also builds and runs on the host (tests/test_lookfile.py).
 */
#ifndef LOOKFILE_H
#define LOOKFILE_H

#include <stdbool.h>
#include <stdint.h>

#define LOOKFILE_PATH "C:\\FILMFX.LKS"	/* characters 5-8 of the name must read as above 0 */
#define LOOKFILE_BUF 8192u		/* the file must be smaller */
#define LOOKFILE_KEEP 127		/* a tone the camera keeps */
#define LOOKFILE_LOOKS 32u		/* at most: one bit each */
#define LOOKFILE_ID 14u
#define LOOKFILE_LABEL 14u
#define LOOKFILE_MENU 7u
#define LOOKFILE_WARMTH 300	/* -300..300 per mille */

struct lookfile_look {
	char id[LOOKFILE_ID + 1];
	char label[LOOKFILE_LABEL + 1];
	char menu[LOOKFILE_MENU + 1];
	int16_t mat[9];
	int8_t tone[3];		/* sharpness, contrast, saturation: -2..2 or LOOKFILE_KEEP */
	int16_t warmth[2];	/* R, B white balance gain, per mille */
	int8_t curve[2];	/* Highlight, Shadow, tenths of a step */
	int8_t toning[6];	/* shadow then highlight R, G, B, per mille */
};

struct lookfile_stats {
	uint32_t applied, refused;
	bool version;		/* the file says looks=1: otherwise nothing is applied */
};

/* Applies text[0..len) to looks[0..count), which hold the flashed looks; flashed_ids are their ids
   as flashed. */
void lookfile_apply(const char *text, unsigned int len, struct lookfile_look *looks,
		    const char *const *flashed_ids, unsigned int count, struct lookfile_stats *st);

#endif
