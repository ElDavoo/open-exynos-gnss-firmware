/* SPDX-License-Identifier: MIT */
/*
 * Follows satellites. Times are in units of 1/128 tick of 16.369 MHz, 64 bits wide; a code period of 1 ms has MS of them. The code of a satellite
 * is longer by F = clock error - Doppler
 */
#ifndef CHAN_H
#define CHAN_H
#include "corr.h"
#include "sig.h"
#define NCH 24					/* satellites followed at once */
#define NLOOK 4					/* searches by software at once, see look.h */
#define TRACK_RECS (NCH + NLOOK + 4)		/* a record that has been stopped has to rest */
#define MID 20					/* the signal is held at this place of 40 */
#define MID_AT (MID * CHIP / 4)
#define NBITS 1500				/* 30 s */

struct chan {
	u8 num, sys, rec, rd;			/* num 0: free */
	u8 sync, ph;				/* it is known where a symbol begins; place of the next period in its symbol */
	u8 sure;				/* 'base' is right */
	u8 drop, weak, windows;
	u8 sharp;				/* strong enough for the discriminator against reflections */
	s32 late;				/* how far the engine was behind at its last update, 1/16 ms */
	u32 began;				/* when it was opened */
	u32 polled, moved;			/* when there was no news in the record, and the last news */
	u32 buf, last;				/* +0x38 of the record when seen last */
	u64 t;					/* the same, 64 bits */
	s32 p;					/* number of the code period that began then; 0: first of the channel */
	u32 f;					/* frequency word */
	s32 dcode, dfreq;			/* changes waiting for the right moment */
	s32 trim;				/* rest of the steady correction */
	u32 n;					/* sums read so far: number of the next period */
	s32 base;				/* time of the satellite at period 0, ms of its week or day; -1: unknown */
	/* sums within a symbol, or 4 ms as long as the symbols are unknown */
	s32 si[4], sq[4], ei, eq, li, lq, ni[2], nq[2];
	s32 pi, pq;				/* the last one */
	/* sums over a window */
	s64 re, im, ear, pow, noise;
	u32 count;
	/* where do the symbols begin? one sum for each of the 20 possibilities */
	s32 hi[20], hq[20];
	u32 he[20], hn;
	/* symbols */
	u32 bits, told, read;			/* number of the next one; first one that has not been passed on, searched for the time */
	s16 d[NBITS];				/* each one against the one before */
	s32 snr;				/* energy over noise in 20 ms, 1/256 */
	s32 level;				/* the same, slowly */
	s32 cycles;				/* carrier wavelengths against the corrections of the code, 1/1024 */
	/* The phase of the carrier: that of the engine's oscillator, and what is left in the sums. The unknown sign of the symbols makes it uncertain by half a turn */
	s64 osc;				/* turns since the start, 1 / 2^OSC */
	s32 rest, pace;				/* 1/65536 turn; its change from sum to sum, 1/256 of that */
	s32 off;				/* how far the sums lie beside it on average, 1/65536 turn * 16. Noise alone: 8192 * 16 */
	u8 slips, lock;				/* how often it was lost */
};
#define OSC 32
void chan_phase(const struct chan *c, u64 e, s32 p, s32 *whole, u32 *frac);	/* turns at the begin e of period p, 1/65536 */
extern struct chan ch[NCH];

u64 now64(void);				/* has to be called every 2 s */
u64 periods(u32 sys, u32 f, s32 n);		/* length of n code periods */
struct chan *chan_find(u32 num);		/* 0: a free one */
struct chan *chan_start(u32 num, u32 f, u64 epoch, s32 base);	/* a code period begins at 'epoch'; base: time of the satellite then, or -1 */
int chan_open(struct chan *c, u32 num, u32 f, u64 epoch, s32 base);	/* the same for a struct of one's own */
void chan_adjust(struct chan *c);
int chan_broken(struct chan *c);
void chan_restart(struct chan *c);		/* goes on in a new record */
void chan_end(struct chan *c);
u64 chan_epoch(const struct chan *c, u64 clock, s32 *p);	/* begin of the last period before 'clock', and its number */
void chan_run(struct chan *c);			/* as often as possible */
void chan_recheck(struct chan *c);		/* where the symbols begin */
void chan_set_time(struct chan *c, s32 base);
extern s32 chan_lag, chan_lag_top;		/* how far the engine is behind, 1/16 ms: now, and at most since it was set to 0 */
extern u32 chan_undone, chan_missed, chan_dead;	/* the last: starts of the engine */
void chan_watch(void);				/* starts the engine again if it has stopped */
/* called by chan_run: */
void chan_window(struct chan *c);		/* twice per second, after the loops */
#endif
