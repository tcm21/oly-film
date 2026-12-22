/* plugin/memcheck in the GDB simulator, run by tests/test_memcheck.py with the XZ-1's memory layout, on a stack where
   the loader's is. The mocked OlyTaskSleep lets time pass, changes a word when the scenario says so and ends the run;
   each card write is printed with the check it came at and its text. Exit status 0, or a check's number. */
#include <stdbool.h>
#include <oly.h>

#include "memcheck.h"
#include "scenario.h"	/* SC_CHECKS, SC_AT, SC_ADDRESS (0 = none), SC_MS, SC_MOUNTED, SC_FAILS */

#define TIMER (*(volatile uint32_t *)FW_TIMER_NOW)
#define SIZE 0x400u	/* of the image, as the header says: code only */

extern char oly_bss_end[];
void sim_write(const void *buf, unsigned int len);
static uint32_t sleeps, saves;

static __attribute__((noreturn)) void leave(int n)
{
	__asm__ volatile("mov %0,d1\n\tmov 1,d0\n\tsyscall" : : "d"(n) : "d0", "d1");
	for (;;)
		;
}

void mock_sleep(void)
{
	uint32_t check = sleeps / MC_SLICES + 1;	/* the one being read */

	TIMER -= SC_MS * 1000u / MC_SLICES;
	if (SC_ADDRESS && check == SC_AT && sleeps % MC_SLICES == 0)
		*(volatile uint32_t *)OLY_UNCACHED(SC_ADDRESS) = 0xDEADBEEF;
	if (sleeps++ == SC_CHECKS * MC_SLICES)
		leave(0);
}

static void say(const char *s)
{
	unsigned int n = 0;

	while (s[n])
		n++;
	sim_write(s, n);
}

unsigned int mock_save(const uint32_t *req)
{
	uint32_t n = mc_st.checks;
	char at[] = "@000 ";

	for (int i = 3; i; i--, n /= 10)
		at[i] = '0' + n % 10;
	if (req[1] || req[2] != 0xFFFFFFFFu || req[3] || req[6])
		leave(10);
	if (req[5] != (uint32_t)OLY_UNCACHED(mc_text) || req[5] & 63 || req[7] > MC_TEXT || req[7] < 50)
		leave(11);
	for (unsigned int i = 8; i < 32; i++)
		((uint32_t *)req)[i] = 0xFFFFFFFF;	/* the firmware uses the rest itself */
	say(at);
	sim_write((const char *)req[4], 11);
	say("\n");
	sim_write((const char *)req[5], req[7]);
	return saves++ < SC_FAILS ? 0xE0C : 0;
}

void harness_main(void)
{
	uint32_t sum = 0;

	for (uint32_t at = 0x1C; at < SIZE; at += 4)
		sum += *(volatile uint32_t *)(OLY_LOAD_BASE + at);
	*(volatile uint32_t *)(OLY_LOAD_BASE + 0x10) = sum;
	*(volatile uint16_t *)FW_FAT_MOUNTED = SC_MOUNTED;
	TIMER = 1000;	/* it wraps in the run */
	plugin_main(OLY_LOAD_BASE, SIZE);
	leave(12);
}
