/* XZ-1 part of oly.h (included from there; the E-P2's with the XZ-1 differences). The log, files and tasks ran
   on the camera in test 2; the hooks (hooks.c) have not run there yet. OLY_LOAD_BASE and OLY_REGION_END come
   from target.toml via the build. Plugin code runs in the loader's task, in tasks it starts, and in hooks on
   the hooked function's caller task. */
#ifndef OLY_TARGET_H
#define OLY_TARGET_H

/* Uncached alias of a DRAM address (0x6F... -> 0xAF..., as the firmware's own file and flash-copy
   buffers): for buffers handed to file/DMA code. */
#define OLY_UNCACHED(p) ((void *)(((uint32_t)(p) & 0x3FFFFFFFu) | 0x80000000u))

/* OLY_TASK(fn) declares `void fn(void)` and defines a task entry `fn_task` to pass to
   oly_task_start. The entry gives the GCC function a stack frame of its own, ignores whatever the
   kernel passes in registers and, when fn returns, sleeps forever (the task is not deleted). */
#define OLY_TASK(fn)                                                                   \
	void fn(void);                                                                    \
	void fn##_task(void);                                                             \
	__asm__("\t.section .text.oly_task_" #fn ",\"ax\"\n"                           \
		"\t.global _" #fn "_task\n"                                               \
		"_" #fn "_task:\n"                                                        \
		"\tadd -12,sp\n"                                                          \
		"\tcall _" #fn ",[],0\n"                                                  \
		"1:\tmov 1000,d0\n"                                                       \
		"\tcall _fw_OlyTaskSleep,[],0\n"                                          \
		"\tbra 1b\n"                                                              \
		"\t.previous\n")

/* The log's boot-cause word: the XZ-1's power-on factor global is not located, so this is the wake-reason
   index (u16, firmware.toml data.wake_reason) the E-P2's factor is derived from. */
#define OLY_BOOT_CAUSE() ((uint32_t)*(volatile uint16_t *)FW_WAKE_REASON)

/* Priority of the library task (log flusher): one below the loader's task (11, the
   priority of 69 of the 105 static tasks on the E-P2; the XZ-1's range is not checked). */
#define OLY_LIB_TASK_PRIO 12

/* Writes the D-cache back to DRAM and invalidates it, bracketed as the firmware does (the E-P2's 0x6F59D099)
   (and the loader after its read). Task context. */
static inline void oly_dcache_flush(void)
{
	uint32_t psw = fw_irq_mask(1);

	fw_dcache_purge_all();
	fw_irq_mask_restore(psw);
}

static inline uint32_t oly_irq_save(void)
{
	uint32_t psw = fw_psw_get();

	fw_irq_disable_all();
	return psw;
}

static inline void oly_irq_restore(uint32_t psw)
{
	fw_irq_mask_restore(psw);
}

/* Starts `entry` (OLY_TASK) at priority prio on the stack [stack, stack + stack_bytes): the task
   id, < 0 on failure. The XZ-1 kernel takes no task name (as the E-P2's: OlyTaskCreate is byte-identical); the argument order is its own
   (firmware.toml OlyTaskCreate). */
static inline int oly_task_start(const char *name, void (*entry)(void), int prio,
				    uint32_t stack_bytes, void *stack)
{
	(void)name;
	return fw_OlyTaskCreate(2, 0, entry, stack, prio, stack_bytes);
}

/* Files (file.c): fopen-like calls on the firmware's whole-file read (fat_load_file) and write
   (fat_save_file). Paths are "C:\NAME.EXT" in the card root, an 8.3 name without '?'. One file is
   open at a time, held in a OLY_FILE_MAX buffer: "r" and "a" load the file into it, fwrite adds to
   it (a short count past OLY_FILE_MAX), fclose of a "w" or "a" file writes the whole buffer back
   (the firmware deletes the old file first) and returns its status. The firmware's read cannot tell
   a missing file from an empty or a too large one: "r" fails for all three, "a" starts empty (and so
   replaces a file over OLY_FILE_MAX, which this layer never writes). "r" and "a" also fail for a
   name the read never finds: characters 5-8 must parse above 0. fopen waits
   up to OLY_FILE_WAIT_MS while another task has a file open. */
#define OLY_FILE_MAX 0x10000u
#define OLY_FILE_WAIT_MS 2000u
void *oly_fopen(const char *path, const char *mode);
int oly_fread(void *buf, unsigned int size, unsigned int n, void *fp);
int oly_fwrite(const void *buf, unsigned int size, unsigned int n, void *fp);
int oly_fclose(void *fp);
int oly_fremove(const char *path);
/* While set, every write is refused: fopen "w" and "a" return NULL, fremove -1. A plugin that runs
   while pictures are taken sets it: the camera's own writes are not safe against ours (camera test
   25: a settings save during a photo write broke the JPEG's directory entry). Off at boot. */
void oly_file_read_only(bool on);

/* Fields of the image pass that moved from the E-P2's places (docs/notes/xz1/README.md, "What moved"): the handler's
   work block, then IMG_PARAM. */
#define OLY_WORK_ISO 0x2Cu	/* s16; sharpness +0xBD, contrast, gradation, ucExpose, saturation, ucType, NF +0xC3 */
#define OLY_WORK_SHARP 0xBDu
#define OLY_WORK_PICMODE 0xC5u	/* ucFunc is the next byte */
#define OLY_WORK_TCP 0xCDu
#define OLY_PARAM_FLAGS 0x10u
#define OLY_PARAM_MATRIX 0x14u
#define OLY_PARAM_GAIN_R 0x26u	/* u16 usRgain, Gr +0x28, Gb +0x2A; the black levels usObr.. start at +0x2E */
#define OLY_PARAM_GAIN_B 0x2Cu	/* u16 usBgain */
/* The address of the tone curve the hardware has: the upload (img_curve_upload) sends +0xE0 again only when it differs. */
#define OLY_CURVE_LOADED 0x60621DA4u

/* Descriptor of a slot (lib/slots.c). */
struct oly_slot {
	uint32_t address;  /* the pointer word the firmware calls through */
	uint32_t expected; /* its stock value, also the original to call (0 = empty slot) */
	uint32_t current;  /* the replacement while replaced, else 0 */
};

/* Hooks (hooks.c): oly_hook_install/remove patch from the task that calls them and invalidate
   this core's I-cache only. No core map of the XZ-1 exists yet: another core is neither stopped
   nor invalidated. */
/* On OLY_HOOK_EVERIFY and OLY_HOOK_EICACHE the old bytes are written back. */
#define OLY_HOOK_EICACHE (-3) /* the I-cache invalidate timed out */

/* Replaces the n bytes of firmware code at addr with `to` if they hold `from`, the way a hook
   install does. 0 or OLY_HOOK_E*; EBYTES writes nothing, and on EVERIFY and EICACHE `from` is
   written back. Task context. */
int oly_code_patch(uint32_t addr, const uint8_t *from, const uint8_t *to, unsigned int n);

/* The I-cache invalidate of hooks.c, with interrupts masked: CHCTR ICEN off, wait for !ICBUSY,
   ICINV, wait for !ICBUSY, entry value back; explicit values with the INV bits clear except the one
   ICINV write. Both waits are bounded. ICBUSY (bit 2) is read the way the camera's own cache_busy
   0x6ECA2DD2 reads it (firmware.toml data.chctr). */
#define OLY_ICACHE_EBUSY (-1)    /* busy before ICINV: nothing invalidated */
#define OLY_ICACHE_ETIMEOUT (-2) /* still busy after ICINV */

struct oly_icache_stats {
	uint32_t runs;
	uint32_t timeouts;  /* runs that returned OLY_ICACHE_E* */
	uint32_t polls_max; /* most busy polls seen in one wait */
	uint32_t polls[2];  /* last run: busy polls before and after ICINV */
	uint16_t chctr[4];  /* last run: CHCTR at entry, ICEN off, after ICINV, at exit */
};
void oly_icache_get_stats(struct oly_icache_stats *out);

#endif
