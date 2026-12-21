/*
 * Card gate: closed while the cable is in or the card is not
 * mounted, and for the rest of the boot once a cable was seen. CPU0 task context.
 */
#include <oly.h>

struct fcard_state {
	bool usb_seen;		/* cable seen this boot: the gate stays closed until power-off */
};

static struct fcard_state fcard;

/* After a USB session fat_mounted[0] reads 1 again, but the camera's FAT state is the one from
   before it: a write then lost the cluster chain of a file the PC had written. */
bool oly_card_io_allowed(void)
{
	if (fcard.usb_seen)
		return false;
	if (oly_usb_attached() || oly_usb_cable_present()) {
		fcard.usb_seen = true;
		return false;
	}
	return oly_card_mounted();
}
