/* USB and card state for the XZ-1 (NOT TRIED ON THE CAMERA; docs/notes/xz1/README.md). */
#include <oly.h>

/* The E-P2 reads the power-on factor the firmware derived from the wake reason. Here the same
   mapping is done directly: the wake-reason index (u16 at FW_WAKE_REASON) through the firmware's
   key table (FW_KEY_TABLE); index 3 is 0x400 'UsbC', the cable. Not measured on the camera. */
#define OLY_XZ1_POWERON_USB 0x400u
/* check_usb_connect's key as on the E-P2: kind 0x202 | 'UsbC' 0x400; key_state returns 0 while the cable is in. */
#define OLY_XZ1_KEY_USB 0x2020400u

int oly_usb_attached(void)
{
	uint32_t idx = *(volatile uint16_t *)FW_WAKE_REASON;

	return idx < 0x40 && ((const volatile uint32_t *)FW_KEY_TABLE)[idx] == OLY_XZ1_POWERON_USB;
}

bool oly_usb_cable_present(void)
{
	return fw_key_state(OLY_XZ1_KEY_USB) == 0;
}

bool oly_card_mounted(void)
{
	return *(volatile uint16_t *)FW_FAT_MOUNTED == 1;
}
