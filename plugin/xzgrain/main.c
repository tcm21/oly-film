/*
 * xzgrain: the XZ-1's stills with the camera's own grain texture, in the camera's own colours. A card diagnostic
 * (FILMDEV.BIN), not in the firmware image: the step before grain went into xzlook (camera test 10). The work is in xzlook/grain.c.
 *
 * Full-size stills up to ISO 800 take the strengths by turns, off first, so that a scene is shot in all of them without touching the
 * camera: off, LOW, STANDARD, HIGH, off, ... `xzgrain.level` in FILMFX.CFG fixes one instead. The log names each.
 */
#include <oly.h>
#include <cfg.h>
#include <log.h>

#include "../xzlook/grain.h"

#define XG_CYCLE 4u

static const char *const xg_names[] = { "off", "low", "standard", "high", "cycle" };
static OLY_CFG_ENUM(xg_setting, "xzgrain.level", XG_CYCLE, xg_names);
static uint32_t xg_stills;

unsigned int grain_level(const uint32_t *ctrl)
{
	uint32_t n = xg_stills++;

	(void)ctrl;
	return (uint32_t)xg_setting < XG_CYCLE ? (unsigned int)xg_setting : n % XG_CYCLE;
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int r;

	oly_cfg_init();
	oly_log_start();
	oly_log("xzgrain: loaded at %08x, %u bytes", load_base, image_size);
	r = grain_start();
	oly_log("hooks install %d, level %u (4: by turns)", r, xg_setting);
	oly_log_flush();
	oly_log_gate(grain_quiet);
}
