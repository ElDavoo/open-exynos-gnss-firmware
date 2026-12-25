/* SPDX-License-Identifier: MIT */
/*
 * For research: runs one channel after the other with different settings on noise and hands all its sums out at 0x50100000:
 * word 0 number of records; records of 24 words from +0x10: setting | entry << 8, time, 40 pairs (I, Q), the 8 bytes behind them.
 * sdr/scan.py evaluates them
 */
#include "front.h"
#include "radio.h"
#include "corr.h"
#define RAWMEM ((volatile u32 *)0x00210000)
#define RW 24
#define ROOM 1600
static const struct { u8 num; struct { u16 at; u32 v; } c[3]; } set[] = {
	{ 5, { { 0x30, 0x0300e427 }, { 0x20, 0x00000004 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x20, 0x00000005 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x20, 0x00000007 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x20, 0x00000000 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xe0, 0x00063402 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xe0, 0x00065402 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xe0, 0x00064502 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xe0, 0x00064302 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xa4, 0x00000000 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xdc, 0x4db0780e } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0xdc, 0x4db0701e } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x88, 0x00000155 } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x8c, 0x000a006e } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x04, 0xc248800e } } },
	{ 5, { { 0x30, 0x0300e427 }, { 0x04, 0xc048800f } } },
};
#define SETS (sizeof(set) / sizeof(set[0]))
static u32 raw_n, raw_sent;
static void flush(void)
{
	for (u32 k = 0; k < raw_n && raw_sent < 10900; k++, raw_sent++)
		for (u32 i = 0; i < RW; i++)
			REG(0x50100010 + 4 * RW * raw_sent + 4 * i) = RAWMEM[RW * k + i];
	raw_n = 0;
	REG(0x50100000) = raw_sent;
}
int main(void)
{
	struct front f;
	u32 buf = 0x10000;
	int r, w;

	memset(&f, 0, sizeof(f));
	r = front_start(&f);
	samples_all();
	w = host_wake();
	say("scan: front end %d, main processor %d", r, w);
	corr_init();
	for (u32 s = 0; s < SETS; s++) {
		u32 rec = 1 + s % 2, rd = 0, n = 0, t0;

		buf = 0x10000 + 0x1000 * (s % 2);
		corr_track(rec, set[s].num, 202035000, (NOW32 << 12) + 5 * MS, buf);
		W(REC(rec) + 0x10) &= ~0x20001u;	/* not yet */
		for (u32 k = 0; k < 3; k++)
			if (set[s].c[k].at)
				W(REC(rec) + set[s].c[k].at) = set[s].c[k].v;
		W(REC(rec) + 0x38) = (NOW32 << 12) + 5 * MS;
		W(REC(rec) + 0x14) |= 0x30003;
		W(REC(rec) + 0x10) |= 0x20001;
		t0 = ticks();
		while (n < 650 && ticks() - t0 < 40000) {
			u32 wp = track_next(buf);

			if (wp >= TRACK_ENTRIES)
				break;
			while (rd != wp) {
				volatile u32 *o = RAWMEM + RW * raw_n;
				u32 a = track_entry(buf, rd);

				if (raw_n < ROOM && n >= 10) {
					o[0] = s | n << 8;
					o[1] = W(REC(rec) + 0x38);
					for (u32 i = 0; i < 22; i++)
						o[2 + i] = W(a + 4 * i);
					raw_n++;
				}
				n++;
				rd = rd + 1 == TRACK_ENTRIES ? 0 : rd + 1;
			}
		}
		say("setting %u: G%u, %u sums, record %x %x, header %x %x %x %x", s, set[s].num, n, W(REC(rec) + 0x10), W(REC(rec) + 0x14), W(buf + 0x34), W(buf + 0x3c), W(buf + 0x40), W(buf + 0x44));
		corr_stop(rec);
		flush();
		t0 = ticks();
		while (ticks() - t0 < 1000)
			;
	}
	say("done");
	for (;;) {				/* stay alive for the main processor */
		u32 t = ticks();

		while (ticks() - t < 32768)
			;
		say("idle");
	}
}
