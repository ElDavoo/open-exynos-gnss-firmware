/* SPDX-License-Identifier: MIT */
/* Crystal, clocks, and the one-wire bus (SPEEDY) to the radio chip S925 */
#include "radio.h"

#define TIMER REG(0x80040008)
#define CRYSTAL REG(0x80040048)		/* 3: request the 26 MHz crystal, 0: release it */
#define REQUEST REG(0x8004002c)		/* to the power logic shared with the modem; 0x10 clears itself when done */
#define EVENTS REG(0x80040038)		/* 0x80: answer to a request, 0x40: crystal; write to clear */
#define CLOCK_EN REG(0x80010050)
#define CLOCK_SEL REG(0x80010038)
#define BB_CLOCK REG(0xa0030098)
#define SPEEDY_CTRL REG(0xa0020000)
#define SPEEDY_STAT REG(0xa0020004)	/* bit 0 done, bits 1-4 errors, bit 5 written; write to clear */
#define SPEEDY_DATA REG(0xa0020010)
#define SPEEDY_CMD REG(0xa0020014)
#define SPEEDY_TIME REG(0xa0020020)
#define BIT_TIME 35			/* 183 MHz / 5.2 MHz */

u32 ticks(void)
{
	u32 a;

	do
		a = TIMER;
	while (a != TIMER);
	return a;
}
void wait_ticks(u32 n)
{
	u32 t = ticks();

	while (ticks() - t <= n)
		;
}

void crystal_on(void)
{
	CLOCK_EN = 0xf0000000;
	REG(0x80010060) = 2;
	REG(0x8001004c) = 0;
	CRYSTAL = 3;
	wait_ticks(983);			/* 30 ms */
}
void clocks_on(void)
{
	CLOCK_SEL |= 1;
	CLOCK_EN |= 0x050361b7;
	BB_CLOCK |= 0x500;
}

void speedy_open(void)
{
	REG(0xa002000c) = 0;
	SPEEDY_CTRL = 0x500000;
	SPEEDY_TIME = (SPEEDY_TIME & 0x3fffff) | (BIT_TIME + 0x30) << 22;
	SPEEDY_TIME = (SPEEDY_TIME & 0xffc00fff) | BIT_TIME << 12;
	SPEEDY_CTRL |= 0x800000;		/* wake the radio chip */
	wait_ticks(4);
	SPEEDY_CTRL = 0;
}

static int transfer(u32 cmd)
{
	u32 s, t = ticks();

	SPEEDY_STAT = 0x3f;
	SPEEDY_CMD = cmd | 0x10000;
	while (!(s = SPEEDY_STAT & 0x1f))
		if (ticks() - t > 30)
			return -1;
	SPEEDY_STAT = s;
	return s == 1 ? 0 : (int)s;
}
int radio_read(u32 reg, u32 *val)
{
	int r = transfer((reg & 0x1ff) << 7);

	*val = SPEEDY_DATA;
	return r;
}
int radio_write(u32 reg, u32 val)
{
	SPEEDY_DATA = val;
	return transfer((reg & 0x1ff) << 7 | 0x20000);
}

/* After a change of the clocks the shared memory is out of reach until the main processor has been woken */
int host_wake(void)
{
	u32 t;

	REQUEST |= 1;
	wait_ticks(128);
	REQUEST &= ~1u;
	REG(MBOX + 0x20) = 8;
	MBOX_RING = 0x80000000;
	for (t = ticks(); !(REG(MBOX + 0x2c) & 8);)
		if (ticks() - t > 3277)
			return -20;
	REG(MBOX + 0x20) = 8;
	return 0;
}
/* The opposite: gives the shared memory back, so that it may sleep. Not reachable again before host_wake() */
void host_release(void)
{
	u32 t;

	REQUEST |= 4;
	for (t = ticks(); !(EVENTS & 0x40) && ticks() - t < 330;)
		;
	EVENTS = 0x40;
}

int host_access(int open)
{
	static u32 state, since;		/* 0 closed, 1 asked, 2 open, 3 request withdrawn, 4 giving back */
	u32 t = ticks();

	if (open) {
		if (state == 0) {
			REQUEST |= 1;
			REG(MBOX + 0x20) = 8;
			MBOX_RING = 0x80000000;
			since = t;
			state = 1;
		}
		if (state == 1 && t - since > 130 && (REG(MBOX + 0x2c) & 8 || t - since > 1000)) {
			REG(MBOX + 0x20) = 8;
			state = 2;
		}
		return state == 2;
	}
	if (state == 2) {
		REQUEST &= ~1u;
		since = t;
		state = 3;
	}
	if (state == 3 && t - since > 28) {
		REQUEST |= 4;
		since = t;
		state = 4;
	}
	if (state == 4 && (EVENTS & 0x40 || t - since > 330)) {
		EVENTS = 0x40;
		state = 0;
	}
	return state == 0;
}

/* The radio chip belongs to the modem too: its power is requested, not switched. As recorded from the vendor's firmware */
int radio_power(void)
{
	CLOCK_EN = 0xf0000000;
	REG(0x80010060) = 2;
	/* the power logic shared with the modem, as the vendor's firmware sets it up (partly with functions of the boot ROM) */
	REG(0x80040018) &= ~0xd800u;
	EVENTS = 0x30;
	wait_ticks(2);
	REG(0x80040024) = 0x300000;
	REG(0x80040028) &= 0xffff0000;		/* 0x3ff after a reset */
	REG(0x8001004c) = 0;
	REG(0x80040018) |= 0x20000;		/* the time begins at 0 */
	REG(0x80040018) &= ~0x20000u;
	wait_ticks(3);
	REQUEST |= 1;
	EVENTS = 0xc0;
	/* without this bit the modem turns the crystal off when it goes to sleep */
	REG(0x80040018) |= 0x40000;
	CRYSTAL = 3;
	wait_ticks(165);
	speedy_open();
	/*
	 * The radio chip belongs to the modem as well. The vendor's firmware asks for
	 * it here (REQUEST 0x40, 8, interrupt 0x1a, 0x10) and resets its GPS part
	 * (register 0xb4). Done from here, with the very same accesses, that hangs the
	 * modem at every third or fourth start: its watchdog restarts it 13.5 s later,
	 * and with it the crystal goes off. Nothing of it is needed: every register is
	 * written anyway, and without the request there was no hang in 24 starts.
	 */
	REQUEST &= ~1u;
	CLOCK_SEL |= 1;
	CLOCK_EN |= 0x050361b7;
	wait_ticks(25);
	REQUEST |= 4;
	wait_ticks(7);
	EVENTS = 0x40;
	wait_ticks(951);
	BB_CLOCK |= 0x500;
	speedy_open();
	return 0;
}

/* The end: the GPS part of the chip and the crystal are not needed any more. The crystal has to go off right after 0xb4 */
void radio_off(void)
{
	SPEEDY_CTRL = 0x500000;
	radio_write(0xb4, 1);
	CRYSTAL = 0;
	CLOCK_EN = 0xf0000000;
	CLOCK_SEL = 0;
	REG(0x80040018) &= ~0x80002u;		/* power of the receive path */
	REQUEST = 0;
}
