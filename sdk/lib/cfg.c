/*
 * Plugin settings: reads C:\FILMFX.CFG, lines of name=value, into the declared options. Nothing is
 * ever written. Derived from fovea (NOTICE.md). CPU0 task context only.
 */
#include "cfg.h"

static struct {
	struct oly_cfg_stats st;
	char buf[OLY_CFG_BUF];	/* file text */
} fcfg;

/* s[0..n) equals the C string c. */
static bool fcfg_eq(const char *s, unsigned int n, const char *c)
{
	for (unsigned int i = 0; i < n; i++)
		if (c[i] != s[i])
			return false;
	return c[n] == 0;
}

/* -?[0-9]+ within min..max. */
static bool fcfg_parse_int(const char *s, unsigned int n, int32_t min, int32_t max, int32_t *out)
{
	bool neg = n && s[0] == '-';
	int32_t v = 0;

	if (n == neg || n > 10u)
		return false;
	for (unsigned int i = neg; i < n; i++) {
		if (s[i] < '0' || s[i] > '9' || v > 100000000)
			return false;
		v = v * 10 + s[i] - '0';
	}
	v = neg ? -v : v;
	if (v < min || v > max)
		return false;
	*out = v;
	return true;
}

static bool fcfg_parse_value(const struct oly_cfg_opt *o, const char *s, unsigned int n,
			     int32_t *v)
{
	switch (o->type) {
	case OLY_CFG_BOOL:
		if (fcfg_eq(s, n, "on"))
			*v = 1;
		else if (fcfg_eq(s, n, "off"))
			*v = 0;
		else
			return false;
		return true;
	case OLY_CFG_ENUM:
		for (int32_t i = 0; i <= o->max; i++) {
			if (fcfg_eq(s, n, o->names[i])) {
				*v = i;
				return true;
			}
		}
		return false;
	default:
		return fcfg_parse_int(s, n, o->min, o->max, v);
	}
}

/* One line; lines without '=' are skipped. */
static void fcfg_apply_line(const char *line, unsigned int len)
{
	const struct oly_cfg_opt *o;
	unsigned int eq;
	int32_t v;

	if (len && line[len - 1] == '\r')
		len--;
	for (eq = 0; eq < len && line[eq] != '='; eq++)
		;
	if (eq == 0 || eq == len)
		return;
	for (o = oly_cfg_start; o < oly_cfg_end; o++)
		if (fcfg_eq(line, eq, o->name))
			break;
	if (o == oly_cfg_end) {
		fcfg.st.unknown++;
		return;
	}
	if (!fcfg_parse_value(o, line + eq + 1, len - eq - 1, &v)) {
		fcfg.st.invalid++;
		return;
	}
	fcfg.st.applied++;
	*o->value = v;
}

int oly_cfg_init(void)
{
	void *fp;
	int n;
	unsigned int p, q;

	if (!oly_card_io_allowed())
		return OLY_CFG_ENOCARD;
	fp = oly_fopen(OLY_CFG_FILE, "r");
	if (!fp)
		return OLY_CFG_ENOFILE;
	n = oly_fread(fcfg.buf, 1, OLY_CFG_BUF, fp);
	oly_fclose(fp);
	if (n >= (int)OLY_CFG_BUF) {
		return OLY_CFG_ENOFILE;
	}
	for (p = 0; p < (unsigned int)n; p = q + 1) {
		for (q = p; q < (unsigned int)n && fcfg.buf[q] != '\n'; q++)
			;
		fcfg_apply_line(fcfg.buf + p, q - p);
	}
	fcfg.st.imported = true;
	return 0;
}

void oly_cfg_get_stats(struct oly_cfg_stats *out)
{
	*out = fcfg.st;
}
