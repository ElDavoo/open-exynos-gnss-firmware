/* SPDX-License-Identifier: MIT */
#include "corr.h"
#include "num.h"
#include "sig.h"

#define ENGINE(o) REG(0xa0000800 + (o))
#define TABLE 0x4000u
#define HEADER 0x4200u				/* of all wide searches together: 0x68 bytes, then 9 x 2 KB of sums */
#define U(a) ((a) >> 3)				/* addresses inside the records count 8 bytes */
#define PAIR(hi, lo) (U(hi) << 16 | U(lo))

void corr_init(void)
{
	u32 i;

	REG(0xa003009c) = 0x17ffe002;		/* 0x10000000 after a reset; the vendor's firmware does it, too */
	ENGINE(0) &= ~3u;
	for (i = 0; i < 0x2c000; i += 4)
		W(i) = 0;
	for (i = 0; i < RECORDS; i++)
		W(REC(i)) = U(REC(i + 1 < RECORDS ? i + 1 : 0));
	/* the engine goes round in these sums for ever, never touch them again */
	W(HEADER + 0x34) = PAIR(HEADER + 0x68, HEADER + 0x68);
	W(HEADER + 0x3c) = U(HEADER + 0x68);
	W(HEADER + 0x40) = 0x8100;			/* 9 buffers of 256 units */
	W(HEADER + 0x44) = 0x900;
	REG(0xa000004c) |= 0x10400;
	REG(0xa000004c) &= ~0x400u;
	ENGINE(0xc0) = 0xf3f52d77;
	ENGINE(0x50) |= 1;
	ENGINE(4) = 0;
	ENGINE(8) = 0;
	ENGINE(0) &= ~0x200u;
	ENGINE(0) |= 0x400;
	ENGINE(0) |= 1;
	ENGINE(0) |= 2;
}

/* what all records have in common: the signal. len: number of positions - 1 */
static u32 record(u32 rec, u32 num, u32 flags, u32 len)
{
	u32 r = REC(rec), sys = sig_sys(num), w28, w2c;

	for (u32 i = 4; i < 0x100; i += 4)
		W(r + i) = 0;
	sig_code(num, &w28, &w2c);
	W(r) = (W(r) & 0x7fff) | flags | (sys == GPS ? 0x00100000 : sys == GLO ? 0xc0528000 | (num - 70) << 26 : 0x00370000);
	W(r + 0x28) = w28 | len << 16;
	W(r + 0x2c) = w2c;
	if (sys == GLO)
		W(r + 0x60) = 0x88442211;
	return r;
}
static void go(u32 r, s32 f, u32 start)
{
	W(r + 0x10) = 0xd0408200;
	W(r + 0x14) = 0x30003;
	W(r + 0xd8) |= U(TABLE);
	W(r + 0x40) = (u32)f;
	W(r + 0x38) = start;
	__asm__ volatile("dmb");
	W(r + 0x14) |= 0x30003;			/* to the engine */
	W(r + 0x10) |= 0x20001;
}

void corr_track(u32 rec, u32 num, s32 f, u32 start, u32 buf)
{
	u32 r, sys = sig_sys(num), sums = buf + 0x68, hist = sums + TRACK_BYTES * TRACK_ENTRIES, ener = hist + 0x18;

	for (u32 i = 0; i < TRACK_BUF; i += 4)
		W(buf + i) = 0;
	W(buf + 0x34) = PAIR(sums, sums);
	W(buf + 0x3c) = U(sums);
	W(buf + 0x40) = (TRACK_ENTRIES - 1) << 12 | TRACK_BYTES / 8;
	W(buf + 0x44) = TRACK_ENTRIES * TRACK_BYTES / 8;
	r = record(rec, num, 1 << 24, 9);
	W(r + 0x04) = sys == BDS ? 0xc248880c : 0xc248800f;
	W(r + 0x08) = PAIR(buf, sums);
	W(r + 0x0c) = PAIR(buf, buf);
	W(r + 0x20) = 6;
	W(r + 0x30) = 0x0300e427;		/* bits 24 and 25: with other values the 4 places of a CHIP change their order */
#ifndef TEST34
#define TEST34 0x70			/* the smallest scale: the sums have 8 bits, and noise is 21 steps then. Signals of 42.6 dB-Hz reach the end; with 0x40, the vendor's value, 40.1 */
#endif
	W(r + 0x34) = (sys == GPS ? 0 : sys == GLO ? 0x08000000 : 0x0a000000) | TEST34;
	W(r + 0x80) = PAIR(hist, ener);
	/* The second stage, energies of 20 ms, is not used here: as little work as possible. (With 0x145, BeiDou's value in the vendor's firmware,
	 * it makes 320 point transforms at all 40 places, and the engine falls behind with ten channels) */
	W(r + 0x88) = 0x141;
	W(r + 0x8c) = 20 << 16 | 20 * TRACK_BYTES / 8;
	W(r + 0x98) = 0x02000080;
	W(r + 0x9c) = 0x00000034;
	W(r + 0xa4) = 0x35;
	W(r + 0xc0) = PAIR(buf, buf);
	W(r + 0xc4) = U(ener);
	W(r + 0xc8) = 0x2200;
	W(r + 0xd8) = 0x1c << 16;
	W(r + 0xdc) = sys == GLO ? 0x4d90781e : 0x4db0781e;
	W(r + 0xe0) = 0x00064402;
	W(r + 0xe8) = 0x78;
	W(r + 0xec) = 0x10000;
	go(r, f, start);
}
u32 track_next(u32 buf)
{
	return ((W(buf + 0x3c) & 0xffff) - U(buf + 0x68)) / (TRACK_BYTES / 8);
}

/* 20 ms are added up in phase, so the start has to be the beginning of a data bit. The settings of the vendor's firmware for each system */
static const struct { u32 w30, w34; u8 ms, sums, freqs, log; u32 we0; } narrow[3] = {
	{ 0x2203001f, 0x40, 4, 5, 19, 4, 0x84506 },
	{ 0x2204001f, 0x08000040, 5, 4, 19, 4, 0x84506 },
	{ 0x2200001f, 0x0a000040, 1, 20, 21, 5, 0x8440e },
};
void corr_narrow(u32 rec, u32 num, s32 f, u32 start, u32 bits, u32 buf)
{
	u32 r, sys = sig_sys(num), sums = buf + 0x68, n = narrow[sys].sums, ener = sums + 64 * n, peaks = ener + 32 * narrow[sys].freqs;

	for (u32 i = 0; i < NARROW_BUF; i += 4)
		W(buf + i) = 0;
	W(buf + 0x34) = PAIR(sums, sums);
	W(buf + 0x3c) = U(sums);
	W(buf + 0x40) = (n - 1) << 12 | 8;
	W(buf + 0x44) = n * 8;
	r = record(rec, num, 0, 7);
	W(r + 0x04) = 0x0c88800f;
	W(r + 0x08) = PAIR(buf, sums);
	W(r + 0x0c) = PAIR(peaks, ener);
	W(r + 0x20) = 6;
	W(r + 0x30) = narrow[sys].w30;
	W(r + 0x34) = narrow[sys].w34;
	W(r + 0x80) = PAIR(buf, buf);
	W(r + 0x88) = n << 4 | narrow[sys].log;
	W(r + 0x8c) = n << 16 | n * 8;
	W(r + 0x98) = 0x10040;
	W(r + 0x9c) = bits << 22 | (u32)(narrow[sys].freqs - 1) << 16;
	W(r + 0xc0) = PAIR(peaks, ener);
	W(r + 0xc4) = U(buf);
	W(r + 0xdc) = 0x03000000;
	W(r + 0xe0) = narrow[sys].we0;
	go(r, f, start);
}
/*
 * The table: one byte of energy for each place and frequency. Rows are 8 CHIPs with the first of their 4 places, 8 with the second and so on; the
 * columns are the frequencies in the order of the engine's Fourier transform. The scale is different for each search
 */
void narrow_best(u32 num, u32 buf, struct peak *b)
{
	/* steps of 1/160 ms (6.25 Hz), BeiDou 1/320 ms */
	static const s8 order19[19] = { 0, -8, 8, 9, -7, 1, -1, 7, -9, -6, 2, -2, 6, -5, 3, -3, 5, -4, 4 };
	static const s8 order21[21] = { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, -10, 6, -6, 10, -9, 7, -7, 9, -8, 8 };
	u32 sys = sig_sys(num), n = narrow[sys].freqs, sum = 0, sq = 0, top = 0, where = 0, mean, sigma;
	volatile u8 *p = (volatile u8 *)(SMEM + buf + 0x68 + 64 * narrow[sys].sums);

	for (u32 i = 0; i < 32 * n; i++) {
		u32 v = p[i];

		sum += v;
		sq += v * v;
		if (v > top) {
			top = v;
			where = i;
		}
	}
	/* without the peak: what is more than 2 sigma above the mean does not count */
	mean = sum / (32 * n);
	sigma = isqrt((sq / (32 * n) - mean * mean) * 256);		/* 1/16 */
	for (u32 pass = 0; pass < 3; pass++) {
		u32 limit = mean + sigma / 8 + 1, cells = 0;

		sum = sq = 0;
		for (u32 i = 0; i < 32 * n; i++) {
			u32 v = p[i];

			if (v <= limit) {
				sum += v;
				sq += v * v;
				cells++;
			}
		}
		if (!cells)
			break;
		mean = sum * 16 / cells;				/* 1/16 */
		sigma = isqrt(sq * 16 / cells * 16 - mean * mean);
		mean /= 16;
	}
	b->z = (top - mean) * 256 / (sigma + sigma / 8 + 1);		/* the cut makes sigma 12 % smaller */
	b->place = where / n % 8 * 4 + where / n / 8;
	b->df = (n == 19 ? order19[where % n] * 2 : order21[where % n]) * 6560;	/* 3.125 Hz */
}

void corr_wide(u32 rec, u32 num, s32 f, u32 start, u32 sums, u32 buf)
{
	u32 r, peaks = buf + 0x1400;

	for (u32 i = 0; i < WIDE_BUF; i += 4)
		W(buf + i) = 0;
	r = record(rec, num, 0, 0x1ff);
	W(r + 0x04) = 0x04888009;
	W(r + 0x08) = PAIR(buf, HEADER + 0x68);
	W(r + 0x0c) = PAIR(peaks, buf);
	W(r + 0x20) = 0x01200006;
	W(r + 0x30) = 0x110003ff;
	W(r + 0x34) = 0x30;
	W(r + 0x80) = PAIR(buf, buf);
	W(r + 0x88) = 0x71;			/* 7 ms at a time */
	W(r + 0x8c) = 0x70700;
	W(r + 0x98) = 0x10030;
	W(r + 0x9c) = sums << 22 | 0x40000;
	W(r + 0xc0) = PAIR(peaks, buf);
	W(r + 0xc4) = U(buf);
	W(r + 0xdc) = 0x03000000;
	W(r + 0xe0) = 0x000b4502;
	go(r, f, start);
}
/* Take a record back from the engine */
void corr_stop(u32 rec)
{
	u32 r = REC(rec), n;

	W(r + 0x10) &= ~0x20001u;
	for (n = 0; W(r + 0x14) & 0x40004 && n < 20000; n++)	/* it finishes the sum it is working on */
		;
}
int corr_done(u32 rec)
{
	u32 d = W(REC(rec) + 0x10) ^ W(REC(rec) + 0x14);

	return d & 0x80000 ? 1 : d & 0x40 ? -1 : 0;
}
u32 corr_best(u32 buf, struct hit *h)
{
	static const signed char step[5] = { 0, -2, 2, -1, 1 };
	u32 low = W(buf + 0x1400) & 0xffff, v = W(buf + 0x141c), place = v >> 16, pos = place / 5;

	h->df = 143 * step[place - 5 * pos];
	h->energy = v & 0xffff;
	/* the upper 512 positions are at whole CHIPs, the lower ones half a CHIP before */
	h->half = pos >= 512 ? 2 * (pos - 512) : 2 * pos - 1;
	/* positions 1014 and 1015 are high at times for every satellite: not a signal */
	return low && !(pos > 1011 && pos < 1018) ? 100 * h->energy / low : 0;
}
