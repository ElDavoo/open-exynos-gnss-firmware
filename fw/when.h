/* SPDX-License-Identifier: MIT */
/* What the main processor expects (its message 0x13), and what time it is */
#ifndef WHEN_H
#define WHEN_H
#include "chan.h"
#define NAIM 60
struct aim {
	u8 num, known;				/* known: with a prediction */
	u8 step;				/* of the search over frequencies */
	u8 fails;				/* narrow searches without a result */
	u32 f, unc;				/* frequency word and its uncertainty */
	u64 clock;				/* the prediction is for this moment: */
	u32 bit, ms, sub;			/* time of the satellite in 20 ms, ms, 2^-21 ms */
	u32 tunc;				/* uncertainty of the time, ms */
	u32 tried;				/* ticks at the last search */
};
extern struct aim aim[NAIM];
extern u32 naim;
extern u32 default_f, default_unc;		/* search without a prediction */
extern u32 place_unc;				/* uncertainty of our position, m */
struct aim *aim_find(u32 num);
void aims_take(const u8 *d, s32 len);		/* message 0x13 */

/* The satellites' time minus the expected one is the same for all of them, but for the uncertainty of the position */
extern u8 time_known;				/* a satellite has told it */
void time_update(void);				/* once per second */
/* The next beginning of a symbol of 20 ms after 'clock': returns its time, sets the satellite's time then (ms) and the frequency word */
u64 time_symbol(const struct aim *a, u64 clock, s32 *base, u32 *f);
s32 time_base(const struct aim *a, const struct chan *c);	/* time of the satellite at period 0 of a channel, or -1: does not fit */
void time_find(struct chan *c);			/* from the data bits */
void tell_words(struct chan *c);		/* navigation data to the main processor, message 0x51 */
#endif
