/* memcheck's state, shared with its simulator test (tests/sim/memcheck). */
#ifndef MEMCHECK_H
#define MEMCHECK_H

#include <stdint.h>

#define MC_SLICES 16u		/* a check is read in this many parts, a sleep before each */
#define MC_SLICE_TICKS 62	/* so about one check a second */
#define MC_NEEDED 240u		/* checks for a pass, as on the E-P2 */
#define MC_FIRST 5u		/* the check after which MEMSTART.LOG is written */
#define MC_FIRST_LAST 15u	/* and the last one it is tried at: then pictures may be taken */
#define MC_SHOOT_MS 330000u	/* no card write before this, unless a word changed */
#define MC_AGAIN_MS 60000u	/* and then one this often */
#define MC_LIST 8u		/* changed words named in the report */
#define MC_TEXT 1024u

struct mc_state {
	uint32_t lo, hi;		/* the watched words */
	uint32_t mark_lo, mark_hi;	/* the rest of the stack below us: how deep it was used */
	uint32_t top;			/* of the stack */
	uint32_t base, size;		/* our own image */
	uint32_t checks, ms;
	uint32_t changed, lowest, highest;	/* found by the last check */
	uint32_t first_check, most;	/* the first check that found any; the most in one check */
	uint32_t deepest;		/* lowest stack address used */
	uint32_t code_bad;		/* checks that found our own code changed */
	uint32_t writes, status;	/* card writes, the last one's status */
	uint32_t at[MC_LIST], value[MC_LIST];	/* at the first check that found any */
};

extern struct mc_state mc_st;
extern uint8_t mc_text[MC_TEXT];

#endif
