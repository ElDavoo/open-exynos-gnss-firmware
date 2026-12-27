/* SPDX-License-Identifier: MIT */
#ifndef TONE_H
#define TONE_H
#include "kfw.h"
enum { TONES = 8, BANDS = 3 };
struct tone { u32 freq, hz, strength; };	/* freq: 24 bits, 5.85 Hz each; hz: on the air */
int tone_search(u32 band, struct tone *t);	/* the strongest lines of GPS, GLONASS, BeiDou; how many, or < 0 */
u32 tone_freq(u32 hz), tone_hz(u32 freq);
extern u32 tones_found, tones_on;			/* so far; filters that work now, a bit each */
void tone_run(void);				/* all the time: finds tones and switches filters */
void tone_start(u32 band); int tone_done(void); int tone_result(struct tone *t);	/* the same without waiting */
void filter_on(u32 n, u32 freq), filter_slow(u32 n), filter_off(u32 n);
u32 filter_freq(u32 n), filter_strength(u32 n);
#endif
