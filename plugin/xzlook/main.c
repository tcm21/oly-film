/*
 * xzlook: the first film looks on the XZ-1 (camera test 5). The way is filmlook's (its main.c): around the camera's two
 * curve block builders, for live view and stills, the look's matrix goes on top of the camera's own, its contrast,
 * sharpness and saturation replace the picture mode's, its warmth scales the red and blue gains, and its Highlight and
 * Shadow move the tone curve the camera chose. After the camera has uploaded the pass's curves, the look's toning
 * (Ektachrome, Kodachrome, Velvia) goes on top of the gamma curve, into the three channel tables.
 *
 * The picture mode picks the look:
 *
 *   Vivid -> xzlook.vivid (TealOrange), Flat -> xzlook.flat (Portra400), Portrait -> xzlook.portrait (ReggiePortra),
 *   Natural -> xzlook.natural (Off: the camera's own picture). Monotone is never touched.
 *
 * FILMFX.CFG in the card root changes them, for example xzlook.flat=Gold200, and so do the Film Look and Grain rows in the
 * Picture Mode pages of the menu (menu.c); those are kept over power-off (saved.c) until the file says something else. With a look the build sees Natural, gradation
 * Normal, instead of the mode that picked it: the look was made for Natural, and the curve, the 6-colour stage and the
 * sharpening all follow that one byte of the work block. The byte goes back after the build. The builder compares the work
 * block with what it used last, and that is what it is given here, so nothing goes stale.
 *
 * A full-size photo with a look also gets the camera's own grain texture (grain.c, camera test 10), up to ISO 800:
 * xzlook.grain=off, low, standard or high (the default). Live view, movies and photos without a look have none.
 *
 * Art filters and scene modes stay stock.
 *
 * It writes nothing to the card, but with xzlook.log=on: FILMFX.LOG, once 60 s after the last still (the camera's own writes
 * are not safe against ours, E-P2 camera test 25). Then no movies: their frames look like live view from here.
 */
#include <oly.h>
#include <cfg.h>
#include <log.h>

#include "../filmlook/tonecurve.h"
#include "../filmlook/toning.h"
#include "grain.h"
#include "menu.h"
#include "saved.h"
#include "xzlook.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "../filmlook/film_looks.h"
#pragma GCC diagnostic pop

#ifndef OLY_WORK_SHARP		/* the E-P2's places, so that it builds there too; the XZ-1's are in its oly_target.h */
#define OLY_WORK_SHARP 0x1Du
#define OLY_WORK_PICMODE 0x25u
#define OLY_PARAM_GAIN_R 0x22u
#define OLY_PARAM_GAIN_B 0x28u
#define OLY_CURVE_LOADED 0x6038A170u
#endif

#define XL_OFF 0
#define XL_NATURAL 1u
#define XL_MONOTONE 4u
#define XL_KODACHROME 5u
#define XL_CONTRAST (OLY_WORK_SHARP + 1u)
#define XL_GRADATION (OLY_WORK_SHARP + 2u)
#define XL_EXPOSE (OLY_WORK_SHARP + 3u)
#define XL_SATURATION (OLY_WORK_SHARP + 4u)
#define XL_SCENES 8u		/* ucExpose from here on: scene modes and art filters (P is 3, test 4) */
#define XL_ART 0x20000000u	/* ctrl +0x34: an art filter pass */
#define XL_PARAM_EXPOSE 0x63u	/* IMG_PARAM: ucExpose and the picture mode, which FUN_6ed3ff71 puts in the work block, */
#define XL_PARAM_PICMODE 0x67u	/* the mode by way of a table: 0 and 1 Vivid, 2 Natural, 3 Flat, 4 Portrait, 5 Monotone */
#define XL_MAT 0x38u		/* block: 9 s16, 1.0 = 0x80 */
#define XL_CURVE 0xE0u		/* block: the tone curve's address */
#define XL_NO_CURVE 0x7F	/* main_film_curves: the look has none */
#define XL_TONE_DARK 20u	/* gamma curve inputs for the log: about a third and two thirds of full scale, where the tints peak */
#define XL_TONE_LIGHT 64u
#define XL_LIMIT 0x200		/* as filmlook */
#define XL_QUIET_US 60000000u

struct xl_state xl_st;
struct tonecurve_slots xl_curves;

OLY_CFG_ENUM(xl_vivid, "xzlook.vivid", 19, main_film_ids);	/* TealOrange */
OLY_CFG_ENUM(xl_natural, "xzlook.natural", XL_OFF, main_film_ids);
OLY_CFG_ENUM(xl_flat, "xzlook.flat", 1, main_film_ids);		/* Portra400 */
OLY_CFG_ENUM(xl_portrait, "xzlook.portrait", 2, main_film_ids);	/* ReggiePortra */
static const char *const xl_grains[] = { "off", "low", "standard", "high" };
OLY_CFG_ENUM(xl_grain, "xzlook.grain", 3, xl_grains);
static OLY_CFG_BOOL(xl_menu, "xzlook.menu", 1);
/* the looks the menu offers: xzlook.menu1 to xzlook.menu11, off leaves one out */
#define XL_SLOT(n, def) static OLY_CFG_ENUM(xl_slot##n, "xzlook.menu" #n, def, main_film_ids)
XL_SLOT(1, 1);		/* Portra400 */
XL_SLOT(2, 2);		/* ReggiePortra */
XL_SLOT(3, 3);		/* Gold200 */
XL_SLOT(4, 7);		/* Ektar100 */
XL_SLOT(5, 5);		/* Kodachrome */
XL_SLOT(6, 8);		/* Velvia */
XL_SLOT(7, 12);		/* ClassicNeg */
XL_SLOT(8, 13);		/* Cinestill */
XL_SLOT(9, 19);		/* TealOrange */
XL_SLOT(10, 22);	/* TriX */
XL_SLOT(11, 24);	/* AcrosR */
uint8_t xl_grain_of[MENU_MODES];	/* each mode's grain: xzlook.grain, then the menu's */
static OLY_CFG_BOOL(xl_logging, "xzlook.log", 0);

const int16_t *xl_matrix(unsigned int look)
{
	return main_film_mat[look];
}

static int32_t xl_q12(int32_t a)
{
	return a >= 0 ? (a + 2048) >> 12 : -((-a + 2048) >> 12);
}

static int32_t xl_abs(int32_t v)
{
	return v < 0 ? -v : v;
}

/* out = L x M, filmlook's fl_compose: each row's rounding goes into its largest entry, m1 and m7 are even as the
   firmware's normalizer leaves them. False if an entry reaches XL_LIMIT. */
bool xl_compose(int16_t *out, const int16_t *l, const int16_t *m)
{
	int32_t msum[3];

	for (unsigned int k = 0; k < 3; k++)
		msum[k] = m[3 * k] + m[3 * k + 1] + m[3 * k + 2];
	for (unsigned int r = 0; r < 3; r++) {
		int32_t want = 0, got = 0, v[3];
		unsigned int big = 0;

		for (unsigned int k = 0; k < 3; k++)
			want += l[3 * r + k] * msum[k];
		want = xl_q12(want);
		for (unsigned int c = 0; c < 3; c++) {
			int32_t acc = 0;

			for (unsigned int k = 0; k < 3; k++)
				acc += l[3 * r + k] * m[3 * k + c];
			v[c] = xl_q12(acc);
			got += v[c];
			if (xl_abs(v[c]) > xl_abs(v[big]))
				big = c;
		}
		v[big] += want - got;
		if (r != 1 && big != 1 && (v[1] & 1)) {
			v[1] -= 1;
			v[big] += 1;
		}
		for (unsigned int c = 0; c < 3; c++) {
			if (xl_abs(v[c]) >= XL_LIMIT)
				return false;
			out[3 * r + c] = (int16_t)v[c];
		}
	}
	return true;
}

static bool xl_art(uint32_t ctrl, unsigned int expose)
{
	return (oly_rd32(ctrl + 0x34) & XL_ART) || expose >= XL_SCENES;
}

/* The look a picture mode picks, or off. */
static unsigned int xl_mode_look(unsigned int picmode)
{
	uint32_t look;

	switch (picmode) {
	case 0:
		look = (uint32_t)xl_vivid;
		break;
	case XL_NATURAL:
		look = (uint32_t)xl_natural;
		break;
	case 2:
		look = (uint32_t)xl_flat;
		break;
	case 3:
		look = (uint32_t)xl_portrait;
		break;
	default:
		return XL_OFF;
	}
	return look < MAIN_FILM_N ? look : XL_OFF;
}

/* The look of this pass, or off. */
static unsigned int xl_pick(uint32_t ctrl, const volatile uint8_t *work)
{
	if (xl_art(ctrl, work[XL_EXPOSE])) {
		xl_st.art++;
		return XL_OFF;
	}
	return xl_mode_look(work[OLY_WORK_PICMODE]);
}

/* The menu's rows: page 0 Vivid, 1 Natural, 2 Flat (Muted there), 3 Portrait, as the work block counts them. */
static int32_t *const xl_looks[MENU_MODES] = { &xl_vivid, &xl_natural, &xl_flat, &xl_portrait };

unsigned int menu_look(unsigned int mode)
{
	return xl_mode_look(mode);
}

/* What FILMFX.CFG gave, and what is chosen now, as saved.c keeps them */
_Static_assert(MAIN_FILM_N <= 32 && MENU_MODES == SAVED_MODES, "a byte a mode");
static uint8_t xl_base[MENU_MODES];

static void xl_choices(uint8_t *to)
{
	for (unsigned int i = 0; i < MENU_MODES; i++)
		to[i] = SAVED_BYTE(xl_mode_look(i), xl_grain_of[i]);
}

static void xl_keep(void)
{
	uint8_t now[MENU_MODES];

	xl_choices(now);
	saved_store(xl_base, now);
}

void menu_look_set(unsigned int mode, unsigned int look)
{
	if (look < MAIN_FILM_N)
		*xl_looks[mode] = (int32_t)look;
	xl_keep();
}

unsigned int menu_grain(unsigned int mode)
{
	return xl_grain_of[mode];
}

void menu_grain_set(unsigned int mode, unsigned int level)
{
	if (level <= GRAIN_LEVELS)
		xl_grain_of[mode] = (uint8_t)level;
	xl_keep();
}

/* The kept choices in place of the file's. A look the menu does not offer (its slots changed) stays the file's: the menu has
   to know the look of every page. */
enum saved_state xl_restore(const int32_t *slots)
{
	uint8_t kept[MENU_MODES];
	enum saved_state found;

	xl_choices(xl_base);
	found = saved_load(xl_base, kept);
	if (found != SAVED_FOUND)
		return found;
	for (unsigned int i = 0; i < MENU_MODES; i++) {
		unsigned int look = SAVED_LOOK(kept[i]);
		bool offered = !look || look == SAVED_LOOK(xl_base[i]);

		for (unsigned int k = 0; k < MENU_SLOTS; k++)
			offered |= look == (uint32_t)slots[k];
		if (offered && look < MAIN_FILM_N)
			*xl_looks[i] = (int32_t)look;
		if (SAVED_GRAIN(kept[i]) <= GRAIN_LEVELS)
			xl_grain_of[i] = SAVED_GRAIN(kept[i]);
	}
	return found;
}

const char *menu_label(unsigned int look)
{
	return look == XL_KODACHROME ? "Kodachrome" : main_film_labels[look];	/* "Kodachrome 64" touches the edge (test 12) */
}

/* For grain.c, before the still is built: does its picture mode pick a look? */
unsigned int grain_level(const uint32_t *ctrl)
{
	uint32_t param = ctrl[0x3C / 4];
	unsigned int pm;

	if ((param >> 28 != 0x6 && param >> 28 != 0xA) || (param & 3))
		return 0;
	pm = oly_rd8(param + XL_PARAM_PICMODE);
	if (pm > XL_PICMODES || xl_art((uint32_t)ctrl, oly_rd8(param + XL_PARAM_EXPOSE)))
		return 0;
	pm = pm ? pm - 1 : 0;
	return xl_mode_look(pm) == XL_OFF ? 0 : xl_grain_of[pm];
}

/* One gain and the look's per mille of it. */
static uint16_t xl_gain(uint16_t g, int32_t pm)
{
	int32_t v = g + (int32_t)g * pm / 1000;

	return (uint16_t)(v > 0xFFFF ? 0xFFFF : v);
}

/* The look's matrix on the camera's. */
static bool xl_apply(uint32_t blk, unsigned int look, struct xl_rec *rec)
{
	volatile int16_t *m = (volatile int16_t *)(blk + XL_MAT);
	int16_t in[9], out[9];

	for (unsigned int i = 0; i < 9; i++)
		rec->stock[i] = rec->ours[i] = in[i] = m[i];
	if (look == XL_OFF)
		return false;
	for (unsigned int r = 0; r < 3; r++)
		if (in[3 * r] + in[3 * r + 1] + in[3 * r + 2] != 0x80) {
			xl_st.odd++;
			return false;
		}
	if (!xl_compose(out, xl_matrix(look), in)) {
		xl_st.range++;
		return false;
	}
	for (unsigned int i = 0; i < 9; i++)
		rec->ours[i] = m[i] = out[i];
	return true;
}

/* The look's Highlight and Shadow on the curve the camera chose. The builder writes the address anew each time, so nothing
   compounds. The camera's own curve is only read. */
static void xl_curve(uint32_t blk, unsigned int look, unsigned int live, struct xl_rec *rec)
{
	static uint16_t made[2][TONECURVE_N];	/* apart: a still's build may break into live view's */
	const int8_t *hs = main_film_curves[look];
	int32_t h = hs[0] == XL_NO_CURVE ? 0 : hs[0], s = hs[1] == XL_NO_CURVE ? 0 : hs[1];
	const volatile uint16_t *stock;
	const uint16_t *ours;
	uint32_t at = oly_rd32(blk + XL_CURVE), psw;

	rec->curve = rec->our_curve = at;
	if (look == XL_OFF || (!h && !s))
		return;
	if (at >> 28 != 0x6 || (at & 1)) {
		xl_st.no_curve++;
		return;
	}
	stock = (const volatile uint16_t *)at;
	tonecurve_make(made[live], stock, h, s);
	psw = oly_irq_save();
	ours = tonecurve_slot(&xl_curves, made[live], (const uint16_t *)oly_rd32(OLY_CURVE_LOADED));
	oly_irq_restore(psw);
	*(volatile uint32_t *)(blk + XL_CURVE) = rec->our_curve = (uint32_t)ours;
	for (unsigned int i = 0; i < 3; i++) {
		rec->tone[i] = stock[64 * (i + 1)];
		rec->tone[3 + i] = ours[64 * (i + 1)];
	}
}

/* The look of the block just built, for the upload of the same pass: img_exec's semaphore covers both. Every build of ours
   sets it, every upload takes it, so a pass that another builder made finds none or another ctrl or mode. */
static struct {
	uint32_t ctrl;		/* 0: none */
	uint8_t mode, look;
	struct xl_rec *rec;
} xl_built;

typedef unsigned int xl_builder(void *blk, void *ctrl, unsigned int work);

static unsigned int xl_build(xl_builder *stock, void *blk, void *ctrl, unsigned int at, unsigned int live)
{
	static const uint8_t place[] = { OLY_WORK_SHARP, XL_CONTRAST, XL_GRADATION, XL_SATURATION, OLY_WORK_PICMODE };
	volatile uint8_t *work = (volatile uint8_t *)at;
	uint32_t from = OLY_TIMER_NOW(), took, param = oly_rd32((uint32_t)ctrl + 0x3C);
	unsigned int look = xl_pick((uint32_t)ctrl, work), pm = work[OLY_WORK_PICMODE], r;
	struct xl_rec *rec = &xl_st.rec[live][pm < XL_PICMODES ? pm : XL_NATURAL];
	volatile uint16_t *red = (volatile uint16_t *)(param + OLY_PARAM_GAIN_R);
	volatile uint16_t *blue = (volatile uint16_t *)(param + OLY_PARAM_GAIN_B);
	uint8_t saved[sizeof(place)];
	uint16_t gain[2];

	xl_built.ctrl = 0;
	if (look != XL_OFF && ((param >> 28 != 0x6 && param >> 28 != 0xA) || (param & 1))) {
		xl_st.bad++;
		look = XL_OFF;
	}
	took = OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());
	if (look == XL_OFF) {
		memset(rec->gain, 0, sizeof(rec->gain));
		r = stock(blk, ctrl, at);
		from = OLY_TIMER_NOW();
	} else {
		from = OLY_TIMER_NOW();
		for (unsigned int i = 0; i < sizeof(place); i++)
			saved[i] = work[place[i]];
		for (unsigned int i = 0; i < 3; i++) {	/* sharpness, contrast, saturation */
			int8_t want = main_film_tones[look][i];

			/* a look without the setting: the middle, not what the picking mode has */
			work[place[i == 2 ? 3 : i]] = (uint8_t)(want >= -2 && want <= 2 ? want : 0);
		}
		if ((int8_t)saved[2] == 1 || (int8_t)saved[2] == -1)	/* High Key, Low Key; Auto stays */
			work[XL_GRADATION] = 0;
		work[OLY_WORK_PICMODE] = XL_NATURAL;
		rec->gain[0] = gain[0] = *red;
		rec->gain[1] = gain[1] = *blue;
		rec->gain[2] = *red = xl_gain(gain[0], main_film_warmth[look][0]);
		rec->gain[3] = *blue = xl_gain(gain[1], main_film_warmth[look][1]);
		took += OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());

		r = stock(blk, ctrl, at);

		from = OLY_TIMER_NOW();
		*red = gain[0];
		*blue = gain[1];
		for (unsigned int i = 0; i < sizeof(place); i++)
			work[place[i]] = saved[i];
	}
	rec->builds++;
	rec->look = (uint8_t)look;
	rec->mode = oly_rd8((uint32_t)ctrl + 0x9B);
	if (xl_apply((uint32_t)blk, look, rec))
		rec->applied++;
	xl_curve((uint32_t)blk, look, live, rec);
	rec->sharp = oly_rd32((uint32_t)blk + 0x4C);
	rec->pending = 1;
	xl_built.mode = rec->mode;
	xl_built.look = (uint8_t)look;
	xl_built.rec = rec;
	xl_built.ctrl = (uint32_t)ctrl;
	if (!live) {
		xl_st.still_at = OLY_TIMER_NOW();
		xl_st.busy = xl_st.fresh = 1;
	}
	took += OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());
	if (took > xl_st.slowest_us)
		xl_st.slowest_us = took;
	return r;
}

static unsigned int xl_still(void *blk, void *ctrl, unsigned int work)
{
	return xl_build(OLY_ORIG(img_curve_build), blk, ctrl, work, 0);
}
OLY_HOOK(img_curve_build, xl_still);

static unsigned int xl_live(void *blk, void *ctrl, unsigned int work)
{
	return xl_build(OLY_ORIG(img_curve_build89), blk, ctrl, work, 1);
}
OLY_HOOK(img_curve_build89, xl_live);

/* The look's toning on the gamma curve the camera has just loaded, into the three channel tables. */
static void xl_tone(uint32_t ctrl)
{
	volatile uint32_t *table = (volatile uint32_t *)FW_CURVE_TABLES;
	bool ours = ctrl && xl_built.ctrl == ctrl && xl_built.mode == oly_rd8(ctrl + 0x9B);
	uint32_t g = oly_rd32(FW_CURVE_E4), from;
	struct xl_rec *rec = xl_built.rec;
	const int8_t *pm;

	xl_built.ctrl = 0;
	if (!ours)
		return;
	pm = main_film_toning_pm[xl_built.look];
	if (!toning_any(pm, 100))
		return;
	if (g >> 28 != 0x6 || (g & 1)) {	/* 0: the pass loads no curve */
		xl_st.no_gamma++;
		return;
	}
	from = OLY_TIMER_NOW();
	toning_make(table, (const volatile uint16_t *)g, pm, 100);
	*(volatile uint32_t *)FW_CURVE_MARK = 0;	/* the next pass sends the camera's own again */
	from = OLY_TIMER_ELAPSED(from, OLY_TIMER_NOW());
	if (from > xl_st.toned_us)
		xl_st.toned_us = from;
	rec->toned++;
	if (!xl_logging)
		return;
	rec->gamma = g;
	for (unsigned int k = 0; k < 2; k++) {
		unsigned int i = k ? XL_TONE_LIGHT : XL_TONE_DARK;

		rec->tint[k][0] = ((const volatile uint16_t *)g)[i];
		for (unsigned int c = 0; c < 3; c++)	/* read back: what the hardware has */
			rec->tint[k][1 + c] = (uint16_t)table[c * TONING_N + i];
	}
}

static unsigned int xl_upload(void *ctrl)
{
	unsigned int r = OLY_ORIG(img_curve_upload)(ctrl);

	xl_tone((uint32_t)ctrl);
	return r;
}
OLY_HOOK(img_curve_upload, xl_upload);

/* No photo for a minute, and none being written: the card is ours. */
bool xl_quiet(void)
{
	if (xl_st.busy && OLY_TIMER_ELAPSED(xl_st.still_at, OLY_TIMER_NOW()) > XL_QUIET_US)
		xl_st.busy = 0;
	return !xl_st.busy && grain_quiet();
}

static uint32_t xl_pair(const int16_t *v)
{
	return (uint32_t)(uint16_t)v[0] << 16 | (uint16_t)v[1];
}

static void xl_log_matrix(const char *what, const int16_t *m)
{
	oly_log("%s %08x %08x %08x", what, xl_pair(m), xl_pair(m + 2), xl_pair(m + 4));
	oly_log("  %08x %04x", xl_pair(m + 6), (uint16_t)m[8]);
}

/* The last pass of each picture mode since the last report; false if there was none. */
bool xl_report(void)
{
	bool any = false;

	for (unsigned int live = 0; live < 2; live++)
		for (unsigned int pm = 0; pm < XL_PICMODES; pm++) {
			struct xl_rec *rec = &xl_st.rec[live][pm];

			if (!rec->pending)
				continue;
			rec->pending = 0;
			any = true;
			oly_log("%s, picture mode %u: %s, mode %u", live ? "live view" : "still", pm,
				  main_film_ids[rec->look], rec->mode);
			oly_log("  builds %u, with the look %u, curve %08x, sharp %08x", rec->builds, rec->applied, rec->curve,
				  rec->sharp);
			oly_log("  gains R %u -> %u, B %u -> %u", rec->gain[0], rec->gain[2], rec->gain[1], rec->gain[3]);
			if (rec->our_curve != rec->curve) {
				oly_log("  our curve %08x, at 64, 128, 192:", rec->our_curve);
				oly_log("  %u %u %u ->", rec->tone[0], rec->tone[1], rec->tone[2]);
				oly_log("  %u %u %u", rec->tone[3], rec->tone[4], rec->tone[5]);
			}
			if (rec->toned) {
				oly_log("  toned %u, gamma %08x, in the tables:", rec->toned, rec->gamma);
				for (unsigned int k = 0; k < 2; k++)
					oly_log("  %u -> %u %u %u", rec->tint[k][0], rec->tint[k][1], rec->tint[k][2],
						  rec->tint[k][3]);
			}
			xl_log_matrix("  camera", rec->stock);
			xl_log_matrix("  ours  ", rec->ours);
		}
	if (any) {
		oly_log("left stock: art or scene %u, rows %u, range %u, pointer %u", xl_st.art, xl_st.odd, xl_st.range,
			  xl_st.bad);
		oly_log("  curve pointer %u, gamma pointer %u, slowest toning %u us", xl_st.no_curve, xl_st.no_gamma,
			  xl_st.toned_us);
	}
	return any;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	struct oly_cfg_stats cfg;
	int read = oly_cfg_init(), upload, still, live, grain, menu = 1;
	uint32_t changes = 0;
	int kept = SAVED_NONE;
	uint8_t own[MENU_MODES];
	const int32_t slots[MENU_SLOTS] = { xl_slot1, xl_slot2, xl_slot3, xl_slot4, xl_slot5, xl_slot6, xl_slot7, xl_slot8,
					    xl_slot9, xl_slot10, xl_slot11 };

	for (unsigned int i = 0; i < MENU_MODES; i++)
		xl_grain_of[i] = (uint8_t)xl_grain;

	/* the upload does nothing without a build of ours; live view first: a still between the two is stock, not half a look */
	upload = oly_hook_install(&oly_hook_img_curve_upload);
	live = oly_hook_install(&oly_hook_img_curve_build89);
	still = oly_hook_install(&oly_hook_img_curve_build);
	grain = still ? -1 : grain_start();	/* no grain on a photo without its look */
	if (xl_menu && !still && !live) {
		kept = xl_restore(slots);
		for (unsigned int i = 0; i < MENU_MODES; i++)
			own[i] = SAVED_LOOK(xl_base[i]);
		menu = menu_start(slots, own, MAIN_FILM_N);
	}
	if (!xl_logging)
		return;
	oly_log_start();
	oly_cfg_get_stats(&cfg);
	oly_log("xzlook: loaded at %08x, %u bytes", load_base, image_size);
	oly_log("hooks: still %d, live %d, upload %d (0 = in place)", still, live, upload);
	oly_log("grain: hooks %d, %s; menu rows %d (0 = in place)", grain, xl_grains[xl_grain], menu);
	oly_log("settings: file %d, lines set %u, bad %u, unknown %u", read, cfg.applied, cfg.invalid, cfg.unknown);
	oly_log("choices kept over power-off: %d (0 none, 1 found, 2 for another file, 3 no place)", kept);
	oly_log("grain by mode: %u %u %u %u", xl_grain_of[0], xl_grain_of[1], xl_grain_of[2], xl_grain_of[3]);
	oly_log("looks: vivid %s, natural %s, flat %s, portrait %s", main_film_ids[xl_vivid], main_film_ids[xl_natural],
		  main_film_ids[xl_flat], main_film_ids[xl_portrait]);
	oly_log_flush();
	oly_log_gate(xl_quiet);
	for (;;) {
		oly_task_sleep(1000);
		if (!xl_quiet() || !xl_st.fresh)
			continue;
		xl_st.fresh = 0;	/* one write for the stills so far, none while there is only live view */
		if (changes != menu_changes) {
			changes = menu_changes;
			oly_log("menu: %u steps; now, with the grain:", changes);
			for (unsigned int i = 0; i < MENU_MODES; i++)
				oly_log("  %s %s", main_film_ids[xl_mode_look(i)], xl_grains[xl_grain_of[i]]);
		}
		if (xl_report())
			oly_log("slowest %u us", xl_st.slowest_us);
		oly_log_flush();
	}
}
