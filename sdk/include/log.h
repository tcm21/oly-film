/*
 * Plugin logging for camera tests: text lines appended to C:\FILMFX.LOG. A call only stores the
 * format and its arguments; the lines are formatted and written by oly_log_flush.
 */
#ifndef _OLY_LOG_H
#define _OLY_LOG_H

#include <stdbool.h>
#include <stdint.h>

#define OLY_LOG_FILE "C:\\FILMFX.LOG"
/* Lines held between two flushes; further ones are dropped and counted in the file. */
#define OLY_LOG_RECORDS 512u
/* A formatted line, time stamp included, must stay shorter than this: it is not checked. */
#define OLY_LOG_LINE 192u

#define __OLY_LOG_PICK(a, b, c, d, e, f, g, h, i, n, ...) n
#define __OLY_LOG_NARGS(...) \
	__OLY_LOG_PICK(_ __VA_OPT__(, ) __VA_ARGS__, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define __OLY_LOG_ARGS4(a, b, c, d, ...) \
	(uint32_t)(a), (uint32_t)(b), (uint32_t)(c), (uint32_t)(d)

/*
 * oly_log(fmt, ...): one line, from any context, never blocks. fmt is a string literal (a
 * fw_sprintf format) with up to 4 32-bit arguments; a %s string must still be there at the next
 * flush. Before oly_log_start the line is dropped.
 */
#define oly_log(fmt, ...)								\
	do {										\
		_Static_assert(__OLY_LOG_NARGS(__VA_ARGS__) <= 4, "at most 4 log arguments"); \
		oly_log_rec(fmt, __OLY_LOG_ARGS4(__VA_ARGS__ __VA_OPT__(, ) 0, 0, 0, 0)); \
	} while (0)
void oly_log_rec(const char *fmt, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3);

/* Turns logging on, writes the boot line and starts the task that flushes every 2 s: 0, or -1 if
   the task could not be created. Call once, from a task. */
int oly_log_start(void);
/* From now on lines are written only while `ok` says so, and kept until then. */
void oly_log_gate(bool (*ok)(void));
/* Appends the held lines to the file. From a task; they are kept while the card cannot be written. */
void oly_log_flush(void);

#endif /* _OLY_LOG_H */
