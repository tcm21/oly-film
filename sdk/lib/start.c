#include <oly.h>

extern char oly_bss_start[], oly_bss_end[];

void oly_start(uint32_t load_base, uint32_t image_size);

void oly_start(uint32_t load_base, uint32_t image_size)
{
	for (char *p = oly_bss_start; p < oly_bss_end; p++)
		*p = 0;
	/* The PC may mount the card: no file I/O, hooks or tasks on a USB boot. */
	if (oly_usb_attached()) {
		fw_dbg_puts("[olyfw] USB boot, plugin skipped\n");
		return;
	}
	plugin_main(load_base, image_size);
}
