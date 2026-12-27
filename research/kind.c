/* SPDX-License-Identifier: MIT */
/*
 * Which code does the correlation engine generate? Channels at many places of the code follow nothing; their sums of each millisecond and the raw samples go to the shared memory.
 * sdr/kind.py solves the equations "sum = code x samples" for the code. KIND: bits 15 and 16 of word 0x00, with the words that describe the code.
 * Shared memory: +0x100000 "KIND", ms, channels, first start; +0x101000 samples (1 KB blocks, first one's number in head[5], time in head[6]); +0x180000 entries: channel, time 0x38, 0x3c, 22 words
 */
#include "front.h"
#include "radio.h"
#include "corr.h"
#ifndef W0
#define W0 0x00100000
#endif
#ifndef W28
#define W28 0x3ff
#endif
#ifndef W2C
#define W2C 0x3ff
#endif
#ifndef W60
#define W60 0
#endif
#ifndef KNOWN
#define KNOWN 2
#endif
#define NT 12
#define BLOCKS 400
#define TB(c) (0x10000 + TRACK_BUF * (c))
#define HEAD(n) REG(SHARED + 0x100000 + 4 * (n))

int main(void)
{
	struct front f = { 0 };
	int r = front_start(&f), w;
	u32 at, n = 0, m = 0, ring = samples_ring(), start, late = 0;
	static u8 rd[NT];

	samples_on(0);
	w = host_wake();
	wait_ticks(8000);
	corr_init();
	start = (NOW32 << 12) + 4 * MS;
	for (u32 c = 0; c < NT; c++) {
		u32 q = REC(2 + c);

		corr_track(2 + c, 1, 0, start + c * 85 * CHIP, TB(c));
		if (c < KNOWN) continue;				/* these tell the time: GPS 1 */
		W(q + 0x14) = W(q + 0x10) = 0;					/* once more with the kind that is wanted */
		W(q) = (W(q) & 0x7fff) | 1 << 24 | W0;
		W(q + 0x28) = W28 | 9 << 16;
		W(q + 0x2c) = W2C;
		W(q + 0x60) = W60;
#ifdef EXTRA
		EXTRA;
#endif
		W(q + 0x10) = 0xd0408200; W(q + 0x14) = 0x30003;
		__asm__ volatile("dmb");
		W(q + 0x14) |= 0x30003; W(q + 0x10) |= 0x20001;
	}
	HEAD(0) = 0;
	at = samples_block(0);
	HEAD(5) = at; HEAD(6) = NOW32; HEAD(7) = samples_raw(0); HEAD(8) = NOW32;
	while (n < BLOCKS) {
		u32 now = samples_block(0), left = now >= at ? now - at : now + ring - at;

		if (left > late) late = left;
		if (left) {
			samples_copy(at, SHARED + 0x101000 + 1024 * n);
			at = at + 1 == ring ? 0 : at + 1; n++;
		}
		for (u32 c = 0; c < NT; c++) {
			u32 wp = track_next(TB(c)), to = SHARED + 0x180000 + 100 * m;

			if (wp == rd[c] || m >= 5000) continue;
			REG(to) = c; REG(to + 4) = W(REC(2 + c) + 0x38); REG(to + 8) = W(REC(2 + c) + 0x3c);
			for (u32 j = 0; j < 22; j++) REG(to + 12 + 4 * j) = W(track_entry(TB(c), rd[c]) + 4 * j);
			rd[c] = rd[c] + 1 == TRACK_ENTRIES ? 0 : rd[c] + 1; m++;
		}
	}
	HEAD(1) = n; HEAD(2) = NT; HEAD(3) = start; HEAD(4) = m; HEAD(9) = ring; HEAD(10) = late; HEAD(11) = REG(0xa0010158);
	for (u32 i = 0; i < 128; i++) REG(SHARED + 0x100200 + 4 * i) = W(REC(2 + KNOWN) + 4 * i);
	HEAD(0) = 0x444e494b;
	say("front end %d, host %d: %u blocks, %u entries, %u behind, flags %x %x, time %x from %x", r, w, n, m, late, W(REC(2 + KNOWN) + 0x10), W(REC(2 + KNOWN) + 0x14), W(REC(2 + KNOWN) + 0x38), start + KNOWN * 85 * CHIP);
	for (;;)
		;
}
