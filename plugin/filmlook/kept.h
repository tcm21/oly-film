/* The look and grain of each picture mode over power-off (kept.c). */
#ifndef FILMLOOK_KEPT_H
#define FILMLOOK_KEPT_H

#include <stdint.h>

#define KEPT_MODES 4u	/* Vivid, Natural, Muted, Portrait */

/* One word a mode: a number made from the look's id, 0 for OFF, and the grain above it. By id, not by place in the
   list: with another list a word never means another look. */
#define KEPT_LOOK(w) ((w) & 0xFFFFFFu)
#define KEPT_GRAIN(w) ((w) >> 24)
#define KEPT_WORD(look, grain) ((look) | (uint32_t)(grain) << 24)

enum kept_state { KEPT_NONE, KEPT_FOUND, KEPT_NO_BLOCK };

/* The number of a look's id, never 0. */
uint32_t kept_id(const char *id);
/* now, if there is a record. First of the two: kept_store does nothing before it has found the block. */
enum kept_state kept_load(uint32_t now[KEPT_MODES]);
/* Puts a record in the camera's settings, which it writes to flash itself, with its own, at power-off. */
void kept_store(const uint32_t now[KEPT_MODES]);

/* The rest is for the simulator tests. */
#define KEPT_BLOCK 0x603D5FF8u	/* the settings' block in RAM: {u16 version, u16 sum, u32 count}, then the values */
#define KEPT_SIZE 0x10000u
#define KEPT_USED 0x6A26u	/* the camera's values end here */
#define KEPT_AT 0xFF00u		/* ours */
#define KEPT_BYTES 24u
#define KEPT_VERSION 0x4Bu
#define KEPT_DEVICE 0x603E600Cu	/* pointer to the block's description: +0x10 its address, +0x14 its size */
#define KEPT_INDEX 0x603927BCu	/* {u16 tag, u16 count, u32 address} by tag >> 4 */
#define KEPT_PICTURE_MODE 0x9481u

#endif
