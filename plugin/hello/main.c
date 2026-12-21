/*
 * hello: the smallest plugin. The loader's task runs plugin_main; it starts the log, writes a few
 * lines to C:\FILMFX.LOG (its address, the card state, the timer) and returns. It installs no hook and
 * writes nothing else to the card. For the camera tests of a new camera (docs/notes/xz1/README.md).
 */
#include <oly.h>
#include "log.h"

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	int init = oly_log_start();
	uint32_t t0 = OLY_TIMER_NOW();

	oly_log("hello: loaded at %08x, %u bytes, log %d", load_base, image_size, init);
	oly_log("card mounted %u, usb cable %u", oly_card_mounted(), oly_usb_cable_present());
	oly_task_sleep(1000);
	oly_log("timer: %u us in 1000 ticks", OLY_TIMER_ELAPSED(t0, OLY_TIMER_NOW()));
	oly_log_flush();
}
