/* SPDX-License-Identifier: MIT */
/* From the antenna to samples in memory: radio chip, analog converter, digital front end. See HARDWARE.md */
#include "front.h"
#include "radio.h"

#define A(o) REG(0xa0050000 + (o))		/* analog */
#define B(o) REG(0xa0010000 + (o))		/* baseband */
#define BLOCK_CLOCKS REG(0x800100b4)

static void set(volatile u32 *r, u32 m) { *r |= m; }
static void clr(volatile u32 *r, u32 m) { *r &= ~m; }
static int bad;
static void pause_us(void) { for (volatile u32 n = 0; n < 40; n++) ; }
static void rf(u32 reg, u32 val) { if (radio_write(reg, val)) bad++; }
static u32 rfr(u32 reg) { u32 v = 0; if (radio_read(reg, &v)) bad++; return v; }

enum { PLL_NORMAL = 0x114ffc90, PLL_MIXER = 0x094ffc90 };
/* PLL of the converter: 0x5a009c bit 6 falls (locked) */
static int analog_pll(u32 clock)
{
	u32 t;

	A(0x80) = 0x40;
	A(0x84) = 0x10cff020;
	A(0x94) = 0x00204300;
	A(0x40) = clock == PLL_MIXER ? A(0x40) | 0x1000 : A(0x40) & ~0x1000u;
	A(0x88) = 0x0164fff0;
	A(0x8c) = 0x06590000;
	A(0x90) = 0x3d0;
	A(0x4c) = 0;
	A(0x50) = 0x10;
	A(0x54) = 0x200;
	A(0x94) = 0x00200300;
	A(0x84) = clock;
	set(&A(0x94), 0x400);
	for (t = ticks(); !(A(0x9c) & 0x200);)
		if (ticks() - t > 330)
			return -30;
	set(&A(0x84), 0x2000000);
	wait_ticks(4);
	A(0x80) = 0x280;
	return 0;
}

static void baseband_reset(void)
{
	set(&B(0), 2);
	B(0x1b4) = 0x3800;
	B(0x80) = 0;
	set(&BLOCK_CLOCKS, 0xf);
	wait_ticks(1);
	BLOCK_CLOCKS = 0;
	REG(0xa0030094) = 0;
	set(&REG(0xa0030098), 0x100f);
	clr(&REG(0xa0030098), 0x100f);
	B(0) = 0x100;
	wait_ticks(2);
	REG(0x80010094) |= 0x800;
}

static void radio_registers(void)
{
	static const struct { u16 reg; u32 val; } r[] = {
		{ 0x14, 0 }, { 0x00, 0x0ffb6c }, { 0x04, 0x1a6190 }, { 0x08, 0x029a400f }, { 0x0c, 0x1be93744 }, { 0x50, 0x14604f8 },
		{ 0x3c, 0x461dcc }, { 0x78, 0x3e9008d8 }, { 0x7c, 0x0c340000 }, { 0x24, 0x100 },
	};
	u32 i, t;

	for (i = 0; i < sizeof(r) / sizeof(*r); i++)
		rf(r[i].reg, r[i].val);
	rfr(0x94);				/* state machine: 0x40 reset, 8 calibrate, bit 0 of 0x98 done */
	rf(0x94, 0x40);
	rfr(0x98);
	rf(0x94, 0);
	rfr(0x94);
	rf(0x94, 8);
	for (t = ticks(); !(rfr(0x98) & 1) && ticks() - t < 330;)
		;
	rf(0x94, 0);
	rf(0xa0, 0x10);				/* temperature */
	rf(0xa0, 0x30);
	rfr(0xa4);
	rf(0xa0, 0x10);
	rf(0xa0, 0);
}

static void converter_on(void)
{
	wait_ticks(67);
	A(0x04) = 0x00440220;
	A(0x08) = 0xc0;
	set(&B(4), 0x20);
	A(0) = 0x00020000;
	set(&B(4), 1);
	set(&A(0), 0x10);
	A(0) = 0x000200f0;
	B(0x28) = (B(0x28) & ~0x700000u) | 0x0d4000;
}

/* the middle voltage of the converter: raise it until the comparators for I and Q have fallen */
static u32 calibrate_middle(void)
{
	u32 v, t;

	A(0x20) = 0x1080;
	A(0x24) = 0x00802000;
	set(&A(0x24), 0x2000000);
	set(&A(0x24), 0x1000000);
	set(&B(0xc), 0x100);
	rf(0x40, 0x100401f0);
	rf(0x00, 0x0f7b6c);
	rf(0x00, 0x0f3b6c);
	rf(0x68, 0xa8);
	for (v = 0; v < 8; v++) {
		A(0x98) = v << 4;
		clr(&A(0x10), 0x10);
		wait_ticks(1);
		set(&A(0x10), 0x10);
		for (t = ticks(); ticks() - t < 2;)
			;
		if (!(A(0x14) & 0x210))
			break;
	}
	rf(0x00, 0x0fbb6c);
	rf(0x00, 0x0ffb6c);
	rf(0x68, 0x28);
	rf(0x40, 0x100400a0);
	clr(&B(0xc), 0x100);
	A(0x24) = 0x00802000;
	A(0x20) = 0x1c80;
	return v;
}

/*
 * The mixer turns strong signals next to GPS into a disturbance unless its halves are balanced (IP2). The radio chip makes a test signal, the converter measures what is left of it, and we look for the
 * two numbers with which that is least. See HARDWARE.md. An index counts from one end to the other, dac() is what the chip wants.
 */
static u32 dac(u32 index) { return index < 64 ? 127 - index : index - 64; }
static u32 mixer_error(u32 i, u32 q)
{
	u32 t = ticks(), a, b;

	A(0x40) = 0x18f0;
	pause_us();
	A(0x48) = 0x50000000 | dac(q) << 7 | dac(i);
	A(0x40) = 0x19f0;
	pause_us();
	while (!(A(0x70) & 0x100))
		if (ticks() - t > 330) {
			bad++;
			return ~0u;
		}
	a = (A(0x74) >> 5 & 0xfffff) >> 5;		/* the squares of 15 bits fit into 32 together */
	b = (A(0x78) >> 5 & 0xfffff) >> 5;
	return a * a + b * b;
}
/* the best index for I or Q between two, the other one stays */
static u32 mixer_best(u32 i, u32 q, int for_q, u32 middle, u32 range, u32 step, u32 *least)
{
	u32 from = middle < range ? 0 : middle - range, to = middle + range > 127 ? 127 : middle + range, best = middle;

	*least = ~0u;
	for (u32 n = from; n <= to; n += step) {
		u32 e = 0;
		for (u32 k = 0; k < (step == 1 ? 4 : 1); k++)		/* one alone scatters by some steps */
			e += (for_q ? mixer_error(i, n) : mixer_error(n, q)) / (step == 1 ? 4 : 1);
		if (e < *least) {
			*least = e;
			best = n;
		}
	}
	return best;
}
u32 front_gain(void) { return 31 - (B(0x014) >> 19 & 31); }
static int converter_again(u32 clock)
{
	int r;

	A(0x20) = 0x1080;
	wait_ticks(4);
	A(0) = 0x00020000;
	wait_ticks(1);
	r = analog_pll(clock);
	converter_on();
	return r;
}
static int mixer(struct front *f)
{
	u32 i = 64, q, from = ticks();
	int r;

	clr(&B(0), 1);
	r = converter_again(PLL_MIXER);
	calibrate_middle();
	A(0x20) = 0x1080;
	clr(&REG(0x80040018), 0x80000);			/* nothing from the antenna */
	rf(0x40, (rfr(0x40) & ~0x1f0u) | 0x17 << 4);
	rf(0x3c, 0x461dcc);
	rf(0x90, 0x10);
	rf(0x78, rfr(0x78) | 2);
	rf(0x7c, 0x08360000);
	for (u32 k = 0; k < 4; k++)
		f->mixer_fixed += mixer_error(48, 64) / 4;		/* what we used before we could measure it */
	q = mixer_best(i, 0, 1, 64, 64, 8, &f->mixer_error);
	i = mixer_best(0, q, 0, 64, 64, 8, &f->mixer_error);
	q = mixer_best(i, 0, 1, q, 16, 1, &f->mixer_error);
	i = mixer_best(0, q, 0, i, 16, 1, &f->mixer_error);
	f->mixer_i = i; f->mixer_q = q;
	rf(0x90, dac(q) << 13 | dac(i) << 6);
	rf(0x78, rfr(0x78) & ~2u);
	rf(0x7c, 0x04340000);
	set(&REG(0x80040018), 0x80000);
	if (!r)
		r = converter_again(PLL_NORMAL);
	f->middle = calibrate_middle();
	f->mixer_ticks = ticks() - from;
	return r;
}

static void baseband_on(void)
{
	set(&REG(0x80010050), 0x40000);
	wait_ticks(33);
	set(&B(0), 0x10);
	set(&B(0), 2);
	set(&B(0x44c), 4);
	B(0x130) = 0x0fde84cc; B(0x134) = 0x11;	/* local oscillators of the three systems */
	B(0x160) = 0x4f5884cc; B(0x164) = 0x11;
	set(&B(0), 4);
	B(0x13c) = 0x0c7384cc; B(0x140) = 0x11;
	B(0x178) = 0x4f5884cc; B(0x17c) = 0x11;
	set(&B(0), 8);
	B(0x148) = 0x0c7384cc; B(0x14c) = 0x11;
	B(0x190) = 0x4f5884cc; B(0x194) = 0x11;
	set(&B(0x1b4), 0x3805);
	set(&B(0x1b8), 0x42409);
	B(0x08c) = 3;
	B(0x1bc) = 0xc;
	set(&B(0x1c0), 0x400e);
	B(0x008) = 0x05141194;			/* gain control */
	B(0x00c) = 0x36;
	B(0x010) = 0x10;
	set(&B(0), 1);
	wait_ticks(400);
	set(&B(0x28), 0x20000000);
	set(&B(0x28), 0x0ff20000);
	B(0x01c) = 0;
	set(&REG(0x80010050), 0x408);
	set(&B(0), 0x10000);
	/* eight filters against interference lie in the way of the signal: all off */
	set(&REG(0x80010050), 0xa00);
	B(0x1fc) = 0x30;
	set(&B(0x44c), 2);
	B(0x1fc) = 0x34;
	B(0x1fc) = 0x38;
	wait_ticks(1);
	for (u32 i = 0; i < 8; i++) {
		B(0x90 + 0x14 * i) = 0;
		B(0x94 + 0x14 * i) = 0;
		B(0x98 + 0x14 * i) = 0;
	}
	B(0x050) = 0x115584cd;
	B(0x054) = 5;
	B(0x038) = 0xc00;
	B(0x1fc) = 0x10;
}

int front_start(struct front *f)
{
	int r = radio_power();

	bad = 0;
	if (r)
		return r;
	set(&REG(0x80040018), 0x80000);		/* power of the receive path: without it only noise of the converter */
	f->version = rfr(0x48);
	r = analog_pll(PLL_NORMAL);
	if (r)
		return r;
	baseband_reset();
	radio_registers();
	converter_on();
	f->middle = calibrate_middle();
	r = mixer(f);
	if (r)
		return r;
#ifndef NOBIT1
	set(&REG(0x80040018), 2);
#endif
	baseband_on();
	f->bad = bad;
	return 0;
}

#define RING_KB 0xcf				/* 50 ms: GPS alone has the memory for itself */
#define RING_AT 0x2a000				/* up to 0x5dc00 */
#define SAMPLES (0xc0000000u + RING_AT)

/* the counter with 16.369 MHz which the start times are compared with. It runs from the start of the clocks: a time that is over never comes again */
static u32 sample_clock(void)
{
	enum { CHANNEL = 5 };

	REG(0xa003000c) = (REG(0xa003000c) & ~(0xfu << 4 * CHANNEL)) | 8u << 4 * CHANNEL;
	REG(0xa0030014) = 1 << CHANNEL;
	REG(0xa0030024) &= ~(1u << CHANNEL);
	REG(0xa0030000) = 1 << CHANNEL;
	while (REG(0xa0030004) & 1 << CHANNEL)
		;
	return REG(0xa003002c + 4 * CHANNEL);
}
/* samples of system s (0: GPS) into a ring in the sample memory */
void samples_on(u32 s)
{
	BLOCK_CLOCKS |= 1;
	wait_ticks(1);
	BLOCK_CLOCKS = 0;
	set(&B(0x80), 1u << s);
	set(&B(0x80), 1 << 6);			/* rate for system 0: 1 = 8 samples per chip, 3 = 2 */
	wait_ticks(33);
	B(0x130 + 0xc * s) = (B(0x138 + 0xc * s) & 0xfffff) << 12 | 0x4cc;		/* 0x4cc: 8 samples per chip, 0x2b8: 2 */
	B(0x134 + 0xc * s) = 0x11;
	B(0x1cc + 4 * s) = RING_KB << 16;
	B(0x1cc + 4 * s) |= RING_AT / 8;
	B(0x1cc + 4 * s) |= 0x2000000;
	/* start and stop time in periods of 16.369 MHz */
	B(0x158) = (sample_clock() + 0x4000) & ~0xffu;
	B(0x15c) = 0xffffff00;
}
u32 samples_start;				/* the rings began then, sample clock: blocks begin a multiple of 2048 ticks later */
void samples_all(void)
{
	static const u32 ring[3] = { 80 << 16 | (RINGS_AT + 0x1e000) / 8, 80 << 16 | (RINGS_AT + 0xa000) / 8, 40 << 16 | RINGS_AT / 8 };	/* KB, start */
	u32 start;

	set(&BLOCK_CLOCKS, 1);
	wait_ticks(1);
	BLOCK_CLOCKS = 0;
	B(0x080) = 1;
	B(0x154) = 0;
	B(0x080) = 0x41;
	wait_ticks(33);
	B(0x154) = 0;
	B(0x130) = (B(0x138) & 0xfffff) << 12 | 0x4cc;
	B(0x134) = 0x11;
	B(0x080) = 0x1441;			/* bits 6-9: rate of GPS, 10-13: of GLONASS, 14-17: of BeiDou */
	B(0x16c) = 0;
	B(0x080) = 0x1d441;
	wait_ticks(8);
	set(&B(0), 0x4000);
	B(0x184) = 0;
	samples_start = start = (sample_clock() + 0x4000) & ~0xffu;	/* 1 ms: all three together */
	for (u32 s = 0; s < 3; s++) {
		B(0x1cc + 4 * s) = ring[s] & 0xffff0000;
		B(0x1cc + 4 * s) = ring[s];
		B(0x1cc + 4 * s) = ring[s] | 0x2000000;
		B(0x158 + 0x18 * s) = start;
	}
}
u32 samples_block(u32 s) { return B(0x1ec + 4 * s) >> 20 & 0xff; }
u32 samples_raw(u32 s) { return B(0x1ec + 4 * s); }
/* from the ring of a program that has all three */
void samples_copy_from(u32 ring_at, u32 block, u32 to)
{
	const u32 *p = (const u32 *)(0xc0000000u + ring_at + 1024 * block);
	u32 *d = (u32 *)to;
	u32 n = 32;

	/* eight words at a time */
	__asm__ volatile("1: ldmia %0!, {r4-r7}\n stmia %1!, {r4-r7}\n ldmia %0!, {r4-r7}\n stmia %1!, {r4-r7}\n subs %2, #1\n bne 1b" : "+l"(p), "+l"(d), "+l"(n) : : "r4", "r5", "r6", "r7", "memory", "cc");
}
void samples_copy(u32 block, u32 to)
{
	const volatile u32 *p = (const u32 *)(SAMPLES + 1024 * block);
	volatile u32 *d = (u32 *)to;

	for (u32 i = 0; i < 256; i++)
		d[i] = p[i];
}
u32 samples_ring(void) { return RING_KB; }
