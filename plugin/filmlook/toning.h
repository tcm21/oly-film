/*
 * A look's split toning on the three channel curve tables (R, G, B: the camera's gamma curve, 256
 * u32 each, 10 bit). No firmware calls, so it also builds and runs on the host
 * (tests/test_toning.py).
 */
#ifndef TONING_H
#define TONING_H

#include <stdbool.h>
#include <stdint.h>

#define TONING_N 256u
#define TONING_MAX 1023

/* Whether `pm` (shadow R, G, B then highlight R, G, B, per mille of full scale) at `strength` of
   100 changes anything. */
bool toning_any(const int8_t pm[6], int strength);

/* out[c * TONING_N + i] = the camera's curve g[i] with channel c's tint. */
void toning_make(volatile uint32_t *out, const volatile uint16_t *g, const int8_t pm[6], int strength);

#endif
