/*
 * E-P2 runtime (cameras/ep2/arch: file.c, usb.c, oly_target.h) with the log and cfg libraries,
 * in the GDB simulator against the mocks of fw.S: a card of in-memory files behind fat_load_file,
 * fat_save_file and fat_dir_op that checks every request the way the firmware reads it. fw.S boots
 * the payload twice: a USB boot (plugin_main must not run), then the scenarios below, ending with
 * the film-look plugin (filmlook.c). FILMFX.LOG is
 * dumped for test_ep2_sim.py; sim_exit_code is 0, or 1 + the number of the lowest
 * failed check (enum sim_check, listed in test_ep2_sim.py).
 */
#include <oly.h>
#include "cfg.h"
#include "log.h"

#define SIM_PERSIST __attribute__((section(".data.sim")))
#define SIM_MOUNTED (*(volatile uint16_t *)0x60415CF8u)
#define SIM_POWERON (*(volatile uint32_t *)0x603E60A4u)
#define SIM_PSW_IE 0x800u
#define SIM_SLOTS 16u
#define SIM_SLOT_MAX (OLY_FILE_MAX + 0x400u)
#define SIM_CARD ((struct sim_slot *)0x6EC00000u) /* outside the payload: survives the boots */
/* scratch behind the card's slots: the payload's own room is nearly used up */
#define SIM_SCRATCH ((void *)0x6EDF0000u)
#define SIM_BASE_DIR 0x00C0FFEEu
#define SIM_NOFILE 0xE0Cu
#define SIM_UNMOUNTED 0xD0Eu
#define SIM_TICKS_PER_WAIT 10u
#define SIM_TIMER (*(volatile uint32_t *)0x99200050u) /* counts down, 1000 per tick here */

enum sim_check {
	SIM_C_USB_BOOT,	/* the USB boot skipped plugin_main and said so */
	SIM_C_WRITE,	/* "w" + fclose writes the file */
	SIM_C_CACHE,	/* "r" / "a" of the file just written read nothing */
	SIM_C_RELOAD,	/* after another file, "a" reads it again */
	SIM_C_MISSING,	/* "r" of a missing file fails, "a" creates it */
	SIM_C_NAMES,
	SIM_C_LIMIT,	/* OLY_FILE_MAX: short writes, too large files */
	SIM_C_MOUNT,	/* card not mounted: "r" and "a" fail */
	SIM_C_REMOVE,
	SIM_C_LOCK,	/* one open file: a second open waits OLY_FILE_WAIT_MS and fails */
	SIM_C_EMPTY,	/* an empty "w" file is deleted, not written */
	SIM_C_SAVEFAIL,
	SIM_C_MODES,	/* no fread on "w", no fwrite on "r" */
	SIM_C_REQ,	/* every firmware request as the firmware reads it (mocks) */
	SIM_C_PURGE,	/* a D-cache purge before every firmware file call (mocks) */
	SIM_C_LOG,	/* log start and flushes through the file layer */
	SIM_C_TASK,	/* OlyTaskCreate gets the E-P2 argument order */
	SIM_C_LOG_CFG,	/* cfg reads FILMFX.CFG, then the next log flush reads FILMFX.LOG again */
	SIM_C_LOG_FULL,	/* a full log is started over */
	SIM_C_USB,	/* the cable key and the power-on factor close the card gate */
	SIM_C_FILM,	/* plugin/filmlook: the look's matrix times the camera's on both builders */
	SIM_C_FLIP,	/* osdname.c's display job wrapper */
	SIM_C_KEYS,	/* plugin/keyprobe: events through, claimed and logged */
	SIM_C_PANEL,	/* plugin/filmlook's panel: its keys, rows, closing and drawing */
	SIM_C_PICTURE,	/* plugin/filmlook: each picture mode's look and grain, kept, against the list */
	SIM_C_TEXTS,	/* menu text tables that are not the image's are left alone */
	SIM_C_NAMETASK,	/* osdname.c's task, run with the sleep mock playing the camera */
	SIM_C_GRAIN,	/* plugin/filmlook's grain: the noise filter's brightness layers */
	SIM_C_CARDLOOKS,	/* plugin/filmlook: FILMFX.LKS replaces a flashed look */
	SIM_C_SCREEN,	/* plugin/screenprobe: a snapshot of the layers per Fn release */
	SIM_C_RAWPROBE,	/* plugin/rawprobe: keys, builds and EXIF calls in the log */
	SIM_C_EXIF,	/* plugin/filmlook: the look's name in EXIF */
	SIM_C_START,	/* plugin/filmlook: a hook or a task that does not start */
	SIM_C_DONE,	/* interrupts restored */
};

void sim_failed(unsigned int n, unsigned int line);
#define SIM_CHECK(n, cond)			\
	do {					\
		if (!(cond))			\
			sim_failed(n, __LINE__);	\
	} while (0)

struct sim_slot {
	char name[12];
	uint32_t exists, size;
	uint8_t data[SIM_SLOT_MAX];
};

struct sim_state {
	uint32_t runs, puts;
	uint32_t loads, saves, deletes, sleeps;
	uint32_t purges_at_fw;
	uint32_t save_fail;	/* nonzero: the next fat_save_file deletes the file and returns it */
	uint32_t task_args[6];	/* mode, exinf, entry, stack, priority, stack size */
	uint32_t tasks;
	uint32_t key_code;
	uint32_t task_fail;	/* OlyTaskCreate refuses the task with this entry */
	uint32_t fail[2];	/* a bit per sim_check */
};

volatile uint32_t mreg[5] SIM_PERSIST;
volatile uint32_t mock_psw SIM_PERSIST = SIM_PSW_IE;
volatile uint32_t mock_masks SIM_PERSIST, mock_irq_masks SIM_PERSIST, mock_purges SIM_PERSIST;
volatile uint32_t mock_usb_key SIM_PERSIST = 1; /* key_state(0x2020400): 1 = no USB cable */
uint32_t sim_exit_code SIM_PERSIST = 99;
static uint32_t sim_drive[0x14] SIM_PERSIST; /* fat_drive_info's entry: +0x18 base directory */
static struct sim_state sim SIM_PERSIST;

void sim_write(const void *buf, unsigned int len);
extern char oly_bss_start[], oly_bss_end[];
void flog_flusher_task(void);

/* Notes check n as failed and prints the line, which the test shows. With the mocks: the payload's room is short. */
__attribute__((section(".mock"), noinline)) void sim_failed(unsigned int n, unsigned int line)
{
	char text[] = "failed: test_ep2.c:0000\n";

	for (unsigned int i = 22; line && i >= 19; i--, line /= 10)
		text[i] = (char)('0' + line % 10);
	sim.fail[n / 32u] |= 1u << (n % 32u);
	sim_write(text, sizeof(text) - 1);
}

OLY_CFG_INT(sim_val, "t.val", 7, 0, 100);

/* --- helpers --- */

static unsigned int sim_strlen(const char *s)
{
	unsigned int n = 0;

	while (s[n])
		n++;
	return n;
}

static bool sim_name_eq(const char *a, const char *b)
{
	for (unsigned int i = 0; i < 11; i++)
		if (a[i] != b[i])
			return false;
	return true;
}

static struct sim_slot *sim_find(const char *name)
{
	for (unsigned int i = 0; i < SIM_SLOTS; i++)
		if (SIM_CARD[i].exists && sim_name_eq(SIM_CARD[i].name, name))
			return &SIM_CARD[i];
	return NULL;
}

static void sim_delete(const char *name)
{
	struct sim_slot *s = sim_find(name);

	if (s)
		s->exists = s->size = 0;
}

static struct sim_slot *sim_put(const char *name, const void *data, uint32_t len)
{
	struct sim_slot *s = sim_find(name);

	for (unsigned int i = 0; !s && i < SIM_SLOTS; i++)
		if (!SIM_CARD[i].exists)
			s = &SIM_CARD[i];
	if (!s || len > SIM_SLOT_MAX)
		return NULL;
	for (unsigned int i = 0; i < 11; i++)
		s->name[i] = name[i];
	s->name[11] = 0;
	for (uint32_t i = 0; i < len; i++)
		s->data[i] = ((const uint8_t *)data)[i];
	s->size = len;
	s->exists = 1;
	return s;
}

static bool sim_has(const char *name, const char *text)
{
	struct sim_slot *s = sim_find(name);
	unsigned int n = sim_strlen(text);

	for (uint32_t i = 0; s && i + n <= s->size; i++) {
		unsigned int k = 0;

		while (k < n && s->data[i + k] == (uint8_t)text[k])
			k++;
		if (k == n)
			return true;
	}
	return false;
}

static bool sim_is(const char *name, const char *text)
{
	struct sim_slot *s = sim_find(name);
	unsigned int n = sim_strlen(text);

	if (!s || s->size != n)
		return false;
	for (unsigned int i = 0; i < n; i++)
		if (s->data[i] != (uint8_t)text[i])
			return false;
	return true;
}

static void sim_dump(const char *tag, const char *name)
{
	static const char head[] = "\n#### ", none[] = "(none)";
	struct sim_slot *s = sim_find(name);

	sim_write(head, sizeof(head) - 1);
	sim_write(tag, sim_strlen(tag));
	sim_write("\n", 1);
	if (s)
		sim_write(s->data, s->size);
	else
		sim_write(none, sizeof(none) - 1);
}

/* The firmware's purge rule: no file call without a purge since the last one. */
static void sim_purged(void)
{
	SIM_CHECK(SIM_C_PURGE, mock_purges != sim.purges_at_fw);
	sim.purges_at_fw = mock_purges;
}

static bool sim_uncached(uint32_t p)
{
	return p >= 0xA0000000u && p < 0xB0000000u;
}

/* fat_load_file's name rule (FUN_6f1ecea3): characters 5-8 must parse above 0. */
static bool sim_loadable(const char *name)
{
	uint32_t v = 0;

	for (unsigned int i = 4; i < 8 && name[i] >= 0x30 && name[i] <= 0x66; i++) {
		char c = name[i];

		v <<= 4;
		if (c <= '9')
			v += c - '0';
		else if (c >= 'A' && c <= 'F')
			v += c - 'A' + 10;
		else if (c >= 'a')
			v += c - 'a' + 10;
	}
	return v > 0;
}

/* --- firmware mocks (fw.S forwards here; mreg = A0, A1, D0, D1, entry SP) --- */

uint32_t c_dbg_puts(void)
{
	sim.puts++;
	return 0;
}

static void (*sim_on_sleep)(void);
static bool sim_any_sleep;	/* a plugin's task is running: its sleeps are its own */

uint32_t c_OlyTaskSleep(void)
{
	uint32_t ticks = mreg[2]; /* sim_on_sleep may call other mocks, which reuse mreg */

	sim.sleeps++;
	if (sim_on_sleep)
		sim_on_sleep();
	SIM_TIMER = (SIM_TIMER - ticks * 1000u) & OLY_TIMER_MASK;
	SIM_CHECK(SIM_C_LOCK, sim_any_sleep || ticks == SIM_TICKS_PER_WAIT || ticks >= 100);
	return 0;
}

/* OlyTaskCreate: D0 mode, D1 exinf, A0 entry, A1 stack, (4,SP) priority, (8,SP) size; frame 0x1C */
uint32_t c_OlyTaskCreate(void)
{
	const uint32_t *sp = (const uint32_t *)mreg[4];

	sim.task_args[0] = mreg[2];
	sim.task_args[1] = mreg[3];
	sim.task_args[2] = mreg[0];
	sim.task_args[3] = mreg[1];
	sim.task_args[4] = sp[8] & 0xFFFFu;
	sim.task_args[5] = sp[9];
	if (sim.task_fail && sim.task_args[2] == sim.task_fail)
		return (uint32_t)-1;
	return ++sim.tasks;
}

uint32_t c_key_state(void)
{
	sim.key_code = mreg[2];
	return mock_usb_key;
}

uint32_t c_fat_drive_info(void)
{
	SIM_CHECK(SIM_C_REQ, mreg[2] == 0);
	sim_drive[0x18 / 4] = SIM_BASE_DIR;
	return (uint32_t)sim_drive;
}

/* req@A0: +0 u16 drive, +4 dir, +8 name, +0xC buffer, +0x10 max, +0x20 out size */
uint32_t c_fat_load_file(void)
{
	uint8_t *r = (uint8_t *)mreg[0];
	const char *name = *(const char **)(r + 8);
	uint8_t *buf = *(uint8_t **)(r + 0xC);
	uint32_t max = *(uint32_t *)(r + 0x10), n;
	struct sim_slot *s;

	sim.loads++;
	sim_purged();
	SIM_CHECK(SIM_C_REQ, *(uint16_t *)r == 0 && *(uint32_t *)(r + 4) == 0);
	SIM_CHECK(SIM_C_REQ, sim_uncached((uint32_t)buf) && !((uint32_t)buf & 3));
	SIM_CHECK(SIM_C_REQ, max == OLY_FILE_MAX && max % 512 == 0);
	if (SIM_MOUNTED != 1)
		return SIM_UNMOUNTED;
	s = sim_loadable(name) ? sim_find(name) : NULL;
	if (!s || !s->size || s->size > max)
		return SIM_NOFILE;
	n = (s->size + 511) & ~511u; /* whole sectors */
	for (uint32_t i = 0; i < n; i++)
		buf[i] = i < s->size ? s->data[i] : 0xEE;
	*(uint32_t *)(r + 0x20) = s->size;
	return 0;
}

/* req@A0: +4 u16 op, +6 u16 drive, +8 dir, +0xC path, +0x10 name, +0x14 data, +0x18 sectors,
   +0x1C length, +0x24 timestamp */
uint32_t c_fat_save_file(void)
{
	uint8_t *r = (uint8_t *)mreg[0];
	const char *name = *(const char **)(r + 0x10);
	uint32_t buf = *(uint32_t *)(r + 0x14), len = *(uint32_t *)(r + 0x1C), ret;

	sim.saves++;
	sim_purged();
	SIM_CHECK(SIM_C_REQ, *(uint16_t *)(r + 4) == 0 && *(uint16_t *)(r + 6) == 0);
	SIM_CHECK(SIM_C_REQ, *(uint32_t *)(r + 8) == 0xFFFFFFFFu && *(uint32_t *)(r + 0xC) == 0);
	SIM_CHECK(SIM_C_REQ, *(uint32_t *)(r + 0x18) == 0 && *(uint32_t *)(r + 0x24) == 0);
	SIM_CHECK(SIM_C_REQ, sim_uncached(buf) && len > 0 && len <= OLY_FILE_MAX);
	sim_delete(name); /* the firmware deletes first */
	if (sim.save_fail) {
		ret = sim.save_fail;
		sim.save_fail = 0;
		return ret;
	}
	SIM_CHECK(SIM_C_REQ, sim_put(name, (const void *)buf, len) != NULL);
	return 0;
}

/* req@A0: +4 u16 op (2 = delete), +6 u16 drive, +8 dir, +0xC path, +0x10 name */
uint32_t c_fat_dir_op(void)
{
	uint8_t *r = (uint8_t *)mreg[0];

	sim.deletes++;
	sim_purged();
	SIM_CHECK(SIM_C_REQ, *(uint16_t *)(r + 4) == 2 && *(uint16_t *)(r + 6) == 0);
	SIM_CHECK(SIM_C_REQ, *(uint32_t *)(r + 8) == SIM_BASE_DIR && *(uint32_t *)(r + 0xC) == 0);
	for (unsigned int i = 0x14; i < 0x80; i++)
		SIM_CHECK(SIM_C_REQ, r[i] == 0);
	sim_delete(*(const char **)(r + 0x10));
	return 0; /* also for a missing file, as the firmware's write relies on */
}

/* sprintf(buf@A0, fmt@(16,SP), args@(20,SP)...): d u x X c s with 0, width and .prec */
static char *sim_num(char *o, uint32_t v, unsigned int base, bool upper, unsigned int width,
		     char pad, bool neg)
{
	char tmp[12];
	unsigned int n = 0;

	do {
		unsigned int d = v % base;

		tmp[n++] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10;
		v /= base;
	} while (v);
	if (neg)
		tmp[n++] = '-';
	while (width-- > n)
		*o++ = pad;
	while (n)
		*o++ = tmp[--n];
	return o;
}

uint32_t c_sprintf(void)
{
	char *o = (char *)mreg[0];
	const uint32_t *sp = (const uint32_t *)mreg[4];
	const char *f = (const char *)sp[4];
	const uint32_t *arg = sp + 5;

	for (; *f; f++) {
		unsigned int width = 0, prec = ~0u;
		char pad = ' ', *start = o;
		uint32_t v;

		if (*f != '%') {
			*o++ = *f;
			continue;
		}
		f++;
		if (*f == '-')
			f++;
		if (*f == '0')
			pad = '0', f++;
		while (*f >= '0' && *f <= '9')
			width = width * 10 + *f++ - '0';
		if (*f == '.')
			for (prec = 0, f++; *f >= '0' && *f <= '9'; f++)
				prec = prec * 10 + *f - '0';
		while (*f == 'l' || *f == 'h')
			f++;
		if (*f == '%') {
			*o++ = '%';
			continue;
		}
		v = *arg++;
		switch (*f) {
		case 'd':
		case 'i':
			o = sim_num(o, (int32_t)v < 0 ? -v : v, 10, false, width, pad,
				    (int32_t)v < 0);
			break;
		case 'u':
			o = sim_num(o, v, 10, false, width, pad, false);
			break;
		case 'x':
		case 'X':
		case 'p':
			o = sim_num(o, v, 16, *f == 'X', width, pad, false);
			break;
		case 'c':
			*o++ = v;
			break;
		case 's':
			for (const char *s = (const char *)v; *s && (unsigned int)(o - start) < prec;)
				*o++ = *s++;
			break;
		default:
			*o++ = '?';
		}
		while ((unsigned int)(o - start) < width)
			*o++ = ' ';
	}
	*o = 0;
	return 0;
}

/* --- scenarios --- */

static int sim_write_file(const char *path, const char *mode, const char *text)
{
	void *fp = oly_fopen(path, mode);
	unsigned int n = sim_strlen(text);

	if (!fp)
		return -100;
	if (oly_fwrite(text, 1, n, fp) != (int)n) {
		oly_fclose(fp);
		return -101;
	}
	return oly_fclose(fp);
}

static void sim_files(void)
{
	uint8_t (*const scratch)[0x1000] = SIM_SCRATCH;
#define chunk (*scratch)
	char got[16];
	void *fp, *fp2;
	uint32_t loads, saves, sleeps, purges;
	int n;

	/* "w": a new file */
	saves = sim.saves;
	purges = mock_purges;
	SIM_CHECK(SIM_C_WRITE, sim_write_file("C:\\FILMFX.TXT", "w", "hello") == 0);
	SIM_CHECK(SIM_C_WRITE, sim_is("FILMFX  TXT", "hello") && sim.saves == saves + 1);
	SIM_CHECK(SIM_C_WRITE, mock_purges > purges && mock_irq_masks > 0);

	/* the buffer still holds it: "r" and "a" read nothing from the card */
	loads = sim.loads;
	fp = oly_fopen("C:\\FILMFX.TXT", "r");
	SIM_CHECK(SIM_C_CACHE, fp && oly_fread(got, 1, 3, fp) == 3 && got[0] == 'h' && got[2] == 'l');
	SIM_CHECK(SIM_C_CACHE, oly_fread(got, 1, 16, fp) == 2 && got[0] == 'l' && got[1] == 'o');
	SIM_CHECK(SIM_C_CACHE, oly_fread(got, 1, 16, fp) == 0 && oly_fclose(fp) == 0);
	SIM_CHECK(SIM_C_CACHE, sim_write_file("C:\\FILMFX.TXT", "a", " world") == 0);
	SIM_CHECK(SIM_C_CACHE, sim_is("FILMFX  TXT", "hello world") && sim.loads == loads);

	/* another file in the buffer: "a" reads the first one again */
	SIM_CHECK(SIM_C_RELOAD, sim_write_file("C:\\FILMFX.TWO", "w", "2") == 0);
	SIM_CHECK(SIM_C_RELOAD, sim_write_file("C:\\FILMFX.TXT", "a", "!") == 0);
	SIM_CHECK(SIM_C_RELOAD, sim_is("FILMFX  TXT", "hello world!") && sim.loads == loads + 1);
	fp = oly_fopen("C:\\FILMFX.TXT", "r");			/* read by size 4: whole items */
	SIM_CHECK(SIM_C_RELOAD, fp && oly_fread(chunk, 4, 8, fp) == 3 && oly_fclose(fp) == 0);

	/* missing files */
	SIM_CHECK(SIM_C_MISSING, !oly_fopen("C:\\FILMFXNW.LOG", "r"));
	SIM_CHECK(SIM_C_MISSING, sim_write_file("C:\\FILMFXNW.LOG", "a", "new") == 0);
	SIM_CHECK(SIM_C_MISSING, sim_is("FILMFXNWLOG", "new"));

	/* names */
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("D:\\FILMFX.TXT", "r") && !oly_fopen("FILMFX.TXT", "r"));
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\FILMFX12345.TXT", "w"));
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\FILMFX.TEXT", "w") && !oly_fopen("C:\\FO?EA.TXT", "w"));
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\.TXT", "w") && !oly_fopen("C:\\A B.TXT", "w"));
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\DIR\\FILMFX.TXT", "w"));
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\FILMFX.TXT", "x") && !oly_fopen("C:\\FILMFX.TXT", "r+"));
	SIM_CHECK(SIM_C_NAMES, sim_write_file("c:\\filmfx.low", "w", "lower") == 0);
	SIM_CHECK(SIM_C_NAMES, sim_is("FILMFX  LOW", "lower"));
	SIM_CHECK(SIM_C_NAMES, sim_write_file("C:\\NOEXT", "w", "x") == 0 && sim_is("NOEXT      ", "x"));
	/* characters 5-8 of "FOO" are spaces: the firmware's read never finds it */
	SIM_CHECK(SIM_C_NAMES, sim_write_file("C:\\FOO.TXT", "w", "foo") == 0);
	loads = sim.loads;
	SIM_CHECK(SIM_C_NAMES, !oly_fopen("C:\\FOO.TXT", "r") && !oly_fopen("C:\\FOO.TXT", "a"));
	SIM_CHECK(SIM_C_NAMES, sim.loads == loads);
	sim_delete("FOO     TXT");
	sim_delete("NOEXT      ");

	/* OLY_FILE_MAX */
	for (unsigned int i = 0; i < sizeof(chunk); i++)
		chunk[i] = (uint8_t)i;
	fp = oly_fopen("C:\\FILMFX.BIG", "w");
	n = 0;
	for (unsigned int i = 0; fp && i < OLY_FILE_MAX / sizeof(chunk); i++)
		n += oly_fwrite(chunk, 1, sizeof(chunk), fp);
	SIM_CHECK(SIM_C_LIMIT, fp && n == (int)OLY_FILE_MAX);
	SIM_CHECK(SIM_C_LIMIT, oly_fwrite(chunk, 1, 1, fp) == 0 && oly_fclose(fp) == 0);
	SIM_CHECK(SIM_C_LIMIT, sim_find("FILMFX  BIG") && sim_find("FILMFX  BIG")->size == OLY_FILE_MAX);
	fp = oly_fopen("C:\\FILMFX.HLF", "w");			/* items that do not fit whole */
	SIM_CHECK(SIM_C_LIMIT, fp && oly_fwrite(chunk, 0x1000, 15, fp) == 15);
	SIM_CHECK(SIM_C_LIMIT, oly_fwrite(chunk, 0x600, 3, fp) == 2 && oly_fclose(fp) == 0);
	SIM_CHECK(SIM_C_LIMIT, sim_find("FILMFX  HLF")->size == 15 * 0x1000 + 2 * 0x600);
	sim_write_file("C:\\FILMFX.TWO", "w", "2");
	loads = sim.loads;
	fp = oly_fopen("C:\\FILMFX.BIG", "r");			/* a file of exactly OLY_FILE_MAX */
	SIM_CHECK(SIM_C_LIMIT, fp && sim.loads == loads + 1);
	n = 0;
	while (fp && oly_fread(chunk, 1, sizeof(chunk), fp) == (int)sizeof(chunk))
		n++;
	SIM_CHECK(SIM_C_LIMIT, n == (int)(OLY_FILE_MAX / sizeof(chunk)) && chunk[0x123] == 0x23);
	oly_fclose(fp);
	sim_put("FILMFX  HUG", sim_find("FILMFX  BIG")->data, OLY_FILE_MAX + 1);
	SIM_CHECK(SIM_C_LIMIT, !oly_fopen("C:\\FILMFX.HUG", "r"));
	/* "a" cannot tell a too large file from a missing one: it starts empty */
	SIM_CHECK(SIM_C_LIMIT, sim_write_file("C:\\FILMFX.HUG", "a", "x") == 0 && sim_is("FILMFX  HUG", "x"));
	sim_delete("FILMFX  BIG");
	sim_delete("FILMFX  HLF");
	sim_delete("FILMFX  HUG");

	/* card not mounted */
	sim_write_file("C:\\FILMFX.TWO", "w", "2");
	SIM_MOUNTED = 0;
	SIM_CHECK(SIM_C_MOUNT, !oly_fopen("C:\\FILMFX.TXT", "r") && !oly_fopen("C:\\FILMFX.TXT", "a"));
	SIM_MOUNTED = 1;
	SIM_CHECK(SIM_C_MOUNT, sim_is("FILMFX  TXT", "hello world!"));

	/* remove: also drops the buffered copy */
	SIM_CHECK(SIM_C_REMOVE, sim_write_file("C:\\FILMFX.RM", "w", "rm") == 0);
	SIM_CHECK(SIM_C_REMOVE, oly_fremove("C:\\FILMFX.RM") == 0 && !sim_find("FILMFX  RM "));
	SIM_CHECK(SIM_C_REMOVE, !oly_fopen("C:\\FILMFX.RM", "r"));
	SIM_CHECK(SIM_C_REMOVE, oly_fremove("C:\\FILMFX.RM") == 0);	/* no file: 0 too */
	SIM_CHECK(SIM_C_REMOVE, oly_fremove("C:\\FO?EA.RM") == -1);

	/* one open file at a time */
	fp = oly_fopen("C:\\FILMFX.TXT", "r");
	sleeps = sim.sleeps;
	fp2 = oly_fopen("C:\\FILMFX.TWO", "w");
	SIM_CHECK(SIM_C_LOCK, fp && !fp2);
	SIM_CHECK(SIM_C_LOCK, sim.sleeps - sleeps == OLY_FILE_WAIT_MS / SIM_TICKS_PER_WAIT);
	SIM_CHECK(SIM_C_LOCK, oly_fremove("C:\\FILMFX.TWO") == -1 && sim_find("FILMFX  TWO"));
	SIM_CHECK(SIM_C_LOCK, oly_fclose(fp) == 0 && oly_fclose(fp) == -1);
	fp2 = oly_fopen("C:\\FILMFX.TWO", "r");
	SIM_CHECK(SIM_C_LOCK, fp2 && oly_fclose(fp2) == 0);

	/* an empty "w" file is a delete */
	fp = oly_fopen("C:\\FILMFX.TWO", "w");
	saves = sim.saves;
	SIM_CHECK(SIM_C_EMPTY, fp && oly_fclose(fp) == 0 && !sim_find("FILMFX  TWO"));
	SIM_CHECK(SIM_C_EMPTY, sim.saves == saves);

	/* a failed write is returned by fclose, and the buffer is no longer trusted */
	sim.save_fail = 0x123;
	SIM_CHECK(SIM_C_SAVEFAIL, sim_write_file("C:\\FILMFX.TXT", "a", "?") == 0x123);
	loads = sim.loads;
	SIM_CHECK(SIM_C_SAVEFAIL, !oly_fopen("C:\\FILMFX.TXT", "r") && sim.loads == loads + 1);
	SIM_CHECK(SIM_C_SAVEFAIL, sim_write_file("C:\\FILMFX.TXT", "w", "back") == 0);

	/* modes */
	fp = oly_fopen("C:\\FILMFX.TXT", "w");
	SIM_CHECK(SIM_C_MODES, fp && oly_fread(got, 1, 1, fp) == 0);
	SIM_CHECK(SIM_C_MODES, oly_fwrite("ok", 1, 2, fp) == 2 && oly_fclose(fp) == 0);
	fp = oly_fopen("C:\\FILMFX.TXT", "rb");
	SIM_CHECK(SIM_C_MODES, fp && oly_fwrite("no", 1, 2, fp) == 0 && oly_fclose(fp) == 0);
	SIM_CHECK(SIM_C_MODES, sim_is("FILMFX  TXT", "ok") && oly_fread(got, 1, 1, fp) == 0);
	SIM_CHECK(SIM_C_MODES, oly_fwrite("no", 1, 2, &sim) == 0 && oly_fclose(&sim) == -1);
	sim_delete("FILMFX  TXT");
	sim_delete("FILMFX  LOW");
	sim_delete("FILMFXNWLOG");
#undef chunk
}

static void sim_boot(void)
{
	for (char *p = oly_bss_start; p < oly_bss_end; p++)
		*p = 0;
	sim_val = 7;
}

static void sim_log_and_cfg(void)
{
	static const char old[] = "old line\r\n";
	uint32_t loads, saves;

	sim_put("FILMFX  LOG", old, sizeof(old) - 1);
	loads = sim.loads;
	saves = sim.saves;
	oly_log("before the start");
	SIM_CHECK(SIM_C_LOG, sim.saves == saves);
	SIM_CHECK(SIM_C_TASK, oly_log_start() == 0);
	oly_log("value %u of %s", 42, "sim");
	oly_log_flush();
	/* one read, then every append uses the buffer */
	SIM_CHECK(SIM_C_LOG, sim.loads == loads + 1 && sim.saves == saves + 2);
	SIM_CHECK(SIM_C_LOG, sim_has("FILMFX  LOG", "old line\r\n["));
	SIM_CHECK(SIM_C_LOG, sim_has("FILMFX  LOG", "olyfw log boot") && sim_has("FILMFX  LOG", "value 42 of sim"));
	SIM_CHECK(SIM_C_LOG, !sim_has("FILMFX  LOG", "before the start"));

	SIM_CHECK(SIM_C_TASK, sim.task_args[0] == 2 && sim.task_args[1] == 0);
	SIM_CHECK(SIM_C_TASK, sim.task_args[2] == (uint32_t)flog_flusher_task);
	SIM_CHECK(SIM_C_TASK, sim.task_args[3] >= OLY_LOAD_BASE && !(sim.task_args[3] & 7));
	SIM_CHECK(SIM_C_TASK, sim.task_args[3] + 0x1000 <= OLY_REGION_END);
	SIM_CHECK(SIM_C_TASK, sim.task_args[4] == OLY_LIB_TASK_PRIO && sim.task_args[5] == 0x1000);

	static const char set[] = "a comment\r\nt.val=-1\r\nt.val=101\r\nt.other=1\r\nt.val=42\r\n";
	struct oly_cfg_stats st;

	SIM_CHECK(SIM_C_LOG_CFG, oly_cfg_init() == OLY_CFG_ENOFILE && sim_val == 7);
	sim_put("FILMFX  CFG", set, sizeof(set) - 1);
	saves = sim.saves;
	SIM_CHECK(SIM_C_LOG_CFG, oly_cfg_init() == 0 && sim_val == 42 && sim.saves == saves);
	oly_cfg_get_stats(&st);
	SIM_CHECK(SIM_C_LOG_CFG, st.applied == 1 && st.invalid == 2 && st.unknown == 1);
	loads = sim.loads;
	oly_log("after cfg");
	oly_log_flush();
	SIM_CHECK(SIM_C_LOG_CFG, sim.loads == loads + 1);
	SIM_CHECK(SIM_C_LOG_CFG, sim_has("FILMFX  LOG", "value 42") && sim_has("FILMFX  LOG", "after cfg"));
	SIM_CHECK(SIM_C_LOG_CFG, sim_has("FILMFX  LOG", "old line\r\n"));
	sim_dump("log", "FILMFX  LOG");

	/* a flush whose card write fails (the firmware has deleted the old file by then): the lines stay
	   for the next flush, which writes them once */
	sim.save_fail = 0x123;
	oly_log("kept line %u", 1);
	oly_log_flush();
	SIM_CHECK(SIM_C_LOG, sim.save_fail == 0 && !sim_has("FILMFX  LOG", "kept line"));
	oly_log("kept line %u", 2);
	oly_log_flush();
	SIM_CHECK(SIM_C_LOG, sim_has("FILMFX  LOG", "kept line 1") && sim_has("FILMFX  LOG", "kept line 2"));
	saves = sim.saves;
	oly_log_flush();
	SIM_CHECK(SIM_C_LOG, sim.saves == saves);

	/* FILMFX.CFG at OLY_CFG_BUF bytes is not read at all, one byte less is */
	for (uint32_t size = OLY_CFG_BUF - 1; size <= OLY_CFG_BUF; size++) {
		static const char line[] = "t.val=42\r\n";
		struct sim_slot *f;
		bool fits = size < OLY_CFG_BUF;

		sim_boot();
		f = sim_put("FILMFX  CFG", line, sizeof(line) - 1);
		for (uint32_t i = sizeof(line) - 1; f && i < size; i++)
			f->data[i] = 'x';
		if (f)
			f->size = size;
		SIM_CHECK(SIM_C_LOG_CFG, oly_cfg_init() == (fits ? 0 : OLY_CFG_ENOFILE));
		SIM_CHECK(SIM_C_LOG_CFG, sim_val == (fits ? 42 : 7));
		oly_cfg_get_stats(&st);
		SIM_CHECK(SIM_C_LOG_CFG, st.imported == fits && st.applied == fits);
	}
	sim_delete("FILMFX  CFG");

	/* the next boot, with a full log: the lines start a new one; too many are counted */
	sim_boot();
	{
		struct sim_slot *f = sim_put("FILMFX  LOG", "", 0);

		for (uint32_t i = 0; f && i < OLY_FILE_MAX; i++)
			f->data[i] = 'x';
		if (f)
			f->size = OLY_FILE_MAX;
	}
	SIM_CHECK(SIM_C_LOG_FULL, oly_log_start() == 0);
	SIM_CHECK(SIM_C_LOG_FULL, !sim_has("FILMFX  LOG", "xxxx") && sim_find("FILMFX  LOG")->size < 0x400);
	for (uint32_t i = 0; i < OLY_LOG_RECORDS + 3; i++)
		oly_log("line %u", i);
	oly_log_flush();
	SIM_CHECK(SIM_C_LOG_FULL, sim_has("FILMFX  LOG", "line 511") && !sim_has("FILMFX  LOG", "line 512"));
	SIM_CHECK(SIM_C_LOG_FULL, sim_has("FILMFX  LOG", "[dropped 3 lines]"));
}

static void sim_usb(void)
{
	SIM_CHECK(SIM_C_USB, !oly_usb_cable_present() && sim.key_code == 0x2020400u);
	SIM_CHECK(SIM_C_USB, oly_card_mounted() && oly_card_io_allowed());
	SIM_POWERON = 0x400;
	SIM_CHECK(SIM_C_USB, oly_usb_attached());
	SIM_POWERON = 0;
	mock_usb_key = 0;
	SIM_CHECK(SIM_C_USB, oly_usb_cable_present() && !oly_card_io_allowed());
	mock_usb_key = 1;
	SIM_CHECK(SIM_C_USB, !oly_card_io_allowed());	/* closed until power-off */
}

/* The curve builders' hook C wrappers: filmlook.c defines them under other names; the stubs call
   these, which pass them to the plugin under test. */
unsigned filmlook_hookwrap_img_curve_build(const uint32_t *r, const uint32_t *s);
int filmlook_hookwrap_queue_send(const uint32_t *r, const uint32_t *s);
int keyprobe_hookwrap_queue_send(const uint32_t *r, const uint32_t *s);
static int (*sim_queue_wrap)(const uint32_t *r, const uint32_t *s);
int oly_hookwrap_queue_send(const uint32_t *r, const uint32_t *s);
int oly_hookwrap_queue_send(const uint32_t *r, const uint32_t *s)
{
	return sim_queue_wrap(r, s);
}
unsigned filmlook_hookwrap_img_curve_build89(const uint32_t *r, const uint32_t *s);
static unsigned (*sim_curve_wrap)(const uint32_t *r, const uint32_t *s);
static unsigned (*sim_curve89_wrap)(const uint32_t *r, const uint32_t *s);
unsigned oly_hookwrap_img_curve_build(const uint32_t *r, const uint32_t *s);
unsigned oly_hookwrap_img_curve_build(const uint32_t *r, const uint32_t *s)
{
	return sim_curve_wrap(r, s);
}

unsigned oly_hookwrap_img_curve_build89(const uint32_t *r, const uint32_t *s);
unsigned oly_hookwrap_img_curve_build89(const uint32_t *r, const uint32_t *s)
{
	return sim_curve89_wrap(r, s);
}
int call_curve_caller(void *blk, void *ctrl, unsigned int work);
int call_curve89_caller(void *blk, void *ctrl, unsigned int work);

int16_t sim_stock_mat[10] __attribute__((aligned(4)));
volatile uint32_t sim_curve_calls;
/* local +0x1C..+0x27 as the stand-in builder saw them (fw.S) */
volatile int8_t sim_local_seen[12] __attribute__((aligned(4)));

static const int16_t sim_mat_unit[9] = { 180, -40, -12, -30, 170, -12, 6, -70, 192 };
static const int16_t sim_mat_odd[9] = { 128, 0, 0, 0, 128, 0, 0, 0, 100 }; /* row 2 sums to 100 */

static struct {
	uint8_t blk[260] __attribute__((aligned(4)));
	uint8_t ctrl[0xA0] __attribute__((aligned(4)));
	uint8_t param[0x70] __attribute__((aligned(4)));
	int8_t local[0x30] __attribute__((aligned(4)));	/* the builders' local block */
	uint32_t bad;	/* caller results other than 0 */
} lt;

/* how the camera numbers setting 175 in the work block; Custom and i-Enhance like Natural */
static const int8_t sim_work_picture[] = { 0, 0, 1, 2, 3, 4, 1, 1 };
static uint32_t sim_picture = 2;	/* setting 175, Natural; .data: a boot keeps it */

static void sim_look_build(unsigned int mode, const int16_t *stock)
{
	lt.local[0x25] = sim_work_picture[sim_picture];
	for (unsigned int i = 0; i < 9; i++)
		sim_stock_mat[i] = stock[i];
	for (unsigned int i = 0; i < sizeof(lt.blk); i++)
		lt.blk[i] = 0;
	lt.ctrl[0x9B] = (uint8_t)mode;
	*(uint32_t *)(lt.ctrl + 0x3C) = (uint32_t)lt.param;
	lt.bad |= (uint32_t)(mode == 8 || mode == 9 ? call_curve89_caller : call_curve_caller)(
		lt.blk, lt.ctrl, (unsigned int)lt.local);
}

static bool sim_look_mat(const int16_t *want)
{
	const int16_t *m = (const int16_t *)(lt.blk + 0x38);

	for (unsigned int i = 0; i < 9; i++)
		if (m[i] != want[i])
			return false;
	return *(uint32_t *)(lt.blk + 0xE4) == (uint32_t)lt.param; /* the relocated span ran */
}

/* plugin/filmlook (filmlook.c) as the next boot, on the curve builders' stand-ins (fw.S): Portra 400 times
   the stock matrix, its rounding as the look table (film_looks.h) and the firmware's normalizer
   want it (rows sum to 0x80, m1 and m7 even). Expected values from the same product in Python. */
void filmlook_main(uint32_t load_base, uint32_t image_size);

#define SIM_GRAIN_COUNT (*(volatile uint16_t *)0x6F4D52FCu)
#define SIM_MENU_COUNT (*(volatile uint16_t *)0x6F4D5798u)

static const int16_t sim_film_portra[9] = { 144, 36, -52, -16, 143, 1, -31, -24, 183 };
static const int16_t sim_mat_wide[9] = { 600, -300, -172, 0, 128, 0, 0, 0, 128 }; /* past 0x200 */

static struct {
	bool unit_ok, odd_ok, wide_ok, tone_ok;
	const uint16_t *curve;
	uint32_t sharp;
} fl;

/* Portra 400's tone over the camera's sharpness 1, contrast 2, saturation 1: the builder sees -1,
   -1 and 0 (the look sets no saturation), and the block is restored afterwards. */
static bool sim_film_tone_ok(void)
{
	return sim_local_seen[1] == -1 && sim_local_seen[2] == -1 && sim_local_seen[5] == 0 &&
	       lt.local[0x1D] == 1 && lt.local[0x1E] == 2 && lt.local[0x21] == 1;
}

static void sim_film_builds(void)
{
	if (!oly_hook_img_curve_build.installed || !oly_hook_img_curve_build89.installed)
		return; /* a sleep before the install */
	sim_on_sleep = 0;
	lt.local[0x1D] = 1;
	lt.local[0x1E] = 2;
	lt.local[0x21] = 1;
	sim_look_build(0, sim_mat_unit);
	fl.tone_ok = sim_film_tone_ok();
	fl.unit_ok = sim_look_mat(sim_film_portra);
	sim_look_build(1, sim_mat_unit);
	sim_look_build(4, sim_mat_unit);
	fl.unit_ok = fl.unit_ok && sim_look_mat(sim_film_portra);
	sim_look_build(8, sim_mat_unit); /* through img_curve_build89 */
	fl.unit_ok = fl.unit_ok && sim_look_mat(sim_film_portra);
	fl.tone_ok = fl.tone_ok && sim_film_tone_ok();
	fl.curve = *(const uint16_t *const *)(lt.blk + 0xE0);
	fl.sharp = *(uint32_t *)(lt.blk + 0x4C);
	sim_look_build(5, sim_mat_odd);
	fl.odd_ok = sim_look_mat(sim_mat_odd);
	sim_look_build(0, sim_mat_wide);
	fl.wide_ok = sim_look_mat(sim_mat_wide);
}

/* The same plugin on a firmware with the FILM LOOK menu row: the two settings' value counts say
   so, and setting 266 picks the look. The menu's tables are not there, so pages.c changes nothing (tests/test_pages.py has it). Velvia first, then off. */
static uint32_t sim_menu_value, sim_menu_sleeps, sim_ticks;
/* settings 89 (grain), 169 (1 in ART and SCN) and 35 (shooting mode) */
static uint32_t sim_grain, sim_art, sim_mode;
static uint32_t sim_fn_setting = 364; /* Fn FUNCTION: face detect */
volatile uint32_t sim_fn_calls;
int sim_fn_release(void) __asm__("fw_addr_fn_release");

uint32_t c_camera_info_get(void);
uint32_t c_camera_info_get(void)
{
	switch (mreg[2]) {
	case 71:
		return sim_fn_setting;
	case 175:
		return sim_picture;
	case 89:
		return sim_grain;
	case 169:
		return sim_art;
	case 35:
		return sim_mode;
	}
	SIM_CHECK(SIM_C_FILM, mreg[2] == 266);
	return sim_menu_value;
}

static void sim_setting(uint32_t id, uint32_t v)
{
	SIM_CHECK(SIM_C_FILM, id == 266 || id == 175 || id == 89);
	*(id == 266 ? &sim_menu_value : id == 175 ? &sim_picture : &sim_grain) = v;
}

void c_camera_info_set(void);
void c_camera_info_set(void)
{
	sim_setting(mreg[2], mreg[3]);
}

uint32_t c_camera_setting_write(void);
uint32_t c_camera_setting_write(void)
{
	SIM_CHECK(SIM_C_FILM, mreg[2] != 175);	/* the plugin sets no picture mode */
	sim_setting(mreg[2], mreg[3]);
	return 0;
}

void sim_row(unsigned int v);		/* filmlook.c: a look of the list for the current mode, */
void sim_grain_pick(unsigned int g);	/* its grain */

/* The settings' block as the camera has it when the plugin starts: a record in it stays from boot to boot. */
static void sim_block(void)
{
	static const uint32_t device = 0x60392728u, entry = 0x603927BCu + (0x9481u >> 4) * 8u;

	*(volatile uint32_t *)0x603E600Cu = device;
	*(volatile uint32_t *)(device + 0x10) = 0x603D5FF8u;
	*(volatile uint32_t *)(device + 0x14) = 0x10000u;
	*(volatile uint16_t *)0x603D5FF8u = 0x4B;
	*(volatile uint16_t *)entry = 0x9481;
	*(volatile uint32_t *)(entry + 4) = 0x603DC90Cu;
}

static struct {
	bool boot_ok, velvia_ok, off_ok;
} fm;

/* The plugin reads the settings for 3 s (30 sleeps), then ten sleeps to a poll: the steps below
   are at the first sleep and then per poll. */
static void sim_menu_sleep(void)
{
	uint32_t t = sim_ticks++;

	if (!t) {
		if (oly_hook_img_curve_build.installed) {	/* a shot right after switch-on: the kept look at once */
			sim_look_build(0, sim_mat_unit);
			fm.boot_ok = !sim_look_mat(sim_mat_unit) && sim_local_seen[2] == 2;
		}
	} else if (t < 39 || (t - 39) % 10) {
		return;
	}
	if (++sim_menu_sleeps == 1)
		fw_camera_info_set(266, 2);	/* as the menu does */
	if (sim_menu_sleeps == 3) {
		sim_look_build(0, sim_mat_unit);
		fm.velvia_ok = !sim_look_mat(sim_mat_unit) && sim_local_seen[2] == 2 &&
			       lt.local[0x1E] == 0; /* restored */
		fw_camera_info_set(266, 0);
	}
	if (sim_menu_sleeps == 5) {
		lt.local[0x1E] = 1;
		sim_look_build(8, sim_mat_unit);
		fm.off_ok = sim_look_mat(sim_mat_unit) && sim_local_seen[2] == 1;
		fw_camera_info_set(266, 8); /* the last entry */
	}
	if (sim_menu_sleeps == 7) {
		fw_camera_info_set(266, 9); /* past the list: ignored */
		SIM_CHECK(SIM_C_FILM, sim_menu_value == 8);
	}
	if (sim_menu_sleeps == 200)
		SIM_GRAIN_COUNT = 2; /* ends the plugin's polling */
}

/* The menu's text tables and records as the image lays them out (filmlook writes the names). */
#define SIM_REC(t) (0xAFE10000u + (t) * 0x1000u)
static void sim_texts(void)
{
	static const uint32_t table[2] = { 0xAFEBF29Cu, 0xAFF3A9F4u };

	for (unsigned int t = 0; t < 2; t++)
		for (unsigned int k = 0; k < 8; k++) {
			*(volatile uint32_t *)(table[t] + 16 * (295 + k)) = SIM_REC(t) + 22 * k;
			for (unsigned int i = 0; i < 11; i++)
				((volatile uint16_t *)(SIM_REC(t) + 22 * k))[i] = i == 1 ? 1 : 0x55;
		}
}

/* The EXIF writer's mock (fw.S) and the hook's C wrapper, dispatched to the plugin under test. */
void filmlook_hookwrap_exif_serialize(const uint32_t *r, const uint32_t *s);
static void (*sim_exif_wrap)(const uint32_t *r, const uint32_t *s);
void oly_hookwrap_exif_serialize(const uint32_t *r, const uint32_t *s);
void oly_hookwrap_exif_serialize(const uint32_t *r, const uint32_t *s)
{
	sim_exif_wrap(r, s);
}

volatile uint32_t sim_exif[4];	/* fw.S: record, two words of its text, calls */
char sim_exif_text[32] __attribute__((aligned(4)));
/* 0x6EC0 bytes outside the image: the payload region has no room for it */
#define sim_exif_rec ((uint8_t *)0x70000000u)
static const char sim_stock_desc[32] = "OLYMPUS DIGITAL CAMERA         ";

static bool sim_str_is(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

/* One call of the writer on a record holding the camera's own text: true if the writer saw `want`
   and the record has the camera's text again. */
static bool sim_exif_call(const char *want)
{
	static uint8_t out[16] __attribute__((aligned(4)));

	for (unsigned int i = 0; i < 32; i++) {
		sim_exif_rec[0x568 + i] = (uint8_t)sim_stock_desc[i];
		sim_exif_text[i] = 0;
	}
	fw_exif_serialize(sim_exif_rec, out);
	for (unsigned int i = 0; i < 32; i++)
		if (sim_exif_rec[0x568 + i] != (uint8_t)sim_stock_desc[i])
			return false;
	return sim_str_is(sim_exif_text, want);
}

/* A still's three passes as the camera builds them, after one of ours. */
void *sim_grain_ctrl(void); /* filmlook.c */

static void sim_still(void)
{
	/* the grain texture's develop first: a build in mode 4 too, but no photo of its own */
	uint8_t *own = sim_grain_ctrl();

	own[0x9B] = 4;
	*(uint32_t *)(own + 0x3C) = (uint32_t)lt.param;
	lt.bad |= (uint32_t)call_curve_caller(lt.blk, own, (unsigned int)lt.local);
	sim_look_build(1, sim_mat_unit);
	sim_look_build(0, sim_mat_unit);
	sim_look_build(4, sim_mat_unit);
}

/* plugin/filmlook's name in EXIF, with the menu rows on and the plugin's hooks in. */
static void sim_filmlook_exif(void)
{
	sim_exif_wrap = filmlook_hookwrap_exif_serialize;
	SIM_CHECK(SIM_C_EXIF, oly_hook_exif_serialize.installed);
	sim_row(2);	/* slot 2, Velvia */
	sim_grain_pick(1);
	/* nothing built, or only live view: the record is left alone */
	sim_look_build(8, sim_mat_unit);
	SIM_CHECK(SIM_C_EXIF, sim_exif_call(sim_stock_desc));
	/* RAW+JPEG: two builds, two files, then nothing left to name */
	sim_still();
	/* the preview's develop is no photo, and no live view: neither the names nor the look tag see it */
	{
		extern bool sim_preview_owns; /* filmlook.c */
		uint32_t sim_build_age(void);

		SIM_TIMER -= 5000000;
		sim_preview_owns = true;
		sim_look_build(4, sim_mat_unit);
		sim_preview_owns = false;
		SIM_CHECK(SIM_C_EXIF, sim_build_age() >= 5000000);
	}
	SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain Low"));
	sim_still();
	SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain Low"));
	SIM_CHECK(SIM_C_EXIF, sim_exif_call(sim_stock_desc));
	/* a setting changed after the picture was developed, before the last pass (camera test 88): the picture's.
	   Developed by the camera's own passes, by the grain's, and by the camera's after the grain's failed */
	for (unsigned int k = 0; k < 3; k++) {
		uint8_t *own = sim_grain_ctrl();

		sim_row(k == 2 ? 1 : 2);
		sim_grain_pick(k == 2 ? 3 : 1);
		if (k) {
			own[0x9B] = 4;
			lt.bad |= (uint32_t)call_curve_caller(lt.blk, own, (unsigned int)lt.local);
		}
		sim_row(2);
		sim_grain_pick(1);
		if (k != 1) {
			sim_look_build(1, sim_mat_unit);
			sim_look_build(0, sim_mat_unit);
		}
		sim_row(1);
			sim_grain_pick(2);
		sim_look_build(4, sim_mat_unit);
		SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain Low"));
		}
	/* and the next photo has its own */
	sim_row(2);
	sim_still();
	SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain Med"));
	SIM_CHECK(SIM_C_EXIF, sim_exif_call(sim_stock_desc));
	/* a burst: two builds before the first file */
	sim_grain_pick(3);
	sim_still();
	sim_still();
	SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain High"));
	SIM_CHECK(SIM_C_EXIF, sim_exif_call("Velvia 50 Grain High"));
	/* the look OFF writes the camera's text over whatever a develop carried */
	sim_row(0);
	sim_still();
	for (unsigned int i = 0; i < 32; i++)
		sim_exif_rec[0x568 + i] = 'x';
	static uint8_t out[16] __attribute__((aligned(4)));
	fw_exif_serialize(sim_exif_rec, out);
	SIM_CHECK(SIM_C_EXIF, sim_str_is(sim_exif_text, sim_stock_desc) && sim_exif_rec[0x568] == 'x');
	sim_grain_pick(0);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
}

static int sim_name_is(unsigned int t, unsigned int k, const char *name)
{
	const volatile uint16_t *r = (const volatile uint16_t *)(SIM_REC(t) + 22 * k);
	unsigned int n;

	for (n = 0; name[n]; n++)
		if (r[2 + n] != (uint8_t)name[n])
			return 0;
	return r[0] == n && r[1] == 1 && r[2 + n] == 0;
}

/* One table, its eight entries at first + step * k (the last one `skew` bytes further): not ours,
   so nothing at those addresses is written, and the other table still is. */
static bool sim_table_refused(uint32_t first, uint32_t step, uint32_t skew)
{
	volatile uint8_t *at = (volatile uint8_t *)first;
	unsigned int sim_names_sync(void); /* filmlook.c */
	bool ok;

	sim_texts();
	for (unsigned int k = 0; k < 8; k++)
		*(volatile uint32_t *)(0xAFEBF29Cu + 16 * (295 + k)) = first + step * k + (k == 7 ? skew : 0);
	for (unsigned int i = 0; i < 8 * 24 + 4; i++)
		at[i] = 0x55;
	ok = sim_names_sync() == 1 && sim_name_is(1, 0, "PORTRA");
	for (unsigned int i = 0; i < 8 * 24 + 4; i++)
		ok = ok && at[i] == 0x55;
	return ok;
}

static void sim_texts_refused(void)
{
	SIM_CHECK(SIM_C_TEXTS, sim_table_refused(SIM_REC(0), 22, 2));	/* one record out of line */
	SIM_CHECK(SIM_C_TEXTS, sim_table_refused(SIM_REC(0), 24, 0));	/* records of another size */
	SIM_CHECK(SIM_C_TEXTS, sim_table_refused(SIM_REC(0) + 1, 22, 0));	/* odd */
	SIM_CHECK(SIM_C_TEXTS, sim_table_refused(0x60382000u, 22, 0));	/* not in the menu's RAM */
	sim_texts();
}

int fl_grain_get(void);
unsigned int fl_grain_level(void);
/* The grain's three hooks were in, or some of them; now none is. */
static bool sim_grain_unhook(void)
{
	return oly_hook_remove(&oly_hook_nr_build) == 0 && oly_hook_remove(&oly_hook_img_exec) == 0 &&
	       oly_hook_remove(&oly_hook_img_block_convert) == 0;
}
void fl_grain_step(int dir);
bool fl_mode_locked(void);

/* A noise filter build through the hook: true if the brightness layers came out as given, the
   colour layers as the builder wrote them, and its result came back. */
int call_nr_build(void *blk, void *ctrl, unsigned int work);
static bool sim_nr(unsigned int mode, unsigned int band, unsigned int code, unsigned int threshold,
		   unsigned int filtered, unsigned int original)
{
	static uint8_t blk[352] __attribute__((aligned(4))), work[0x40] __attribute__((aligned(4)));

	lt.ctrl[0x9B] = (uint8_t)mode;
	work[0x1A] = (uint8_t)band;
	work[0x20] = (uint8_t)code;
	work[0x25] = (uint8_t)sim_work_picture[sim_picture];
	if (call_nr_build(blk, lt.ctrl, (unsigned int)work) != 0x77)
		return false;
	static const uint8_t layer[] = { 72, 84, 96, 104, 116, 128, 136 };
	for (unsigned int i = 0; i < sizeof(layer); i++) {
		const uint8_t *l = blk + layer[i];
		bool luma = i < 4;

		if (*(const uint16_t *)l != (luma ? threshold : 0x100u) ||
		    l[2] != (luma ? filtered : 48u) || l[3] != (luma ? original : 16u))
			return false;
	}
	return true;
}

#define SIM_SEVEN \
	"filmlook.slot1=Portra400\r\nfilmlook.slot2=Velvia\r\nfilmlook.slot3=TriX\r\nfilmlook.slot4=Gold200\r\n" \
	"filmlook.slot5=Kodachrome\r\nfilmlook.slot6=ClassicNeg\r\nfilmlook.slot7=Cinestill\r\n"

/* With the mocks, outside the payload region, which the test fills. */
#define SIM_FAR __attribute__((section(".mock"), noinline))

SIM_FAR static void sim_filmlook_menu(void)
{
	sim_boot();
	lt.bad = 0;
	lt.local[0x1D] = lt.local[0x1E] = lt.local[0x21] = 0;
	SIM_GRAIN_COUNT = 4;
	SIM_MENU_COUNT = 9;
	sim_block();
	sim_texts();
	static const char cfg[] = "filmlook.debuglog=on\r\n" SIM_SEVEN
				  "filmlook.slot8=Ortho\r\nfilmlook.panel=off\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CFG", cfg, sizeof(cfg) - 1) != NULL);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_on_sleep = sim_menu_sleep;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	sim_on_sleep = 0;
	SIM_CHECK(SIM_C_FILM, lt.bad == 0 && fm.velvia_ok && fm.off_ok);
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "menu FILM LOOK row 1"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "picture mode 1: look Velvia, grain 0/3, locked 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "picture mode 1: look Off, grain 0/3, locked 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "picture mode 1: look Ortho, grain 0/3, locked 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "looks offered 8, choices kept 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "hook camera_info_set install 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "menu names written to 2 tables"));
	SIM_CHECK(SIM_C_FILM, sim_name_is(0, 0, "PORTRA") && sim_name_is(1, 1, "VELVIA"));
	SIM_CHECK(SIM_C_FILM, sim_name_is(0, 7, "ORTHO") && sim_name_is(1, 7, "ORTHO"));
	sim_dump("filmmenu", "FILMFX  LOG");
	/* grain at OFF: the filter block stays the camera's */
	SIM_CHECK(SIM_C_GRAIN, oly_hook_nr_build.installed && oly_hook_img_exec.installed &&
				       oly_hook_img_block_convert.installed && !fl_grain_level());
	sim_row(8);
	SIM_CHECK(SIM_C_GRAIN, fl_grain_get() == 0 && sim_nr(0, 4, 0x15, 0x100, 48, 16));
	sim_texts_refused();
	sim_filmlook_exif();
	/* Fn: the camera's own function stays; at OFF it steps the row and wraps */
	sim_row(8);
	sim_look_build(8, sim_mat_unit);	/* live view is running */
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_fn_calls == 1 && sim_menu_value == 8);
	sim_fn_setting = 2000;
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_menu_value == 0);
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_fn_release() == 77 && sim_menu_value == 2);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_look_build(0, sim_mat_unit); /* slot 2, Velvia, at once */
	SIM_CHECK(SIM_C_FILM, !sim_look_mat(sim_mat_unit) && sim_local_seen[2] == 2);
	sim_fn_setting = 364;
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_menu_value == 2 && sim_fn_calls == 5);
	/* a menu on screen: Fn leaves the look alone; live view again: it steps */
	sim_fn_setting = 2000;
	void sim_screen(int menu); /* filmlook.c */
	sim_screen(1);
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_menu_value == 2);
	sim_screen(0);
	SIM_CHECK(SIM_C_FILM, sim_fn_release() == 77 && sim_menu_value == 3);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_fn_release) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_camera_info_set) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
	SIM_CHECK(SIM_C_GRAIN, sim_grain_unhook());
	sim_row(2);	/* what the next boot finds kept */
	sim_grain_pick(3);

	/* the same boot with the debug log off, as the camera is used: the row and Fn still work
	   (test 30 did not, with a condition left over in plugin_main) */
	sim_boot();
	lt.bad = 0;
	lt.local[0x1D] = lt.local[0x1E] = lt.local[0x21] = 0;
	SIM_GRAIN_COUNT = 4;
	SIM_MENU_COUNT = 9;
	sim_menu_value = sim_grain = 0;	/* the rows' own values do not count */
	sim_ticks = sim_menu_sleeps = 0;
	sim_fn_setting = 2000;
	sim_texts();
	static const char quiet[] = SIM_SEVEN "filmlook.slot8=AcrosR\r\nfilmlook.panel=off\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CFG", quiet, sizeof(quiet) - 1) != NULL);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_on_sleep = sim_menu_sleep;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	sim_on_sleep = 0;
	SIM_CHECK(SIM_C_FILM, lt.bad == 0 && fm.boot_ok && fm.velvia_ok && fm.off_ok);
	SIM_CHECK(SIM_C_FILM, sim_name_is(0, 0, "PORTRA") && sim_name_is(1, 1, "VELVIA"));
	SIM_CHECK(SIM_C_FILM, oly_hook_fn_release.installed);
	sim_row(1);
	sim_look_build(8, sim_mat_unit);
	(void)sim_fn_release();
	SIM_CHECK(SIM_C_FILM, sim_menu_value == 2);
	/* full grain: the brightness layers give all their filtering up */
	SIM_CHECK(SIM_C_GRAIN, fl_grain_get() == 3 && sim_nr(0, 4, 0x15, 0, 0, 64));
	/* the texture: the same row; its develop, in mode 4, keeps the whole filter */
	SIM_CHECK(SIM_C_GRAIN, fl_grain_level() == 3 && sim_nr(4, 4, 0x15, 0x100, 48, 16));
	sim_row(0);
	SIM_CHECK(SIM_C_GRAIN, !fl_grain_level());	/* look OFF */
	sim_row(2);
	/* ART and SCN (169 at 1), mode 14 and movie art: no look, no grain, Fn does nothing */
	static const uint32_t locked[][2] = { { 1, 0 }, { 0, 14 }, { 0, 78 }, { 0, 83 }, { 0, 87 }, { 0, 88 } };
	for (unsigned int i = 0; i < sizeof(locked) / sizeof(locked[0]); i++) {
		sim_art = locked[i][0];
		sim_mode = locked[i][1];
		(void)sim_fn_release();	/* reads the mode */
		SIM_CHECK(SIM_C_FILM, sim_menu_value == 2);
		sim_look_build(8, sim_mat_unit);
		SIM_CHECK(SIM_C_FILM, sim_look_mat(sim_mat_unit));
		SIM_CHECK(SIM_C_GRAIN, sim_nr(0, 4, 0x15, 0x100, 48, 16) && !fl_grain_level());
	}
	sim_art = 0;
	static const uint32_t open_modes[] = { 1, 13, 15, 77, 84, 86, 89 };
	for (unsigned int i = 0; i < sizeof(open_modes) / sizeof(open_modes[0]); i++) {
		sim_mode = open_modes[i];
		SIM_CHECK(SIM_C_FILM, !fl_mode_locked());
	}
	sim_mode = 0;
	sim_look_build(8, sim_mat_unit);
	SIM_CHECK(SIM_C_FILM, !sim_look_mat(sim_mat_unit));
	sim_grain_pick(0);
	SIM_CHECK(SIM_C_GRAIN, sim_grain_unhook());
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_fn_release) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_camera_info_set) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
}

/* The plugin polls for as long as the row is there: a few polls, then it is gone. */
static void sim_card_sleep(void)
{
	if (++sim_menu_sleeps == 55)
		SIM_GRAIN_COUNT = 2;
}

/* FILMFX.LKS replaces Portra400, the look of slot 1, with one that turns the channels round; its
   second line is wrong and leaves Velvia as flashed. FILMFX.CFG names the new id for slot 2, and only two slots. */
static void sim_filmlook_card(void)
{
	static const char cfg[] = "filmlook.slot1=Velvia\r\nfilmlook.slot2=MyFilm\r\nfilmlook.panel=off\r\n";
	static const char looks[] =
		"looks=1\r\n"
		"Portra400|MyFilm|My Film|MY FILM|0,4096,0,0,0,4096,4096,0,0|127,-2,127\r\n"
		"Velvia|Bad|Bad|BAD|4096,0,0,0,4096,0,0,0,4095|127,127,127\r\n";
	/* L x sim_mat_unit: the camera's rows in the look's order */
	static const int16_t turned[9] = { -30, 170, -12, 6, -70, 192, 180, -40, -12 };

	sim_boot();
	lt.bad = 0;
	lt.local[0x1D] = lt.local[0x1E] = lt.local[0x21] = 0;
	SIM_GRAIN_COUNT = 4;
	SIM_MENU_COUNT = 9;
	sim_menu_value = 0;
	sim_texts();
	SIM_CHECK(SIM_C_CARDLOOKS, sim_put("FILMFX  CFG", cfg, sizeof(cfg) - 1) != NULL);
	SIM_CHECK(SIM_C_CARDLOOKS, sim_put("FILMFX  LKS", looks, sizeof(looks) - 1) != NULL);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_on_sleep = sim_card_sleep;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	sim_on_sleep = 0;
	SIM_CHECK(SIM_C_CARDLOOKS, sim_name_is(0, 0, "VELVIA") && sim_name_is(1, 1, "MY FILM"));
	SIM_CHECK(SIM_C_CARDLOOKS, sim_name_is(0, 2, "-") && sim_name_is(1, 7, "-"));	/* no more lines */
	sim_row(2);
	sim_look_build(0, sim_mat_unit);
	SIM_CHECK(SIM_C_CARDLOOKS, lt.bad == 0 && sim_look_mat(turned) && sim_local_seen[2] == -2);
	SIM_CHECK(SIM_C_CARDLOOKS, sim_grain_unhook());
	SIM_CHECK(SIM_C_CARDLOOKS, oly_hook_remove(&oly_hook_fn_release) == 0);
	SIM_CHECK(SIM_C_CARDLOOKS, oly_hook_remove(&oly_hook_camera_info_set) == 0);
	SIM_CHECK(SIM_C_CARDLOOKS, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_CARDLOOKS, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
	sim_delete("FILMFX  LKS");
}

int sim_tonecurve(void);
int sim_toning(void);

static void sim_filmlook(void)
{
	struct oly_icache_stats ic;
	const volatile uint8_t *e = OLY_UNCACHED(oly_hook_img_curve_build.entry);
	const volatile uint8_t *e89 = OLY_UNCACHED(oly_hook_img_curve_build89.entry);

	sim_boot();
	/* an empty card, without the files of the checks before, and a running timer */
	for (unsigned int i = 0; i < SIM_SLOTS; i++)
		SIM_CARD[i].exists = 0;
	SIM_TIMER = 0x12345678u;
	sim_curve_calls = 0;
	lt.bad = 0;
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_on_sleep = sim_film_builds;
	static const char log_on[] = "filmlook.debuglog=on\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CFG", log_on, sizeof(log_on) - 1) != NULL);
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	oly_icache_get_stats(&ic);
	SIM_CHECK(SIM_C_FILM, ic.runs == 4 && ic.timeouts == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_img_curve_build.installed && e[0] == 0xdc);
	SIM_CHECK(SIM_C_FILM, oly_hook_img_curve_build89.installed && e89[0] == 0xdc);
	SIM_CHECK(SIM_C_FILM, sim_curve_calls == 6 && lt.bad == 0);
	SIM_CHECK(SIM_C_FILM, fl.unit_ok && fl.odd_ok && fl.wide_ok && fl.tone_ok);
	/* the camera's curve and sharpening stay: the stand-in's curve is the span's A2 (lt.param) */
	SIM_CHECK(SIM_C_FILM, fl.curve == (const uint16_t *)lt.param && fl.sharp >> 16 != 0);
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "look Portra 400 (Portra400), matrix Q12:"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "hook img_curve_build install 0, img_curve_build89 install 0"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "report 1: builds 6 (modes 8/9 builder 1), applied 4"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "skipped 1, out of range 1"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "done: the hooks stay in"));
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build) == 0 && e[0] == 0x47);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build89) == 0 && e89[0] == 0x47);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
	sim_dump("filmlook", "FILMFX  LOG");

	/* the next boot with a hand-written FILMFX.CFG (as Notepad saves it): another look */
	static const char cfg[] = "filmlook.look=TriX\r\nfilmlook.debuglog=on\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CFG", cfg, sizeof(cfg) - 1) != NULL);
	sim_boot();
	sim_on_sleep = 0;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "imported FILMFX.CFG 1"));
	SIM_CHECK(SIM_C_FILM, sim_has("FILMFX  LOG", "look Tri-X 400 (TriX), matrix Q12:"));
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build) == 0 && e[0] == 0x47);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build89) == 0 && e89[0] == 0x47);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
	/* without filmlook.debuglog (an old settings line filmlook.log=on does not count) nothing is
	   written: no log, and FILMFX.CFG stays for the next boot */
	uint32_t saves;

	sim_delete("FILMFX  LOG");
	sim_boot();
	saves = sim.saves;
	/* a settings file of an older build: not read */
	static const char old_cf[] = "olyfw-cfg 1 seq=3\r\nfilmlook.strength1=50\r\ncrc=00000000\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CF0", old_cf, sizeof(old_cf) - 1) != NULL);
	static const char plain[] = "filmlook.log=on\r\n";
	SIM_CHECK(SIM_C_FILM, sim_put("FILMFX  CFG", plain, sizeof(plain) - 1) != NULL);
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	oly_log_flush();
	SIM_CHECK(SIM_C_FILM, sim.saves == saves && sim_is("FILMFX  CFG", plain));
	SIM_CHECK(SIM_C_FILM, !sim_find("FILMFX  LOG") || !sim_find("FILMFX  LOG")->exists);
	SIM_CHECK(SIM_C_FILM, oly_fopen("C:\\X.TXT", "w") == NULL && oly_fremove("C:\\FILMFX.CFG") == -1);
	oly_file_read_only(false);	/* the checks after this one write */
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_FILM, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_EXIF, oly_hook_remove(&oly_hook_exif_serialize) == 0);
}

/* plugin/keyprobe (keyprobe.c) on stand-ins of queue_send and the Fn press handler (fw.S). */
void keyprobe_main(uint32_t load_base, uint32_t image_size);
extern volatile uint32_t kp_stop;
int call_queue_send(uint32_t queue, uint32_t timeout, const uint32_t *msg);
int call_fn_press(uint32_t sm, uint32_t code);
volatile uint32_t sim_post[4], sim_press[3];
static uint32_t sim_entry[2] = { 0x0200000Du, 0 }, sim_data[3], sim_msg[2];
static uint32_t sim_key_sleeps;

/* Sends an event: through to the firmware (its D0 back, the arguments as given) or kept (0). */
#define SIM_KEY_QUEUE 21u	/* what 0x603E60F0 holds here */

static bool sim_send_to(uint32_t queue, uint32_t event, uint32_t size, bool passes)
{
	uint32_t before = sim_post[3];
	int r;

	sim_data[0] = 0xABCD0003u;	/* the flag is the low half */
	sim_data[1] = event;
	sim_data[2] = event ^ 0x55u;
	sim_msg[0] = (uint32_t)sim_data;
	sim_msg[1] = size;
	r = call_queue_send(queue, 0xFFFFFFFFu, sim_msg);
	if (!passes)
		return r == 0 && sim_post[3] == before;
	return r == 0x5a && sim_post[3] == before + 1 && sim_post[0] == queue &&
	       sim_post[1] == 0xFFFFFFFFu && sim_post[2] == (uint32_t)sim_msg;
}

static bool sim_send(uint32_t event, uint32_t size, bool passes)
{
	return sim_send_to(SIM_KEY_QUEUE, event, size, passes);
}

static bool sim_key(uint32_t event, bool passes)
{
	return sim_send(event, 12, passes);
}

static bool sim_fn_press(void)
{
	uint32_t before = sim_press[2];
	int r = call_fn_press((uint32_t)sim_entry, 1);

	return r == 66 && sim_press[2] == before + 1 && sim_press[0] == (uint32_t)sim_entry &&
	       sim_press[1] == 1;
}

/* The look panel (plugin/filmlook/panel.c) on the same stand-ins: keys as the key driver posts them,
   the panel's task by hand. */
int panel_start(void);
bool panel_ready(void);
void panel_toggle(void);
void panel_tick(void);
const char *sim_panel_line(unsigned int l);
int sim_panel_paint(void);
void sim_panel_covered(void);
void sim_screen(int menu);

const char *sim_tag_label(void); /* filmlook.c */

static bool sim_tag_is(const char *want)
{
	const char *s = sim_tag_label();
	unsigned int i = 0;

	if (!s || !want)
		return s == want;
	while (s[i] && s[i] == want[i])
		i++;
	return s[i] == want[i];
}

static bool sim_line(unsigned int l, const char *want)
{
	const char *s = sim_panel_line(l);
	unsigned int i = 0;

	if (!s || !want)
		return !s && !want;
	while (s[i] && s[i] == want[i])
		i++;
	return s[i] == want[i];
}

/* A press and its release, both kept (or both passed). */
static bool sim_tap(uint32_t code, bool passes)
{
	bool a = sim_key(0x02000000u | code, passes), b = sim_key(0x02010000u | code, passes);

	panel_tick();
	return a && b;
}

/* one live view build, as the camera makes about 60 a second */
static void sim_live(void)
{
	sim_look_build(8, sim_mat_unit);
}

/* Keys the camera's driver can lose or send too fast. Starts and ends with the panel closed, Grain
   marked at OFF and the row at 1. */
static void sim_panel_keys(void)
{
	sim_live();
	panel_toggle();
	panel_tick();
	/* a release that never came: the second press is a step of its own, and one release ends it */
	SIM_CHECK(SIM_C_PANEL, sim_line(1, "<GRAIN OFF>"));
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02000008u, false) && sim_key(0x02000008u, false));
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02010008u, false) && sim_key(0x02010008u, true));
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, fl_grain_get() == 2);
	SIM_CHECK(SIM_C_PANEL, sim_tap(7, false) && sim_tap(7, false) && fl_grain_get() == 0);
	/* lost as the panel closed: the next press and its release are the camera's */
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02000007u, false));
	panel_toggle();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02000007u, true) && sim_key(0x02010007u, true));
	SIM_CHECK(SIM_C_PANEL, fl_grain_get() == 0);

	/* 20 presses before the task runs: the camera gets none, 16 count (9 entries: 1 + 16 is 8), and
	   the panel goes on working */
	panel_toggle();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_tap(5, false) && sim_line(0, "<Portra 400>") && sim_menu_value == 1);
	for (unsigned int i = 0; i < 20; i++)
		SIM_CHECK(SIM_C_PANEL, sim_key(0x02000008u, false) && sim_key(0x02010008u, false));
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_menu_value == 8);
	SIM_CHECK(SIM_C_PANEL, sim_tap(8, false) && sim_tap(8, false) && sim_menu_value == 1);
	SIM_CHECK(SIM_C_PANEL, sim_tap(6, false) && sim_line(1, "<GRAIN OFF>"));
	panel_toggle();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
}

extern unsigned int sim_preview_keys;	/* filmlook.c */
extern uint32_t sim_preview_last;
extern bool sim_preview_holds;

static void sim_panel(void)
{
	sim_queue_wrap = filmlook_hookwrap_queue_send;
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	SIM_TIMER = 0x32345678u;
	*(volatile uint32_t *)0x603F7AE8u = 0xAF010000u;	/* the firmware's OSD16 buffer table */
	*(volatile uint32_t *)0x603F7AECu = 0xAF064600u;
	SIM_CHECK(SIM_C_PANEL, sim_panel_paint() == 0);
	void sim_looks(void);
	sim_looks();
	sim_row(1);
	sim_screen(0);
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	SIM_CHECK(SIM_C_PANEL, oly_hook_install(&oly_hook_img_curve_build89) == 0);
	sim_live();
	SIM_CHECK(SIM_C_PANEL, panel_start() == 0);
	/* Fn released opens and closes the panel and leaves the row alone */
	sim_fn_setting = 2000;
	SIM_CHECK(SIM_C_PANEL, oly_hook_install(&oly_hook_fn_release) == 0);
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77 && sim_menu_value == 1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Portra 400>"));
	SIM_CHECK(SIM_C_PANEL, sim_tag_is(NULL));	/* the panel names the look */
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77 && sim_menu_value == 1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	/* in a menu it does neither */
	sim_screen(1);
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77 && sim_menu_value == 1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	/* nor in a directional menu (ISO, AF, WB, Drive): a part of the middle box is opaque */
	sim_screen(2);
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77 && sim_menu_value == 1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	/* with the histogram on a plain screen the whole box is opaque: it opens, and Fn closes it */
	sim_screen(3);
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Portra 400>"));
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	/* the crosshair grid (1 per cent of the box) and the level gauge (55) are plain screens: Fn opens, Fn closes */
	for (int scr = 4; scr <= 5; scr++) {
		sim_screen(scr);
		SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77);
		panel_tick();
		SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Portra 400>"));
		SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77);
		panel_tick();
		SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	}
	sim_screen(0);
	/* nor on a screen that looks like live view but where nothing is being built */
	SIM_TIMER -= 800000u;	/* counts down */
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77 && sim_menu_value == 1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	sim_live();
	SIM_CHECK(SIM_C_PANEL, sim_fn_release() == 77);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Portra 400>"));
	SIM_TIMER -= 800000u;	/* the builds stop: it closes */
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	SIM_CHECK(SIM_C_PANEL, sim_tag_is(NULL));	/* no tag without live view either */
	sim_live();
	/* the tag: the menu row's name, none at OFF */
	SIM_CHECK(SIM_C_PANEL, sim_tag_is("PORTRA"));
	sim_row(0);
	SIM_CHECK(SIM_C_PANEL, sim_tag_is(NULL));
	sim_row(1);
	SIM_CHECK(SIM_C_PANEL, oly_hook_remove(&oly_hook_fn_release) == 0);
	/* closed: every key passes */
	SIM_CHECK(SIM_C_PANEL, sim_tap(5, true) && sim_tap(4, true) && sim_tap(0x85, true));

	/* a press from before the panel keeps its release */
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02000008u, true));
	panel_toggle();
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02010008u, true));
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Portra 400>") && sim_line(1, " GRAIN OFF "));
	/* other queues, sizes and Fn pass with the panel open */
	SIM_CHECK(SIM_C_PANEL, sim_send_to(7, 0x02000005u, 12, true));
	SIM_CHECK(SIM_C_PANEL, sim_send(0x02000005u, 8, true) && sim_tap(0x0D, true));
	/* RIGHT and LEFT on Look move the row, wrapping */
	SIM_CHECK(SIM_C_PANEL, sim_tap(8, false) && sim_menu_value == 2 && sim_line(0, "<Velvia 50>"));
	SIM_CHECK(SIM_C_PANEL, sim_tap(7, false) && sim_tap(7, false) && sim_menu_value == 0);
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<Off>") && sim_line(1, " GRAIN OFF "));
	SIM_CHECK(SIM_C_PANEL, sim_tap(7, false) && sim_menu_value == 8 && sim_tap(8, false) &&
				       sim_tap(8, false) && sim_menu_value == 1);
	int sim_every_look(const int16_t *m); /* filmlook.c */
	SIM_CHECK(SIM_C_FILM, sim_every_look(sim_mat_unit) == 0);

	/* DOWN to Grain: thirds, held at OFF and HIGH; each on the brightness layers only */
	SIM_CHECK(SIM_C_GRAIN, oly_hook_install(&oly_hook_nr_build) == 0);
	SIM_CHECK(SIM_C_GRAIN, sim_line(2, NULL));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(6, false) && sim_line(0, " Portra 400 ") &&
				       sim_line(1, "<GRAIN OFF>"));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(7, false) && fl_grain_get() == 0 && sim_nr(0, 4, 0x15, 0x100, 48, 16));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && sim_line(1, "<GRAIN LOW>") &&
				       sim_nr(0, 4, 0x15, 170, 31, 33));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && sim_line(1, "<GRAIN STANDARD>") &&
				       sim_nr(1, 4, 0x15, 85, 15, 49));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && sim_line(1, "<GRAIN HIGH>") &&
				       sim_nr(0, 4, 0x15, 0, 0, 64));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && fl_grain_get() == 3 && sim_grain == 3);
	/* from ISO band 5 full is held at 2/3, unless filmlook.graincap=off */
	SIM_CHECK(SIM_C_GRAIN, sim_nr(0, 5, 0x15, 85, 15, 49) && sim_nr(0, 7, 0x15, 85, 15, 49));
	void sim_graincap(int on); /* filmlook.c */
	sim_graincap(0);
	SIM_CHECK(SIM_C_GRAIN, sim_nr(0, 5, 0x15, 0, 0, 64));
	sim_graincap(1);
	/* left alone: the review pass, the other modes, Grainy Film's two codes, and OFF */
	SIM_CHECK(SIM_C_GRAIN, sim_nr(4, 4, 0x15, 0x100, 48, 16) && sim_nr(5, 4, 0x15, 0x100, 48, 16));
	SIM_CHECK(SIM_C_GRAIN, sim_nr(0, 4, 0x4A, 0x100, 48, 16) && sim_nr(1, 4, 0x53, 0x100, 48, 16));
	sim_row(0);
	SIM_CHECK(SIM_C_GRAIN, sim_nr(0, 4, 0x15, 0x100, 48, 16));
	sim_row(1);
	/* the lines wrap, both ways; with the look at OFF the grain stays as set, and is not used */
	SIM_CHECK(SIM_C_GRAIN, sim_tap(6, false) && sim_line(0, "<Portra 400>"));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(7, false) && sim_menu_value == 0 && sim_line(1, " GRAIN HIGH "));
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && sim_menu_value == 1);
	/* another look: the grain stays */
	SIM_CHECK(SIM_C_GRAIN, sim_tap(8, false) && sim_menu_value == 2 && sim_line(1, " GRAIN HIGH ") &&
				       sim_tap(7, false) && sim_menu_value == 1);
	SIM_CHECK(SIM_C_GRAIN, sim_tap(5, false) && sim_line(1, "<GRAIN HIGH>"));
	for (unsigned int i = 0; i < 4; i++)
		SIM_CHECK(SIM_C_GRAIN, sim_tap(7, false));
	SIM_CHECK(SIM_C_GRAIN, fl_grain_get() == 0 && sim_nr(0, 4, 0x15, 0x100, 48, 16));
	/* turned to ART or SCN: the panel closes */
	sim_art = 1;
	sim_live();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	sim_art = 0;
	SIM_CHECK(SIM_C_PANEL, !fl_mode_locked());
	panel_toggle();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(1, "<GRAIN OFF>"));
	SIM_CHECK(SIM_C_GRAIN, sim_grain_unhook());

	/* a key held as the panel closes: OK's own release is kept after it closed */
	SIM_CHECK(SIM_C_PANEL, sim_key(0x02000004u, false));
	/* RAW Data Edit's preview sees each key first, may keep it, and posts it later past the hook */
	SIM_CHECK(SIM_C_PANEL, sim_preview_keys && sim_preview_last == 0x02000004u);
	{
		static const uint32_t key[3] = { 1, 0x02000004u, 2 };
		void panel_post(const uint32_t k[3], unsigned int timeout);
		uint32_t posts, seen = sim_preview_keys;

		sim_preview_holds = true;
		SIM_CHECK(SIM_C_PANEL, sim_key(0x0200000Eu, false));
		sim_preview_holds = false;
		posts = sim_post[3];
		panel_post(key, 9);
		SIM_CHECK(SIM_C_PANEL, sim_post[3] == posts + 1 && sim_post[0] == SIM_KEY_QUEUE && sim_post[1] == 9 &&
			  sim_preview_keys == seen + 1);
	}
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL) && sim_key(0x02010004u, false));
	oly_log_flush();
	SIM_CHECK(SIM_C_PANEL, sim_has("FILMFX  LOG", "closed: OK"));
	SIM_CHECK(SIM_C_PANEL, sim_tap(5, true));

	/* another button closes it and passes; the line marked is kept */
	panel_toggle();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(1, "<GRAIN OFF>"));
	SIM_CHECK(SIM_C_PANEL, sim_tap(0x85, true) && sim_line(0, NULL));
	oly_log_flush();
	SIM_CHECK(SIM_C_PANEL, sim_has("FILMFX  LOG", "closed: another button (85)"));
	/* Fn closes it */
	panel_toggle();
	panel_tick();
	panel_toggle();
	panel_tick();
	oly_log_flush();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL) && sim_has("FILMFX  LOG", "closed: Fn"));
	/* a menu closes it: on the shown buffer, or one that covered the lines */
	panel_toggle();
	panel_tick();
	sim_screen(1);
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL) && sim_tap(5, true));
	sim_screen(0);
	panel_toggle();
	panel_tick();
	sim_panel_covered();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL));
	/* ten seconds without a key close it */
	panel_toggle();
	panel_tick();
	SIM_TIMER -= 9000000u;	/* the counter counts down */
	sim_live();
	panel_tick();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, "<GRAIN OFF>") || sim_line(1, "<GRAIN OFF>"));
	SIM_TIMER -= 1100000u;
	sim_live();
	panel_tick();
	oly_log_flush();
	SIM_CHECK(SIM_C_PANEL, sim_line(0, NULL) && sim_has("FILMFX  LOG", "closed: idle"));
	sim_panel_keys();
	/* RAW Data Edit: the Execute / Cancel dialog on screen */
	{
		unsigned int sim_pick(void); /* filmlook.c */
		const char *sim_dialog_line(unsigned int l);
		void sim_dialog_screen(unsigned int ink); /* filmlook.c */

		void sim_fl_read(void); /* filmlook.c */

		/* the stills' builder too: a develop goes through it */
		sim_curve_wrap = filmlook_hookwrap_img_curve_build;
		SIM_CHECK(SIM_C_PANEL, oly_hook_install(&oly_hook_img_curve_build) == 0);
		sim_row(1);
		sim_dialog_screen(0);
		SIM_CHECK(SIM_C_PANEL, sim_tap(8, true));
		sim_dialog_screen(3);	/* the erase confirm */
		SIM_CHECK(SIM_C_PANEL, sim_tap(8, true) && sim_pick() == 0);
		sim_dialog_screen(7);
		SIM_CHECK(SIM_C_PANEL, sim_str_is(sim_dialog_line(0), "<CURRENT>") &&
					       sim_str_is(sim_dialog_line(1), "Portra 400"));
		/* UP, DOWN and OK stay the camera's; RIGHT and LEFT are kept and step the pick */
		SIM_CHECK(SIM_C_PANEL, sim_tap(5, true) && sim_tap(6, true) && sim_tap(4, true));
		SIM_CHECK(SIM_C_PANEL, sim_tap(8, false) && sim_pick() == 1 && sim_menu_value == 1);
		SIM_CHECK(SIM_C_PANEL, sim_str_is(sim_dialog_line(0), "<Off>") && !sim_dialog_line(1));
		sim_look_build(0, sim_mat_unit);
		SIM_CHECK(SIM_C_PANEL, sim_look_mat(sim_mat_unit));
		SIM_CHECK(SIM_C_PANEL, sim_tap(7, false) && sim_tap(7, false) && sim_pick() == 9);
		SIM_CHECK(SIM_C_PANEL, sim_tap(8, false) && sim_tap(8, false) && sim_tap(8, false) &&
					       sim_pick() == 2);
		SIM_CHECK(SIM_C_PANEL, sim_str_is(sim_dialog_line(0), "<Portra 400>") &&
					       sim_str_is(sim_dialog_line(1), "GRAIN OFF"));
		/* the develop takes the pick over the setting */
		sim_row(0);
		sim_dialog_screen(0);
		sim_look_build(0, sim_mat_unit);
		SIM_CHECK(SIM_C_PANEL, !sim_look_mat(sim_mat_unit) && sim_menu_value == 0);
		/* live view drops it */
		sim_live();
		SIM_CHECK(SIM_C_PANEL, sim_pick() == 0);
		sim_look_build(0, sim_mat_unit);
		SIM_CHECK(SIM_C_PANEL, sim_look_mat(sim_mat_unit));
		/* ART and SCN: the dialog's keys stay the camera's */
		sim_dialog_screen(7);
		sim_art = 1;
		sim_fl_read();
		SIM_CHECK(SIM_C_PANEL, sim_tap(8, true) && sim_pick() == 0);
		sim_art = 0;
		sim_fl_read();
		sim_dialog_screen(0);
		sim_row(1);
		SIM_CHECK(SIM_C_PANEL, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	}
	SIM_CHECK(SIM_C_PANEL, oly_hook_remove(&oly_hook_queue_send) == 0);
	SIM_CHECK(SIM_C_PANEL, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
}

static void sim_row_gone(void);

/* A boot of the plugin with this FILMFX.CFG (NULL: none), as after switching off and on: only the settings' block is
   still there. */
SIM_FAR static void sim_picture_boot(const char *cfg)
{
	sim_boot();
	lt.bad = 0;
	SIM_GRAIN_COUNT = 4;
	SIM_MENU_COUNT = 9;
	sim_art = sim_mode = 0;
	sim_texts();
	sim_delete("FILMFX  CFG");
	if (cfg)
		SIM_CHECK(SIM_C_PICTURE, sim_put("FILMFX  CFG", cfg, sim_strlen(cfg)) != NULL);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_queue_wrap = filmlook_hookwrap_queue_send;
	sim_on_sleep = sim_row_gone;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	sim_on_sleep = 0;
	oly_file_read_only(false);
}

SIM_FAR static void sim_picture_off(void)
{
	static struct oly_hook *const hooks[] = {
		&oly_hook_img_curve_build, &oly_hook_img_curve_build89, &oly_hook_img_curve_upload,
		&oly_hook_exif_serialize, &oly_hook_fn_release, &oly_hook_queue_send, &oly_hook_camera_info_set,
	};

	for (unsigned int i = 0; i < sizeof(hooks) / sizeof(hooks[0]); i++)
		SIM_CHECK(SIM_C_PICTURE, oly_hook_remove(hooks[i]) == 0);
	SIM_CHECK(SIM_C_PICTURE, sim_grain_unhook());
}

/* The camera's picture mode set to v, live view and a still built: the rows show `row` and `grain`, both builds have
   the matrix of `contrast`'s look, or the camera's own with `row` 0. */
int sim_tone_of(unsigned int look); /* filmlook.c: the contrast the builder is to see */

SIM_FAR static bool sim_picture_is(unsigned int v, unsigned int row, unsigned int grain, int contrast)
{
	fw_camera_info_set(175, v);
	if (sim_menu_value != row || sim_grain != grain || (unsigned int)fl_grain_get() != grain)
		return false;
	for (unsigned int mode = 0; mode <= 8; mode += 8) {
		int8_t picture;

		lt.local[0x1D] = 1;
		lt.local[0x1E] = 2;
		lt.local[0x1F] = mode ? 1 : -1;	/* High Key, Low Key */
		lt.local[0x21] = 1;
		sim_look_build(mode, sim_mat_unit);
		picture = lt.local[0x25];
		if (sim_look_mat(sim_mat_unit) != !row || lt.local[0x1D] != 1 || lt.local[0x1E] != 2 ||
		    lt.local[0x1F] != (mode ? 1 : -1) || lt.local[0x21] != 1)
			return false;
		if (row && (sim_local_seen[2] != contrast || sim_local_seen[3] || sim_local_seen[9] != 1))
			return false;	/* a look is built on Natural, gradation Normal */
		if (!row && (sim_local_seen[2] != 2 || sim_local_seen[3] != lt.local[0x1F] || sim_local_seen[9] != picture))
			return false;
	}
	lt.local[0x1D] = lt.local[0x1E] = lt.local[0x1F] = lt.local[0x21] = 0;
	/* the noise filter: the mode's grain */
	return (fl_grain_level() == (row ? grain : 0)) && lt.bad == 0;
}

/* Each picture mode's look and grain (docs/notes/ep2/21-looks-by-picture-mode.md). */
SIM_FAR static void sim_pictures(void)
{
	static const char eight[] = SIM_SEVEN "filmlook.slot8=AcrosR\r\n";
	static const char turned[] = "filmlook.slot1=TriX\r\nfilmlook.slot2=Portra400\r\nfilmlook.slot3=Portra400\r\n"
				     "filmlook.slot5=Off\r\nfilmlook.slot7=Gold200\r\n";
	static const char other[] = "filmlook.tag=on\r\n";
	unsigned int sim_look_count(void); /* filmlook.c */

	SIM_TIMER = 0x32345678u;
	/* a camera that has no choices yet: the first ones */
	*(volatile uint32_t *)(0x603D5FF8u + 0xFF00u) = 0;
	sim_picture = 2;
	sim_picture_boot(eight);
	SIM_CHECK(SIM_C_PICTURE, sim_look_count() == 8);
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(1, 2, 0, 2) && sim_picture_is(2, 0, 0, 0));	/* Velvia, none */
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(3, 1, 0, -1) && sim_picture_is(4, 4, 0, sim_tone_of(3)));
	/* the same look is the same picture in every mode */
	static const uint32_t with[] = { 1, 2, 3, 4 };
	for (unsigned int i = 0; i < 4; i++) {
		fw_camera_info_set(175, with[i]);
		fw_camera_info_set(266, 1);
		sim_look_build(8, sim_mat_unit);
		SIM_CHECK(SIM_C_PICTURE, sim_look_mat(sim_film_portra));
	}
	/* one of its own for each: from the menu's rows, and by the panel's way */
	fw_camera_info_set(175, 1);
	fw_camera_info_set(266, 2);
	fw_camera_info_set(89, 1);
	fw_camera_info_set(175, 2);
	SIM_CHECK(SIM_C_PICTURE, sim_menu_value == 1 && sim_grain == 0);
	sim_row(3);
	sim_grain_pick(2);
	fw_camera_info_set(175, 3);
	fw_camera_info_set(89, 3);
	fw_camera_info_set(175, 4);
	fw_camera_info_set(266, 0);
	const int trix = sim_tone_of(22), gold = sim_tone_of(3);
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(1, 2, 1, 2) && sim_picture_is(2, 3, 2, trix) &&
					 sim_picture_is(3, 1, 3, -1) && sim_picture_is(4, 0, 0, 0));
	/* Monotone, Custom and i-Enhance: nothing, though two of them look like Natural to the builder; a choice there is none,
	   and Fn opens nothing */
	static const uint32_t without[] = { 5, 6, 7 };
	sim_fn_setting = 2000;
	sim_screen(0);
	for (unsigned int i = 0; i < 3; i++) {
		SIM_CHECK(SIM_C_PICTURE, sim_picture_is(without[i], 0, 0, 0));
		fw_camera_info_set(266, 3);
		fw_camera_info_set(89, 2);
		SIM_CHECK(SIM_C_PICTURE, sim_picture_is(without[i], 0, 0, 0) && sim_nr(0, 4, 0x15, 0x100, 48, 16));
		(void)sim_fn_release();
		panel_tick();
		SIM_CHECK(SIM_C_PICTURE, sim_line(0, NULL) && sim_tag_is(NULL));
	}
	/* the panel follows the mode, and closes in one without looks */
	fw_camera_info_set(175, 2);
	sim_live();
	(void)sim_fn_release();
	panel_tick();
	SIM_CHECK(SIM_C_PICTURE, sim_line(0, "<Tri-X 400>") && sim_line(1, " GRAIN STANDARD ") && sim_line(2, NULL));
	fw_camera_info_set(175, 1);
	panel_tick();
	SIM_CHECK(SIM_C_PICTURE, sim_line(0, "<Velvia 50>") && sim_line(1, " GRAIN LOW "));
	fw_camera_info_set(175, 5);
	panel_tick();
	SIM_CHECK(SIM_C_PICTURE, sim_line(0, NULL));
	/* the picture mode changed past the hook: the poll finds it */
	void sim_fl_read(void); /* filmlook.c */
	sim_picture = 1;
	sim_fl_read();
	SIM_CHECK(SIM_C_PICTURE, sim_menu_value == 2 && sim_grain == 1);
	/* the camera's RESET, past the hook too: the rows show the choices again, which stay */
	sim_menu_value = sim_grain = 0;
	sim_picture = 2;
	sim_fl_read();
	SIM_CHECK(SIM_C_PICTURE, sim_menu_value == 3 && sim_grain == 2);
	/* or, before the poll has seen it, OFF picked in the menu: as the row now shows OFF, it has to count */
	sim_menu_value = 0;
	fw_camera_info_set(266, 0);
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(2, 0, 2, 0));
	fw_camera_info_set(266, 3);
	sim_picture_off();

	/* off and on, the list turned round, shorter, one look twice: each mode has its own look or, not offered, none */
	sim_menu_value = sim_grain = 7;
	sim_picture_boot(turned);
	SIM_CHECK(SIM_C_PICTURE, sim_look_count() == 3);
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(2, 1, 2, trix) && sim_picture_is(3, 2, 3, -1) && sim_picture_is(4, 0, 0, 0));
	/* Vivid's Velvia: the row at OFF written back by OK, and another grain, leave it kept */
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(1, 0, 1, 0));
	fw_camera_info_set(266, 0);
	fw_camera_info_set(89, 1);
	fw_camera_info_set(89, 2);
	/* but Muted is chosen anew */
	fw_camera_info_set(175, 3);
	fw_camera_info_set(266, 3);
	sim_picture_off();

	/* without slot lines, or without a file: every look, by the number it has */
	for (unsigned int i = 0; i < 2; i++) {
		sim_picture_boot(i ? NULL : other);
		SIM_CHECK(SIM_C_PICTURE, sim_look_count() == 25);
		SIM_CHECK(SIM_C_PICTURE, sim_picture_is(1, 8, 2, 2) && sim_picture_is(3, 3, 3, gold));
		/* Tri-X is look 22: past the image's list, whose row says OFF; the look is there all the same */
		fw_camera_info_set(175, 2);
		sim_look_build(8, sim_mat_unit);
		SIM_CHECK(SIM_C_PICTURE, sim_menu_value == 0 && !sim_look_mat(sim_mat_unit) && sim_tag_is("TRI-X"));
		sim_picture_off();
	}

	/* the first list again: as chosen */
	sim_picture_boot(eight);
	SIM_CHECK(SIM_C_PICTURE, sim_picture_is(1, 2, 2, 2) && sim_picture_is(2, 3, 2, trix) &&
					 sim_picture_is(3, 4, 3, gold) && sim_picture_is(4, 0, 0, 0));
	sim_picture = 2;
	sim_fl_read();
	sim_row(1);
	sim_grain_pick(0);
	sim_picture_off();
}

/* osdname.c's task (filmlook.c). */
static void sim_osdtask_checks(void)
{
	int sim_osdtask(void), sim_osdidle(void);
	void sim_task_sleep(void);

	SIM_TIMER = 0x32345678u;
	sim_boot();	/* clears .bss, the hook and the flag below too: set them after it */
	sim_any_sleep = true;
	sim_on_sleep = sim_task_sleep;
	SIM_CHECK(SIM_C_NAMETASK, sim_osdtask() == 0);
	sim_boot();	/* clears the task's "already wrapped" */
	sim_any_sleep = true;
	sim_on_sleep = sim_task_sleep;
	SIM_CHECK(SIM_C_NAMETASK, sim_osdidle() == 0);
	sim_on_sleep = 0;
	sim_any_sleep = false;
}

/* What plugin_main starts, in its order. */
enum { SIM_H_BUILD, SIM_H_BUILD89, SIM_H_UPLOAD, SIM_H_EXIF, SIM_H_NR, SIM_H_FN, SIM_H_QUEUE, SIM_H_BLOCK, SIM_H_EXEC, SIM_H_SET, SIM_H_N };
static struct oly_hook *const sim_start_hooks[SIM_H_N] = {
	&oly_hook_img_curve_build, &oly_hook_img_curve_build89, &oly_hook_img_curve_upload,
	&oly_hook_exif_serialize, &oly_hook_nr_build, &oly_hook_fn_release, &oly_hook_queue_send,
	&oly_hook_img_block_convert, &oly_hook_img_exec, &oly_hook_camera_info_set,
};
#define SIM_H_ALL ((1u << SIM_H_N) - 1u)

/* Hook h is in place (`in`), or its entry holds the camera's own bytes. */
static bool sim_hook_is(const struct oly_hook *h, bool in)
{
	const volatile uint8_t *e = OLY_UNCACHED(h->entry);

	if (in)
		return h->installed && e[0] == 0xdc;
	for (unsigned int i = 0; i < h->length; i++)
		if (e[i] != h->original[i])
			return false;
	return !h->installed;
}

static void sim_row_gone(void)
{
	SIM_GRAIN_COUNT = 2;	/* ends the plugin's polling */
}

/* A boot of the plugin where hook `bad` (SIM_H_N: none) finds other bytes at its entry and the task
   `task` (0: none) is refused: the hooks of `in` stay, the others leave the camera's code as it was, and
   `tasks` tasks run. */
SIM_FAR static void sim_start_with(unsigned int bad, void (*task)(void), unsigned int in, unsigned int tasks)
{
	/* the last line is wrong: slot 1 stays as the line before it says */
	static const char cfg[] = "filmlook.debuglog=off\r\nfilmlook.panel=on\r\nfilmlook.slot2=Velvia\r\n"
				  "filmlook.slot1=Portra400\r\nfilmlook.slot1=Portra 400\r\n";
	volatile uint8_t *e = bad < SIM_H_N ? OLY_UNCACHED(sim_start_hooks[bad]->entry) : 0;
	bool panel = in >> SIM_H_QUEUE & 1u;
	struct oly_cfg_stats st;
	uint32_t before;

	sim_boot();
	lt.bad = 0;
	lt.local[0x1D] = lt.local[0x1E] = lt.local[0x21] = 0;
	SIM_GRAIN_COUNT = 4;
	SIM_MENU_COUNT = 9;
	sim_art = sim_mode = 0;
	sim_fn_setting = 2000;
	sim_texts();
	SIM_CHECK(SIM_C_START, sim_put("FILMFX  CFG", cfg, sizeof(cfg) - 1) != NULL);
	sim_curve_wrap = filmlook_hookwrap_img_curve_build;
	sim_curve89_wrap = filmlook_hookwrap_img_curve_build89;
	sim_queue_wrap = filmlook_hookwrap_queue_send;
	sim_on_sleep = sim_row_gone;
	before = sim.tasks;
	sim.task_fail = (uint32_t)task;
	if (e)
		e[0] ^= 0xFFu;
	filmlook_main(OLY_LOAD_BASE, 0x1234);
	if (e)
		e[0] ^= 0xFFu;
	sim.task_fail = 0;
	sim_on_sleep = 0;
	oly_file_read_only(false);

	oly_cfg_get_stats(&st);
	SIM_CHECK(SIM_C_START, st.applied == 4 && st.invalid == 1 && st.unknown == 0);
	for (unsigned int i = 0; i < SIM_H_N; i++)
		SIM_CHECK(SIM_C_START, sim_hook_is(sim_start_hooks[i], in >> i & 1u));
	SIM_CHECK(SIM_C_START, sim.tasks - before == tasks);
	SIM_CHECK(SIM_C_START, panel_ready() == panel);
	/* the look on the stills and on live view, or on neither */
	const int16_t *want = in & 1u << SIM_H_BUILD ? sim_film_portra : sim_mat_unit;

	sim_look_build(0, sim_mat_unit);
	SIM_CHECK(SIM_C_START, sim_look_mat(want));
	sim_look_build(8, sim_mat_unit);
	SIM_CHECK(SIM_C_START, sim_look_mat(want) && lt.bad == 0);
	/* Fn opens the panel; without a panel it steps the row; without its hook it does nothing of ours */
	sim_screen(0);
	SIM_CHECK(SIM_C_START, sim_fn_release() == 77);
	bool fn = in >> SIM_H_FN & 1u;

	SIM_CHECK(SIM_C_START, sim_menu_value == (fn && !panel ? 2u : 1u));
	sim_row(1);	/* kept for the next boot */
	/* the arrows are the camera's unless the panel is open */
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	SIM_CHECK(SIM_C_START, sim_key(0x02000005u, !(fn && panel)));
	for (unsigned int i = 0; i < SIM_H_N; i++)
		SIM_CHECK(SIM_C_START, oly_hook_remove(sim_start_hooks[i]) == 0 &&
					       sim_hook_is(sim_start_hooks[i], false));
}

static void sim_start_failures(void)
{
	void flpanel_task(void), osdname_task(void); /* filmlook.c */

	SIM_TIMER = 0x32345678u;
	sim_delete("FILMFX  LKS");
	sim_row(1);
	sim_start_with(SIM_H_N, 0, SIM_H_ALL, 2);	/* nothing fails: the name's task and the panel's */
	/* one of the two builders: the other is taken out again and nothing else starts */
	sim_start_with(SIM_H_BUILD, 0, 0, 0);
	sim_start_with(SIM_H_BUILD89, 0, 0, 0);
	/* the others are left out, each on its own */
	for (unsigned int h = SIM_H_UPLOAD; h <= SIM_H_FN; h++)
		sim_start_with(h, 0, SIM_H_ALL & ~(1u << h), 2);
	/* the panel: neither its hook nor its task without the other */
	/* the grain texture has both its hooks or neither */
	sim_start_with(SIM_H_BLOCK, 0, SIM_H_ALL & ~(1u << SIM_H_BLOCK | 1u << SIM_H_EXEC), 2);
	sim_start_with(SIM_H_EXEC, 0, SIM_H_ALL & ~(1u << SIM_H_BLOCK | 1u << SIM_H_EXEC), 2);
	sim_start_with(SIM_H_SET, 0, SIM_H_ALL & ~(1u << SIM_H_SET), 2);
	sim_start_with(SIM_H_QUEUE, 0, SIM_H_ALL & ~(1u << SIM_H_QUEUE), 1);
	sim_start_with(SIM_H_N, flpanel_task, SIM_H_ALL & ~(1u << SIM_H_QUEUE), 1);
	/* nothing would draw the panel: it is left out too, and the camera keeps its keys */
	sim_start_with(SIM_H_N, osdname_task, SIM_H_ALL & ~(1u << SIM_H_QUEUE), 0);
	/* the log without its task: reported, and a flush by hand still writes */
	sim_boot();
	sim_delete("FILMFX  LOG");
	sim.task_fail = (uint32_t)flog_flusher_task;
	SIM_CHECK(SIM_C_START, oly_log_start() == -1);
	sim.task_fail = 0;
	oly_log("without a task");
	oly_log_flush();
	SIM_CHECK(SIM_C_START, sim_has("FILMFX  LOG", "without a task"));
}

static void sim_keys(void)
{
	if (++sim_key_sleeps != 1) {
		kp_stop = 1;
		return;
	}
	/* Fn FUNCTION not OFF: no claim window */
	sim_fn_setting = 364;
	SIM_CHECK(SIM_C_KEYS, sim_fn_press() && sim_key(0x02000004u, true));
	sim_fn_setting = 2000;
	SIM_CHECK(SIM_C_KEYS, sim_fn_press());
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02000005u, false));	/* Up: kept */
	SIM_CHECK(SIM_C_KEYS, sim_send_to(7, 0x02000006u, 12, true));	/* not the key queue */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x0200000Bu, true));	/* a low code outside OK..Right */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02000100u, true));	/* half press */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x0200000Du, true));	/* Fn */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02010006u, true));	/* a release of a press not kept */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02010005u, false));	/* of the kept press */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x03010005u, true));	/* not an input event */
	SIM_CHECK(SIM_C_KEYS, sim_send(0x02000005u, 8, true));	/* not an event's size */
	/* a press inside the window, released after it: both kept */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02000007u, false));
	SIM_TIMER -= 11000000u;	/* counts down: 11 s later */
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02010007u, false));
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02000005u, true));	/* the window has ended */
	/* Fn after a window that lapsed with no key press in between opens a new one */
	SIM_CHECK(SIM_C_KEYS, sim_fn_press());
	SIM_TIMER -= 11000000u;
	SIM_CHECK(SIM_C_KEYS, sim_fn_press() && sim_key(0x02000006u, false));
	SIM_CHECK(SIM_C_KEYS, sim_key(0x02010006u, false));
	/* Fn again inside the window ends it */
	SIM_CHECK(SIM_C_KEYS, sim_fn_press() && sim_key(0x02000008u, true));
}

static void sim_keyprobe(void)
{
	const volatile uint8_t *e, *f;

	sim_boot();
	sim_delete("FILMFX  LOG");
	sim_boot();
	SIM_TIMER = 0x32345678u;
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	*(volatile uint32_t *)0x6038983Cu = 0;
	*(volatile uint32_t *)0x60450600u = 0x0000002Au;
	*(volatile uint16_t *)0x604505FCu = 0x1234;
	sim_on_sleep = sim_keys;
	sim_queue_wrap = keyprobe_hookwrap_queue_send;
	keyprobe_main(OLY_LOAD_BASE, 0x1234);
	sim_on_sleep = 0;
	e = OLY_UNCACHED(oly_hook_queue_send.entry);
	f = OLY_UNCACHED(oly_hook_fn_press.entry);
	SIM_CHECK(SIM_C_KEYS, sim_key_sleeps == 2 && e[0] == 0xdc && f[0] == 0xdc);
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "hook queue_send install 0, fn_press install 0"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "Fn press 5: entry"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "ev 02000005 param 02000050 queue 21 claimed 1"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "ev 02000100 param 02000155 queue 21 claimed 0"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "flag 3"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "key queue 21 mode 0"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "mode 0 ui 0000002a 1234"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "ev 02000006 param 02000053 queue 7 claimed 0"));
	SIM_CHECK(SIM_C_KEYS, !sim_has("FILMFX  LOG", "ev 03010005"));
	SIM_CHECK(SIM_C_KEYS, sim_has("FILMFX  LOG", "keyprobe: done"));
	SIM_CHECK(SIM_C_KEYS, oly_hook_remove(&oly_hook_queue_send) == 0 && e[0] == 0x82);
	SIM_CHECK(SIM_C_KEYS, oly_hook_remove(&oly_hook_fn_press) == 0 && f[0] == 0xcf);
}

/* plugin/screenprobe (screenprobe.c): Fn releases in the key queue write the layers' visible
   part. */
void screenprobe_main(uint32_t load_base, uint32_t image_size);
extern volatile uint32_t sp_stop;
int screenprobe_hookwrap_queue_send(const uint32_t *r, const uint32_t *s);
unsigned screenprobe_hookwrap_img_curve_build(const uint32_t *r, const uint32_t *s);

static uint32_t sim_probe_sleeps;

static void sim_probe_sleep(void)
{
	sim_probe_sleeps++;
	if (sim_probe_sleeps == 1) {
		sim_look_build(0, sim_mat_unit);	/* a photo: the writes wait */
		SIM_CHECK(SIM_C_SCREEN, sim_send_to(SIM_KEY_QUEUE, 0x0200000Du, 12, true));
		SIM_CHECK(SIM_C_SCREEN, sim_send_to(SIM_KEY_QUEUE, 0x0201000Du, 12, true));
	}
	if (sim_probe_sleeps >= 3)
		sp_stop = 1;
}

/* Byte `at` of a card file of `size` bytes holds `want`. */
static bool sim_byte(const char *name, uint32_t size, uint32_t at, uint8_t want)
{
	struct sim_slot *s = sim_find(name);

	return s && s->size == size && s->data[at] == want;
}

static void sim_screenprobe_run(void)
{
	sim_probe_sleeps = 0;
	sp_stop = 0;
	sim_any_sleep = true;
	sim_on_sleep = sim_probe_sleep;
	sim_queue_wrap = screenprobe_hookwrap_queue_send;
	sim_curve_wrap = screenprobe_hookwrap_img_curve_build;
	screenprobe_main(OLY_LOAD_BASE, 0x1234);
	sim_any_sleep = false;
	sim_on_sleep = 0;
	SIM_CHECK(SIM_C_SCREEN, oly_hook_remove(&oly_hook_queue_send) == 0);
	SIM_CHECK(SIM_C_SCREEN, oly_hook_remove(&oly_hook_fn_release) == 0);
	SIM_CHECK(SIM_C_SCREEN, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_SCREEN, oly_hook_remove(&oly_hook_img_curve_build) == 0);
}

static void sim_screenprobe(void)
{
	static const uint32_t table[3] = { 0x603F7AE8u, 0x603F7AD8u, 0x603F7AF8u };
	static const uint32_t buf[3][2] = { { 0xAF010000u, 0xAF064600u },
		{ 0xAF0B8C00u, 0xAF10D200u }, { 0xAEEBE800u, 0xAEF67400u } };
	char name[12];

	sim_boot();
	sim_delete("FILMFX  LOG");
	sim_boot();
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	for (unsigned int l = 0; l < 3; l++)
		for (unsigned int b = 0; b < 2; b++) {
			uint32_t pitch = l == 2 ? 960u : 480u;
			volatile uint8_t *p = (volatile uint8_t *)buf[l][b];

			*(volatile uint32_t *)(table[l] + 4 * b) = buf[l][b];
			p[0] = (uint8_t)(0x10 * l + b);		/* first byte of the first line */
			p[120 * pitch] = (uint8_t)(0x80 + l + b);	/* of line 120 */
			p[239 * pitch + (l == 2 ? 319u : 159u)] = (uint8_t)(0x40 + l + b);
		}
	*(volatile uint32_t *)0x9BE00038u = 0x2F010000u;
	sim_screenprobe_run();
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P8BIN", 1024, 0x3B, 0x2F));
	SIM_CHECK(SIM_C_SCREEN, sim_has("FILMFX  LOG", "waited for a photo to be saved"));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P0BIN", 38400, 0, 0x00));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P1BIN", 38400, 38399, 0x41));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P2BIN", 38400, 0, 0x10));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P3BIN", 38400, 120 * 160, 0x82));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P4BIN", 38400, 0, 0x20));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P5BIN", 38400, 0, 0x82));
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN01P7BIN", 38400, 38399, 0x43));
	SIM_CHECK(SIM_C_SCREEN, sim_has("FILMFX  LOG", "first shot 1, layer addresses match 1"));
	SIM_CHECK(SIM_C_SCREEN, sim_has("FILMFX  LOG", "Fn 1: handler ran 0"));
	SIM_CHECK(SIM_C_SCREEN, sim_has("FILMFX  LOG", "shot 1: done, 0 files failed"));
	/* the next start goes on after what is on the card (room for one set only) */
	for (unsigned int i = 0; i < 11; i++)
		name[i] = "SCRN01P0BIN"[i];
	name[11] = 0;
	for (char p = '1'; p <= '8'; p++) {
		name[7] = p;
		sim_delete(name);
	}
	sim_screenprobe_run();
	SIM_CHECK(SIM_C_SCREEN, sim_byte("SCRN02P7BIN", 38400, 38399, 0x43));
	SIM_CHECK(SIM_C_SCREEN, sim_has("FILMFX  LOG", "first shot 2,"));
	for (char n = '1'; n <= '2'; n++)
		for (char p = '0'; p <= '8'; p++) {
			name[5] = n;
			name[7] = p;
			sim_delete(name);
		}
}

extern volatile uint32_t rp_stop;
static uint32_t sim_hold_sleeps;
static bool sim_hold_early;

static void sim_hold_sleep(void)
{
	sim_hold_sleeps++;
	if (sim_hold_sleeps == 1)
		sim_look_build(0, sim_mat_unit);	/* and no EXIF call */
	if (sim_hold_sleeps == 15)	/* past the quiet time, under the cap */
		sim_hold_early = sim_has("FILMFX  LOG", "still build");
	SIM_TIMER -= 1000000u;
	if (sim_hold_sleeps >= 40)
		rp_stop = 1;
}

/* plugin/rawprobe (rawprobe.c): a LEFT on the RAW dialog, a dial turn, a still build, an EXIF call
   and an Fn release end up in the log and the snapshot files; nothing is kept from the camera. */
void rawprobe_main(uint32_t load_base, uint32_t image_size);
extern volatile uint32_t rp_stop;
int rawprobe_hookwrap_queue_send(const uint32_t *r, const uint32_t *s);
unsigned rawprobe_hookwrap_img_curve_build(const uint32_t *r, const uint32_t *s);
void rawprobe_hookwrap_exif_serialize(const uint32_t *r, const uint32_t *s);
static void sim_px(uint32_t x, uint32_t y, unsigned int c)
{
	volatile uint8_t *p = (volatile uint8_t *)0xAF010000u + y * 480u + x / 2;

	*p = x & 1 ? (uint8_t)((*p & 0x0F) | c << 4) : (uint8_t)((*p & 0xF0) | c);
}

static void sim_raw_dialog(void)
{
	static const uint16_t at[10][3] = { { 8, 8, 10 }, { 60, 8, 10 }, { 8, 32, 10 }, { 60, 32, 10 },
		{ 206, 142, 9 }, { 306, 142, 9 }, { 206, 175, 12 }, { 306, 175, 12 },	/* Cancel */
		{ 8, 213, 14 }, { 310, 213, 14 } };

	for (uint32_t i = 0; i < 480u * 240u; i++)
		((volatile uint8_t *)0xAF010000u)[i] = ((volatile uint8_t *)0xAF064600u)[i] = 0;
	for (unsigned int i = 0; i < 10; i++)
		sim_px(at[i][0], at[i][1], at[i][2]);
}

static uint32_t sim_raw_sleeps;

static void sim_raw_sleep(void)
{
	static const char stock[] = "OLYMPUS DIGITAL CAMERA         ";

	sim_raw_sleeps++;
	if (sim_raw_sleeps == 1) {
		SIM_CHECK(SIM_C_RAWPROBE, sim_send_to(SIM_KEY_QUEUE, 0x02000007u, 12, true));
		SIM_CHECK(SIM_C_RAWPROBE, sim_send_to(SIM_KEY_QUEUE, 0x02030041u, 12, true));
		sim_look_build(0, sim_mat_unit);
		for (unsigned int i = 0; i < 32; i++)
			sim_exif_rec[0x568 + i] = (uint8_t)stock[i];
		sim_exif_rec[0x6EB8] = 2;
		fw_exif_serialize(sim_exif_rec, sim_data);
		SIM_CHECK(SIM_C_RAWPROBE, sim_send_to(SIM_KEY_QUEUE, 0x0201000Du, 12, true));
	}
	/* 1 s a sleep: past the quiet time and the save wait (the timer counts down) */
	SIM_TIMER -= 1000000u;
	if (sim_raw_sleeps >= 30)
		rp_stop = 1;
}

static void sim_rawprobe(void)
{
	sim_boot();
	sim_delete("FILMFX  LOG");
	sim_boot();
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	*(volatile uint32_t *)0x603F7AE8u = 0xAF010000u;
	*(volatile uint32_t *)0x603F7AECu = 0xAF064600u;
	*(volatile uint32_t *)0x9BE00038u = 0x2F010000u;
	sim_raw_dialog();
	rp_stop = 0;
	sim_raw_sleeps = 0;
	sim_any_sleep = true;
	sim_on_sleep = sim_raw_sleep;
	sim_queue_wrap = rawprobe_hookwrap_queue_send;
	sim_curve_wrap = rawprobe_hookwrap_img_curve_build;
	sim_exif_wrap = rawprobe_hookwrap_exif_serialize;
	sim_exif[3] = 0;
	rawprobe_main(OLY_LOAD_BASE, 0x1234);
	sim_any_sleep = false;
	sim_on_sleep = 0;
	/* the writer ran once, with the record's bytes as they were */
	SIM_CHECK(SIM_C_RAWPROBE, sim_exif[3] == 1 && sim_exif[0] == (uint32_t)sim_exif_rec &&
		  sim_exif[1] == 0x4D594C4Fu);
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG",
		  "hook queue_send 0, img_curve_build89 0, img_curve_build 0, exif 0"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "key 02000007 param"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "screen 2f010000, dialog f4,"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "key 02030041 param"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "still build, mode 0"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "exif: type 2,"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "text 'OLYMPUS DIGITAL CAMERA         .'"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "shot 1: screen 2f010000, dialog f 4"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "shot 1: done, 0 files failed"));
	SIM_CHECK(SIM_C_RAWPROBE, sim_find("SCRN01P0BIN") && sim_find("SCRN01P8BIN"));
	/* the buffer on screen, without a key */
	SIM_CHECK(SIM_C_RAWPROBE, sim_has("FILMFX  LOG", "screen 2f010000, dialog f\r"));
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_queue_send) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_exif_serialize) == 0);
	sim_delete("SCRN01P0BIN");
	sim_delete("SCRN01P1BIN");
	sim_delete("SCRN01P8BIN");
	/* a still whose EXIF is not yet written holds the log past the quiet time, up to the cap */
	sim_boot();
	sim_delete("FILMFX  LOG");
	sim_boot();
	*(volatile uint32_t *)0x603E60F0u = SIM_KEY_QUEUE;
	rp_stop = 0;
	sim_hold_sleeps = 0;
	sim_any_sleep = true;
	sim_on_sleep = sim_hold_sleep;
	sim_queue_wrap = rawprobe_hookwrap_queue_send;
	sim_curve_wrap = rawprobe_hookwrap_img_curve_build;
	rawprobe_main(OLY_LOAD_BASE, 0x1234);
	sim_any_sleep = false;
	sim_on_sleep = 0;
	SIM_CHECK(SIM_C_RAWPROBE, !sim_hold_early && sim_has("FILMFX  LOG", "still build"));
	sim_delete("SCRN01P0BIN");
	sim_delete("SCRN01P1BIN");
	sim_delete("SCRN01P8BIN");
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_queue_send) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_img_curve_build89) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_img_curve_build) == 0);
	SIM_CHECK(SIM_C_RAWPROBE, oly_hook_remove(&oly_hook_exif_serialize) == 0);
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	sim.runs++;
	SIM_CHECK(SIM_C_USB_BOOT, sim.runs == 1 && sim.puts == 1);
	SIM_CHECK(SIM_C_USB_BOOT, load_base == OLY_LOAD_BASE && image_size == 0x1234);
	SIM_MOUNTED = 1;
	sim_files();
	sim_log_and_cfg();
	sim_usb();
	sim_filmlook();
	sim_filmlook_menu();
	sim_filmlook_card();
	SIM_CHECK(SIM_C_FILM, sim_tonecurve() == 0);
	SIM_CHECK(SIM_C_FILM, sim_toning() == 0);
	int sim_osdflip(void); /* filmlook.c */
	SIM_CHECK(SIM_C_FLIP, sim_osdflip() == 0);
	sim_keyprobe();
	sim_screenprobe();
	sim_rawprobe();
	sim_panel();
	sim_pictures();
	sim_osdtask_checks();
	sim_start_failures();
	SIM_CHECK(SIM_C_DONE, mock_psw == SIM_PSW_IE);
	sim_exit_code = sim.fail[0] ? 1 + __builtin_ctz(sim.fail[0]) :
			sim.fail[1] ? 33 + __builtin_ctz(sim.fail[1]) : 0;
}
