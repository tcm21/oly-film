/* The plugin runtime's API: what fovea's SDK (NOTICE.md) provides on the E-P2. */
#ifndef OLY_H
#define OLY_H

#include <stddef.h>
#include <stdint.h>

#include "oly_fw.h"
#include "oly_target.h"

/* OLY_LOAD_BASE (where the loader puts FILMFX.BIN) and OLY_REGION_END (payload incl. .bss ends
   here) are defined by the build from target.toml. */

/* lib/string.c */
void *memcpy(void *restrict dst, const void *restrict src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);

/* Implemented by the plugin; called once in the loader's task (priority 11, 16 KiB stack)
   after .bss is cleared. Returning ends the task. Never busy-wait (watchdog). */
void plugin_main(uint32_t load_base, uint32_t image_size);

static inline int oly_task_sleep(int ticks)
{
	return fw_OlyTaskSleep(ticks);
}

/*
 * FW_TIMER_NOW: free-running 30-bit counter at 1 MHz (counts down; this counts up).
 * OLY_TIMER_ELAPSED is the wrap-safe difference.
 */
#define OLY_TIMER_MASK 0x3FFFFFFFu
#define OLY_TIMER_NOW() (OLY_TIMER_MASK - *(volatile uint32_t *)FW_TIMER_NOW)
#define OLY_TIMER_ELAPSED(from, to) (((to) - (from)) & OLY_TIMER_MASK)

/* Volatile reads and writes of firmware memory at address a. */
static inline uint32_t oly_rd8(uint32_t a)
{
	return *(const volatile uint8_t *)(uintptr_t)a;
}

static inline uint32_t oly_rd16(uint32_t a)
{
	return *(const volatile uint16_t *)(uintptr_t)a;
}

static inline uint32_t oly_rd32(uint32_t a)
{
	return *(const volatile uint32_t *)(uintptr_t)a;
}

/* Nonzero if this boot was started by plugging in the USB cable. The runtime then returns
   without calling plugin_main. */
int oly_usb_attached(void);

/* CPU0 task context: the USB cable is in now (a plugged-in cable switches a running camera to USB
   in place). */
bool oly_usb_cable_present(void);
/* The camera has the card mounted (the cable is not checked). */
bool oly_card_mounted(void);
/* No cable seen this boot and the card mounted; once a cable was seen it stays false until
   power-off. Check it before each open/write/close batch. */
bool oly_card_io_allowed(void);
/* A cable was seen by oly_card_io_allowed this boot: the gate stays closed until power-off. */

/* Hooks: OLY_HOOK(name, fn) makes `fn` the replacement of firmware function
   `name`, which plugin.toml must list in `hooks`. `fn`
   has the signature fw_hook_<name>_fn and may call the original as OLY_ORIG(name)(...), which
   is fw_orig_<name>. Nothing changes until oly_hook_install. */
#define OLY_HOOK(name, fn) OLY_HOOK_##name(fn)
#define OLY_ORIG(name) fw_orig_##name

/* Descriptor of a hook (oly_hook_<name>, generated from firmware.toml by olyfw/fwapi.py's hook_asm,
   which emits this layout). Installed with oly_hook_install (cameras/ep2/arch/hooks.c). */
struct oly_hook {
	uint32_t entry;       /* firmware function; its first 5 bytes become `jmp stub` */
	uint32_t stub;        /* generated entry stub */
	uint32_t installed;
	uint8_t length;       /* bytes of original[] that must be at the entry */
	uint8_t original[16]; /* stock entry bytes, also the trampoline's relocated instructions */
};

#define OLY_HOOK_EBYTES (-1)  /* the entry does not hold the expected bytes: nothing was written */
#define OLY_HOOK_EVERIFY (-2) /* the entry did not read back as written */

/* Patch / restore the entry of hook (&oly_hook_<name>). 0 on success or if already in that
   state, else OLY_HOOK_E*. Call from a task, never from a hook. */
int oly_hook_install(struct oly_hook *hook);
int oly_hook_remove(struct oly_hook *hook);

/* Slots (lib/slots.c): a data word the firmware calls through, swapped for a plugin's function.
   oly_slot_replace returns 0 on success or if already in that state, else OLY_SLOT_E*.
   Call it from a task. */
#define OLY_SLOT_EVALUE (-1)  /* the word did not hold the expected value: nothing was written */
#define OLY_SLOT_EVERIFY (-2) /* the word did not read back as written */
#define OLY_SLOT_EBUSY (-3)   /* already replaced with something else */

int oly_slot_replace(struct oly_slot *slot, uint32_t fn);

#endif
