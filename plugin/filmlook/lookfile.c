/* The parser of the card file of looks: lookfile.h. looklab/card.py holds the same rules. */
#include "lookfile.h"

#define ONE 4096
#define FIELDS 6u		/* the fields every entry has */
#define FIELDS_MAX 9u	/* with warmth, curve and toning */
#define TONE_MAX 2
#define CURVE_MAX 40	/* -40..40 tenths of a step */
#define TONING_MAX 100	/* per mille */

struct span {
	const char *s;
	unsigned int n;
};

static bool equals(struct span a, const char *c)
{
	for (unsigned int i = 0; i < a.n; i++)
		if (!c[i] || c[i] != a.s[i])
			return false;
	return !c[a.n];
}

/* Cuts s at `sep` into exactly `count` parts. */
static bool split(struct span s, char sep, struct span *part, unsigned int count)
{
	unsigned int k = 0, from = 0;

	for (unsigned int i = 0; i <= s.n; i++) {
		if (i < s.n && s.s[i] != sep)
			continue;
		if (k == count)
			return false;
		part[k].s = s.s + from;
		part[k++].n = i - from;
		from = i + 1;
	}
	return k == count;
}

/* Cuts s at `sep` into 1..max parts; returns how many, or 0 if there are more. */
static unsigned int cut(struct span s, char sep, struct span *part, unsigned int max)
{
	unsigned int k = 0, from = 0;

	for (unsigned int i = 0; i <= s.n; i++) {
		if (i < s.n && s.s[i] != sep)
			continue;
		if (k == max)
			return 0;
		part[k].s = s.s + from;
		part[k++].n = i - from;
		from = i + 1;
	}
	return k;
}

/* -?[0-9]+ within min..max. */
static bool number(struct span a, int32_t min, int32_t max, int32_t *out)
{
	bool neg = a.n && a.s[0] == '-';
	int32_t v = 0;

	if (a.n == neg || a.n > 6u)
		return false;
	for (unsigned int i = neg; i < a.n; i++) {
		if (a.s[i] < '0' || a.s[i] > '9')
			return false;
		v = v * 10 + a.s[i] - '0';
	}
	v = neg ? -v : v;
	if (v < min || v > max)
		return false;
	*out = v;
	return true;
}

static bool alnum(char c)
{
	return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static bool id_ok(struct span a)
{
	bool any = false;

	if (a.n > LOOKFILE_ID)
		return false;
	for (unsigned int i = 0; i < a.n; i++) {
		if (!alnum(a.s[i]) && a.s[i] != '_')
			return false;
		any = any || a.s[i] != '_';
	}
	return any;
}

/* 1..most characters that the on-screen font (osdtext.c) draws. */
static bool name_ok(struct span a, unsigned int most)
{
	static const char other[] = " -.<>%/";

	if (!a.n || a.n > most)
		return false;
	for (unsigned int i = 0; i < a.n; i++) {
		unsigned int k = 0;

		if (alnum(a.s[i]))
			continue;
		while (other[k] && other[k] != a.s[i])
			k++;
		if (!other[k])
			return false;
	}
	return true;
}

static void copy(char *to, struct span a)
{
	unsigned int i;

	for (i = 0; i < a.n; i++)
		to[i] = a.s[i];
	to[i] = 0;
}

/* One entry line; `done` holds a bit for each look already replaced. */
static bool entry(struct span line, struct lookfile_look *looks, const char *const *flashed_ids,
		  unsigned int count, uint32_t *done)
{
	struct span f[FIELDS_MAX], m[9], t[3], w[2], c[2], o[6];
	struct lookfile_look l;
	unsigned int at, own, n;
	int32_t v;

	n = cut(line, '|', f, FIELDS_MAX);
	if (n < FIELDS)
		return false;
	/* 7 fields: warmth; 8: also Highlight and Shadow; 9: also toning. A field is there only when the
	   ones after it are not missing, so the 6 and 7 field entries of older files stay as they were. */
	bool warm = n >= 7, curve = n >= 8, toned = n >= 9;

	if (!split(f[4], ',', m, 9) || !split(f[5], ',', t, 3))
		return false;
	if (warm && !split(f[6], ',', w, 2))
		return false;
	if (curve && !split(f[7], ',', c, 2))
		return false;
	if (toned && !split(f[8], ',', o, 6))
		return false;
	for (at = 1; at < count && !equals(f[0], flashed_ids[at]); at++)
		;
	if (at >= count || (*done & (1u << at)))
		return false;
	/* the new id: the replaced look's, or one that no look has or had */
	if (!id_ok(f[1]) || !name_ok(f[2], LOOKFILE_LABEL) || !name_ok(f[3], LOOKFILE_MENU))
		return false;
	for (own = 0; own < count; own++)
		if (own != at && (equals(f[1], flashed_ids[own]) || equals(f[1], looks[own].id)))
			return false;
	for (unsigned int i = 0; i < 9; i++) {
		if (!number(m[i], -32768, 32767, &v))
			return false;
		l.mat[i] = (int16_t)v;
	}
	for (unsigned int r = 0; r < 3; r++)
		if (l.mat[3 * r] + l.mat[3 * r + 1] + l.mat[3 * r + 2] != ONE)
			return false;
	for (unsigned int i = 0; i < 3; i++) {
		if (!number(t[i], -TONE_MAX, LOOKFILE_KEEP, &v) ||
		    (v > TONE_MAX && v != LOOKFILE_KEEP))
			return false;
		l.tone[i] = (int8_t)v;
	}
	for (unsigned int i = 0; i < 2; i++) {
		if (!warm) {
			l.warmth[i] = 0;
		} else if (number(w[i], -LOOKFILE_WARMTH, LOOKFILE_WARMTH, &v)) {
			l.warmth[i] = (int16_t)v;
		} else {
			return false;
		}
	}
	for (unsigned int i = 0; i < 2; i++) {
		if (!curve) {
			l.curve[i] = 0;
		} else if (number(c[i], -CURVE_MAX, CURVE_MAX, &v)) {
			l.curve[i] = (int8_t)v;
		} else {
			return false;
		}
	}
	for (unsigned int i = 0; i < 6; i++) {
		if (!toned) {
			l.toning[i] = 0;
		} else if (number(o[i], -TONING_MAX, TONING_MAX, &v)) {
			l.toning[i] = (int8_t)v;
		} else {
			return false;
		}
	}
	copy(looks[at].id, f[1]);
	copy(looks[at].label, f[2]);
	copy(looks[at].menu, f[3]);
	for (unsigned int i = 0; i < 9; i++)
		looks[at].mat[i] = l.mat[i];
	for (unsigned int i = 0; i < 3; i++)
		looks[at].tone[i] = l.tone[i];
	for (unsigned int i = 0; i < 2; i++)
		looks[at].warmth[i] = l.warmth[i];
	for (unsigned int i = 0; i < 2; i++)
		looks[at].curve[i] = l.curve[i];
	for (unsigned int i = 0; i < 6; i++)
		looks[at].toning[i] = l.toning[i];
	*done |= 1u << at;
	return true;
}

void lookfile_apply(const char *text, unsigned int len, struct lookfile_look *looks,
		    const char *const *flashed_ids, unsigned int count, struct lookfile_stats *st)
{
	uint32_t done = 0;
	unsigned int p, q;

	st->applied = st->refused = 0;
	st->version = false;
	if (count > LOOKFILE_LOOKS)
		return;
	for (p = 0; p < len; p = q + 1) {
		struct span line;

		for (q = p; q < len && text[q] != '\n'; q++)
			;
		line.s = text + p;
		line.n = q - p;
		if (line.n && line.s[line.n - 1] == '\r')
			line.n--;
		if (!line.n || line.s[0] == '#')
			continue;
		if (!st->version) {
			if (!equals(line, "looks=1"))
				return;
			st->version = true;
		} else if (entry(line, looks, flashed_ids, count, &done)) {
			st->applied++;
		} else {
			st->refused++;
		}
	}
}
