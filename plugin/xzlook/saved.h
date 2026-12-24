/* The menu's choices over power-off (saved.c). */
#ifndef XZLOOK_SAVED_H
#define XZLOOK_SAVED_H

#include <stdbool.h>
#include <stdint.h>

#define SAVED_MODES 4u

/* One byte a picture mode: the look and its grain. base: what FILMFX.CFG says, without which now means nothing. */
#define SAVED_BYTE(look, grain) ((uint8_t)((look) | (grain) << 5))
#define SAVED_LOOK(b) ((b) & 0x1Fu)
#define SAVED_GRAIN(b) ((b) >> 5)

enum saved_state { SAVED_NONE, SAVED_FOUND, SAVED_OTHER_FILE, SAVED_NO_BLOCK };

/* now, if there is a record made with the same base */
enum saved_state saved_load(const uint8_t base[SAVED_MODES], uint8_t now[SAVED_MODES]);
/* Puts a record in the camera's settings, which it writes to flash itself, with its own, at power-off. Does nothing without
   the block saved_load looks for. */
void saved_store(const uint8_t base[SAVED_MODES], const uint8_t now[SAVED_MODES]);

/* The rest is for the simulator test. */
#define SV_BLOCK 0x6068BAE0u	/* the settings' block in RAM: {u16 version, u16 sum, u32 count}, then the values */
#define SV_SIZE 0x10000u
#define SV_USED 0xCA82u		/* the camera's values end here */
#define SV_AT 0xFF00u		/* ours */
#define SV_VERSION 0x6Cu
#define SV_DEVICE 0x6069BAF4u	/* pointer to the block's description: +0x10 its address, +0x14 its size */
#define SV_INDEX 0x606482A4u	/* {u16 tag, u16 count, u32 address} by tag >> 4 */
#define SV_PICTURE_MODE 0x9481u	/* a tag that is in this block */

struct saved_record {
	uint32_t magic;
	uint8_t base[SAVED_MODES], now[SAVED_MODES];
	uint32_t sum;
};

#endif
