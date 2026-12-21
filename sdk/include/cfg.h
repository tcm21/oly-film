/*
 * Plugin settings. A plugin declares options at file scope; oly_cfg_init sets them from
 * C:\FILMFX.CFG. Derived from fovea (NOTICE.md). Reading a value is a plain load from any context.
 */
#ifndef _OLY_CFG_H
#define _OLY_CFG_H

#include <stdbool.h>
#include <oly.h>

enum oly_cfg_type {
	OLY_CFG_BOOL,
	OLY_CFG_INT,
	OLY_CFG_ENUM,
};

struct oly_cfg_opt {
	const char *name;		/* "filmlook.slot1": the name in the file */
	int32_t *value;			/* the live value, a plain global of the module */
	int32_t min, max;		/* BOOL: 0..1; ENUM: 0..count-1 */
	const char *const *names;	/* ENUM: one name per value */
	uint8_t type;			/* enum oly_cfg_type */
};

#define OLY_CFG_FILE "C:\\FILMFX.CFG"
#define OLY_CFG_BUF 4096u		/* the file must be smaller */

#define __OLY_CFG_SECTION __attribute__((section(".oly_cfg"), used, aligned(4), no_reorder))
#define __OLY_CFG_COUNT(a) (sizeof(a) / sizeof((a)[0]))

/*
 * Declarations, file scope. `sym` becomes `int32_t sym` (the value) and `oly_cfg_<sym>` (the
 * descriptor, in .oly_cfg).
 */
#define __OLY_CFG_OPT(sym, nm, typ, d, lo, hi, nms)					\
	int32_t sym = (d);								\
	const struct oly_cfg_opt oly_cfg_##sym __OLY_CFG_SECTION = {		\
		.name = (nm), .value = &sym, .min = (lo), .max = (hi), .names = (nms),	\
		.type = (typ) }

#define OLY_CFG_BOOL(sym, name, def) __OLY_CFG_OPT(sym, name, OLY_CFG_BOOL, def, 0, 1, 0)
#define OLY_CFG_INT(sym, name, def, min, max) \
	__OLY_CFG_OPT(sym, name, OLY_CFG_INT, def, min, max, 0)
/* names: a `static const char *const x[]` array, one name per value (no spaces, no '='). */
#define OLY_CFG_ENUM(sym, name, def, names) \
	__OLY_CFG_OPT(sym, name, OLY_CFG_ENUM, def, 0, (int32_t)__OLY_CFG_COUNT(names) - 1, \
			names)

#define OLY_CFG_ENOFILE	(-1)	/* no file, or too large: defaults */
#define OLY_CFG_ENOCARD	(-2)	/* card gate closed: defaults */

/* Reads the file once, before the hooks that read options are installed. CPU0 task.
   0, OLY_CFG_ENOFILE or OLY_CFG_ENOCARD. */
int oly_cfg_init(void);

/* The options, in link order (link.ld). */
extern const struct oly_cfg_opt oly_cfg_start[], oly_cfg_end[];

struct oly_cfg_stats {
	uint32_t applied;	/* lines that set an option */
	uint32_t invalid;	/* known names with a bad value: ignored */
	uint32_t unknown;	/* unknown names: ignored */
	bool imported;		/* C:\FILMFX.CFG was read */
};

void oly_cfg_get_stats(struct oly_cfg_stats *out);

#endif /* _OLY_CFG_H */
