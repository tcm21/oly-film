/*
 * memcheck: does anything else use the memory a plugin is loaded into? A card diagnostic (FILMDEV.BIN), for a new
 * camera, after the E-P2's canary test (docs/ep2-port.md, "Second camera test"). It installs no hook.
 *
 * Every free word from the end of this plugin to the middle of the loader task's stack is filled with a pattern
 * made from its address, then read back about once a second through the uncached alias: what is in the memory, not in
 * the cache. The pattern cannot cover the plugin itself, so that is kept small (neither the log nor the file layer with
 * its 64 KiB buffer is used) and its own code is summed at each check. The upper half of the stack is this task's: only
 * how deep it was used is reported.
 *
 * Without hooks it cannot see when the camera writes the card, and the camera's own writes are not safe against ours
 * (E-P2 camera test 25). So it writes by the clock:
 *
 *   MEMSTART.LOG  about 5 s after the start (tried until 15 s), before any picture;
 *   MEMCHECK.LOG  after 5 1/2 minutes, then every minute. Stop 5 minutes after switching on, then leave the camera alone.
 *
 * A changed word is written at once, one try, whatever the camera does: the test has failed then, and a freeze may follow.
 */
#include <oly.h>

#include "memcheck.h"

#define MC_PATTERN 0x5A17C0DEu
#define MC_HEADER 0x1Cu		/* FILMFX.BIN's header; the sum of the rest is at +0x10 */
#define MC_STACK 0x4000u	/* the loader task's, from OLY_REGION_END */
#define MC_MARGIN 0x400u	/* left alone below our own frame: calls and interrupts */

struct mc_save_req {		/* fat_save_file, as cameras/<id>/arch/file.c */
	uint32_t r0;
	uint16_t op, drive;	/* 0 = write a whole file; 0 = the SD card */
	uint32_t dir;		/* 0xFFFFFFFF = the drive's base directory */
	const char *path, *name;
	uint32_t buf, sectors, len;
	uint32_t rest[24];	/* the callee writes past the fields above: 0x80 bytes, as the firmware's own */
};
_Static_assert(sizeof(struct mc_save_req) == 0x80, "fat_save_file request");

extern char oly_bss_end[];

struct mc_state mc_st;
uint8_t mc_text[MC_TEXT] __attribute__((aligned(64)));
static struct mc_save_req mc_req;
static uint32_t mc_len;

static volatile uint32_t *mc_word(uint32_t a)
{
	return OLY_UNCACHED(a);
}

static void mc_fill(uint32_t lo, uint32_t hi)
{
	for (uint32_t a = lo; a < hi; a += 4)
		*mc_word(a) = a ^ MC_PATTERN;
}

/* Reads [lo, hi) and adds what changed to `now`. */
static void mc_scan(uint32_t lo, uint32_t hi, struct mc_state *now)
{
	for (uint32_t a = lo; a < hi; a += 4) {
		uint32_t v = *mc_word(a);

		if (v == (a ^ MC_PATTERN))
			continue;
		if (!now->changed)
			now->lowest = a;
		now->highest = a;
		if (now->changed < MC_LIST) {
			now->at[now->changed] = a;
			now->value[now->changed] = v;
		}
		now->changed++;
	}
}

static bool mc_code_ok(void)
{
	uint32_t sum = 0;

	for (uint32_t at = MC_HEADER; at < mc_st.size; at += 4)
		sum += *mc_word(mc_st.base + at);
	return sum == *mc_word(mc_st.base + 0x10);
}

static void mc_check(void)
{
	struct mc_state now = { 0 };
	uint32_t step = ((mc_st.hi - mc_st.lo) / MC_SLICES + 3u) & ~3u, lo = mc_st.lo, a;

	for (unsigned int i = 0; i < MC_SLICES; i++) {
		uint32_t hi = mc_st.hi - lo > step ? lo + step : mc_st.hi;

		oly_task_sleep(MC_SLICE_TICKS);
		mc_scan(lo, hi, &now);
		lo = hi;
	}
	mc_st.checks++;
	mc_st.changed = now.changed;
	if (now.changed) {
		mc_st.lowest = now.lowest;
		mc_st.highest = now.highest;
		if (!mc_st.first_check) {
			mc_st.first_check = mc_st.checks;
			memcpy(mc_st.at, now.at, sizeof(now.at));
			memcpy(mc_st.value, now.value, sizeof(now.value));
		}
		if (now.changed > mc_st.most)
			mc_st.most = now.changed;
	}
	if (!mc_code_ok())
		mc_st.code_bad++;
	for (a = mc_st.mark_lo; a < mc_st.deepest && *mc_word(a) == (a ^ MC_PATTERN); a += 4)
		;
	mc_st.deepest = a;
}

static void mc_put(const char *s)
{
	while (*s && mc_len < MC_TEXT)
		((volatile uint8_t *)OLY_UNCACHED(mc_text))[mc_len++] = *s++;
}

static void mc_num(const char *before, uint32_t v, unsigned int radix)
{
	char s[12];
	unsigned int i = sizeof(s) - 1;

	s[i] = 0;
	do {
		s[--i] = "0123456789ABCDEF"[v % radix];
		v /= radix;
	} while (v || (radix == 16 && i > sizeof(s) - 9));
	mc_put(before);
	mc_put(s + i);
}

static void mc_report(void)
{
	mc_len = 0;
	mc_put("memcheck: ");
	if (mc_st.first_check || mc_st.code_bad)
		mc_put("CHANGED, NOT PASSED");
	else if (mc_st.checks < MC_NEEDED)
		mc_put("nothing changed, too few checks yet");
	else
		mc_put("PASSED, nothing changed");
	mc_num("\r\nchecks ", mc_st.checks, 10);
	mc_num(" in ", mc_st.ms / 1000u, 10);
	mc_num(" s, needed ", MC_NEEDED, 10);
	mc_num("\r\nplugin at ", mc_st.base, 16);
	mc_num(", bytes ", mc_st.size, 10);
	mc_num(", its code changed in checks: ", mc_st.code_bad, 10);
	mc_num("\r\nwatched ", mc_st.lo, 16);
	mc_num(" to ", mc_st.hi, 16);
	mc_num("\r\nchanged words now ", mc_st.changed, 10);
	mc_num(", most ", mc_st.most, 10);
	mc_num("\r\nstack used at most ", mc_st.top - mc_st.deepest, 10);
	mc_num(" of ", MC_STACK, 10);
	mc_num("\r\ncard writes before this ", mc_st.writes, 10);
	mc_num(", last status ", mc_st.status, 16);
	if (mc_st.first_check) {
		mc_num("\r\nfirst seen at check ", mc_st.first_check, 10);
		mc_num("\r\nlast seen from ", mc_st.lowest, 16);
		mc_num(" to ", mc_st.highest, 16);
		for (unsigned int i = 0; i < MC_LIST && mc_st.at[i]; i++) {
			mc_num("\r\n  ", mc_st.at[i], 16);
			mc_num(" held ", mc_st.value[i], 16);
		}
	}
	mc_put("\r\nEND\r\n");
}

/* False if the card cannot be written now. */
static bool mc_save(const char *name)
{
	if (!oly_card_io_allowed())
		return false;
	mc_report();
	memset(&mc_req, 0, sizeof(mc_req));
	mc_req.dir = 0xFFFFFFFFu;
	mc_req.name = name;
	mc_req.buf = (uint32_t)OLY_UNCACHED(mc_text);
	mc_req.len = mc_len;
	oly_dcache_flush();
	mc_st.status = fw_fat_save_file(&mc_req) & 0xFFFFu;
	mc_st.writes++;
	return mc_st.status == 0;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	uint32_t local, from = OLY_TIMER_NOW(), us = 0, next = MC_SHOOT_MS;
	bool started = false, told = false;

	mc_st.base = load_base;
	mc_st.size = image_size;
	mc_st.top = OLY_REGION_END + MC_STACK;
	mc_st.lo = ((uint32_t)oly_bss_end + 63u) & ~63u;	/* a cache line with our .bss is not watched */
	mc_st.hi = mc_st.mark_lo = OLY_REGION_END + MC_STACK / 2;
	mc_st.mark_hi = mc_st.deepest = ((uint32_t)&local - MC_MARGIN) & ~63u;
	oly_dcache_flush();	/* no dirty line is written back over the pattern */
	mc_fill(mc_st.lo, mc_st.hi);
	mc_fill(mc_st.mark_lo, mc_st.mark_hi);

	for (;;) {
		uint32_t now;

		mc_check();
		now = OLY_TIMER_NOW();
		us += OLY_TIMER_ELAPSED(from, now);
		from = now;
		mc_st.ms += us / 1000u;
		us %= 1000u;

		if (!started && mc_st.checks >= MC_FIRST && mc_st.checks <= MC_FIRST_LAST)
			started = mc_save("MEMSTARTLOG");
		if (!told && (mc_st.first_check || mc_st.code_bad)) {
			told = true;	/* one try: the camera may be writing too */
			mc_save("MEMCHECKLOG");
		} else if (mc_st.ms >= next && mc_st.checks >= MC_NEEDED) {
			mc_save("MEMCHECKLOG");
			next = mc_st.ms + MC_AGAIN_MS;
		}
	}
}
