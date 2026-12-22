/*
 * The log of log.h: a ring of records, filled with interrupts masked, and a flush that formats them
 * into C:\FILMFX.LOG. A full file (file.c, OLY_FILE_MAX) is started over.
 */
#include <stdbool.h>
#include <oly.h>
#include "log.h"

#define FLOG_FLUSH_MS 2000u
#define FLOG_STACK 0x1000u
#ifdef OLY_BOOT_CAUSE	/* a camera without a power-on factor global (oly_target.h) */
#define FLOG_POWERON OLY_BOOT_CAUSE()
#else
#define FLOG_POWERON (*(volatile uint32_t *)FW_POWERON_FACTOR)
#endif	/* why the camera switched on */
#define FLOG_BUILD_ID (*(const uint32_t *)(OLY_LOAD_BASE + 0x10u))	/* FILMFX.BIN header sum */

struct flog_rec {
	uint32_t ms;
	const char *fmt;
	uint32_t arg[4];
};

static struct {
	bool on;
	bool busy;		/* a flush is running */
	uint32_t head, tail;	/* records written and flushed, free running */
	uint32_t dropped;
	bool (*gate)(void);	/* or 0: always */
	uint32_t timer, us, ms;	/* time since the start */
	struct flog_rec rec[OLY_LOG_RECORDS];
	char line[OLY_LOG_LINE];
} flog;

static uint8_t flog_stack[FLOG_STACK] __attribute__((aligned(8)));

/* Milliseconds since the start, interrupts masked. Needs a call at least every timer wrap
   (1073 s): the flusher task makes one every flush. */
static uint32_t flog_now(void)
{
	uint32_t t = OLY_TIMER_NOW();

	flog.us += OLY_TIMER_ELAPSED(flog.timer, t);
	flog.timer = t;
	flog.ms += flog.us / 1000u;
	flog.us %= 1000u;
	return flog.ms;
}

void oly_log_rec(const char *fmt, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)
{
	uint32_t psw = oly_irq_save();

	if (flog.on) {
		if (flog.head - flog.tail < OLY_LOG_RECORDS)
			flog.rec[flog.head++ % OLY_LOG_RECORDS] =
				(struct flog_rec){ flog_now(), fmt, { a0, a1, a2, a3 } };
		else
			flog.dropped++;
	}
	oly_irq_restore(psw);
}

/* Writes flog.line, which fw_sprintf left ending at n or later, with CR LF: false if the file is
   full. */
static bool flog_put_line(void *fp, unsigned int n)
{
	while (flog.line[n])
		n++;
	flog.line[n++] = '\r';
	flog.line[n++] = '\n';
	return oly_fwrite(flog.line, 1, n, fp) == (int)n;
}

/* Writes the records up to end, and the count of dropped ones: false if the file is full. */
static bool flog_put(void *fp, uint32_t end, uint32_t dropped)
{
	for (uint32_t i = flog.tail; i != end; i++) {
		const struct flog_rec *r = &flog.rec[i % OLY_LOG_RECORDS];
		unsigned int n;

		fw_sprintf(flog.line, "[%5u.%03u] ", r->ms / 1000u, r->ms % 1000u);
		for (n = 0; flog.line[n]; n++)
			;
		fw_sprintf(flog.line + n, r->fmt, r->arg[0], r->arg[1], r->arg[2], r->arg[3]);
		if (!flog_put_line(fp, n))
			return false;
	}
	if (!dropped)
		return true;
	fw_sprintf(flog.line, "[dropped %u lines]", dropped);
	return flog_put_line(fp, 0);
}

static void flog_write(void)
{
	uint32_t end = flog.head, dropped = flog.dropped;
	void *fp;

	if ((end == flog.tail && !dropped) || !oly_card_io_allowed() || (flog.gate && !flog.gate()))
		return;
	fp = oly_fopen(OLY_LOG_FILE, "a");
	if (fp && !flog_put(fp, end, dropped)) {
		oly_fclose(fp);
		fp = oly_fopen(OLY_LOG_FILE, "w");
		if (fp)
			flog_put(fp, end, dropped);
	}
	if (fp && !oly_fclose(fp)) {	/* else the records stay for the next flush */
		uint32_t psw = oly_irq_save();

		flog.tail = end;
		flog.dropped -= dropped;
		oly_irq_restore(psw);
	}
}

void oly_log_flush(void)
{
	uint32_t psw = oly_irq_save();
	bool mine = flog.on && !flog.busy;

	if (mine) {
		flog.busy = true;
		flog_now();
	}
	oly_irq_restore(psw);
	if (!mine)
		return;
	flog_write();
	flog.busy = false;
}

void oly_log_gate(bool (*ok)(void))
{
	flog.gate = ok;
}

OLY_TASK(flog_flusher);
void flog_flusher(void)
{
	for (;;) {
		fw_OlyTaskSleep(FLOG_FLUSH_MS);
		oly_log_flush();
	}
}

int oly_log_start(void)
{
	int id;

	flog.timer = OLY_TIMER_NOW();
	flog.on = true;
	oly_log("===== olyfw log boot: build %08x, boot cause %02x", FLOG_BUILD_ID, FLOG_POWERON);
	oly_log_flush();
	id = oly_task_start("FYKLOG", flog_flusher_task, OLY_LIB_TASK_PRIO, FLOG_STACK,
			      flog_stack);
	return id < 0 ? -1 : 0;
}
