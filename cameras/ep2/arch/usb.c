/* USB and card state for the E-P2 (docs/ep2-port.md, Plugin runtime). */
#include <oly.h>

/* Key code "UsbC" in the power-on factor: plugging the cable in switched the camera on (the table
   0x6F2E94A8, as the E-PL3's). Not measured on the camera. */
#define OLY_EP2_POWERON_USB 0x400u
/* check_usb_connect's key: kind 0x202 | "UsbC" 0x400; key_state returns 0 while the cable is in. */
#define OLY_EP2_KEY_USB 0x2020400u

int oly_usb_attached(void)
{
	return *(volatile uint32_t *)FW_POWERON_FACTOR == OLY_EP2_POWERON_USB;
}

/* The firmware's own test, check_usb_connect 0x6F3DEA12. */
bool oly_usb_cable_present(void)
{
	return fw_key_state(OLY_EP2_KEY_USB) == 0;
}

bool oly_card_mounted(void)
{
	return *(volatile uint16_t *)FW_FAT_MOUNTED == 1;
}
