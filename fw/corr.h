/* SPDX-License-Identifier: MIT */
/* The correlation engine: channel records in the sample memory. See HARDWARE.md */
#ifndef CORR_H
#define CORR_H
#include "kfw.h"
#define SMEM 0xc0000000u
#define W(a) REG(SMEM + (a))			/* a word of the sample memory */
#define REC(n) (0x100u * (n))
#define RECORDS 64
/* memory: records to 0x4000, table of zeros, sums of the wide searches 0x4200 to 0x8a68, then free up to the rings of samples at RINGS_AT */
#define CORR_FREE 0x8a80
#define NOW32 (REG(0xa00101ec) & 0xfffff)	/* time of the newest GPS sample, 32 ticks of 16.369 MHz */
#define CHIP 2048				/* 1 / 1.023 MHz in units of the start time, 1/128 tick: the step of all positions, for all systems */
#define MS (16369 * 128)

void corr_init(void);				/* after front_start() */
void corr_stop(u32 rec);
int corr_done(u32 rec);				/* a search: 1 finished, -1 samples were lost, 0 still running */

/*
 * Follow a satellite with sums of 1 ms at 40 places 1/4 CHIP apart; the replica at place 0 begins at 'start'. An entry of the ring has 40 pairs of
 * signed bytes, I and Q
 */
#define TRACK_ENTRIES 23
#define TRACK_BYTES 88				/* of an entry */
#define TRACK_BUF 0xbb8
void corr_track(u32 rec, u32 num, s32 f, u32 start, u32 buf);
static inline u32 track_entry(u32 buf, u32 n) { return buf + 0x68 + TRACK_BYTES * n; }
u32 track_next(u32 buf);			/* the entry that will be written next */

/*
 * Wide search for GPS: half of the code (512 CHIPs from 'start' on) in steps of 1/2 CHIP, at 5 frequencies 143 Hz apart around f, sums of 7 ms
 */
#define WIDE_BUF 0x1430
void corr_wide(u32 rec, u32 num, s32 f, u32 start, u32 sums, u32 buf);
/*
 * Narrow search for a satellite whose time is known: 32 places 1/4 CHIP apart, the first one at 'start', which has to be the beginning of a data
 * bit; about 20 frequencies around f. bits: how many times 20 ms are added up (their energies)
 */
#define NARROW_BUF 0x850
void corr_narrow(u32 rec, u32 num, s32 f, u32 start, u32 bits, u32 buf);
struct peak { u32 z, place; s32 df; };		/* height over the mean in 1/16 sigma; place 0 to 31; to add to the frequency word */
void narrow_best(u32 num, u32 buf, struct peak *b);
struct hit { u32 energy, half; s32 df; };	/* place in half CHIPs after the start; Hz to add to f */
u32 corr_best(u32 buf, struct hit *h);		/* the best cell: its energy in percent of the eighth best */
#endif
