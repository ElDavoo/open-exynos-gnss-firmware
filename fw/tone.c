/* SPDX-License-Identifier: MIT */
/* Single tones that disturb the receiver: the hardware looks for them, and eight loops can follow and subtract one each. See HARDWARE.md, "Search for interfering tones" */
#include "tone.h"
#include "radio.h"

#define B(o) REG(0xa0010000 + (o))
enum { COMMAND = 0x1fc, SEARCH = 0x31, SEARCH_END = 0x34, STATUS = 0x200, SETUP = 0x204, LINE = 0x220, STRENGTH = 0x240, FILTERS_ON = 0x84, PART = 0x556 };
enum { MIDDLE = 1582677684, RATE = 49107000 };		/* Hz: what 0 stands for, and after how much it comes again */

static const struct { u32 hz, kind; } band[BANDS + 1] = { { 1575820000, 0x1fff }, { 1602399987, 0x17f9 }, { 1561498007, 0x5fe9 }, { MIDDLE, 0x1fff } };

/* the hardware counts backwards, 2^24 = 98.214 MHz */
u32 tone_freq(u32 hz)
{
	s32 off = (s32)(MIDDLE - hz);

	if (off < 0)
		off += RATE;
	return (u32)udiv64((u64)(u32)off << 23, RATE);
}
u32 tone_hz(u32 freq)
{
	u32 off = (u32)((u64)(freq & 0x7fffff) * RATE >> 23);

	return off > RATE / 2 ? MIDDLE + RATE - off : MIDDLE - off;
}
void tone_start(u32 b)
{
	const u32 setup[6] = { 0x43, 0xb57f, band[b].kind, PART, tone_freq(band[b].hz), 0x43 };

	for (u32 i = 0; i < 6; i++)
		B(SETUP + 4 * i) = setup[i];
	B(COMMAND) = SEARCH;
}
int tone_done(void) { return !(B(STATUS) & 1); }
int tone_result(struct tone *t)
{
	B(COMMAND) = SEARCH_END;
	for (u32 i = 0; i < TONES; i++) {
		u32 f = B(LINE + 4 * i), s = B(STRENGTH + 4 * i), part = f >> 24 & 3;

		t[i].freq = (f + (part == 2 ? PART : part ? 0 : -PART)) & 0xffffff;
		t[i].hz = tone_hz(t[i].freq);
		t[i].strength = (s & 0x1ff) << (s >> 9 & 31);
	}
	return TONES;
}
int tone_search(u32 b, struct tone *t)
{
	u32 from = ticks();

	tone_start(b);
	wait_ticks(1);
	while (!tone_done())
		if (ticks() - from > 32768)
			return -1;
	return tone_result(t);
}

/* filter n against the tone at freq; it goes on following it by itself */
#define FILTER(n, o) B(0x90 + 0x14 * (n) + (o))
void filter_on(u32 n, u32 freq)
{
	FILTER(n, 0) = 15 << 7 | 2 << 12;
	FILTER(n, 4) = ~(freq << 1) & 0xffffff;
	FILTER(n, 8) = 0xf5f7f;
	B(FILTERS_ON) |= 1u << n;
}
void filter_slow(u32 n) { FILTER(n, 0) = 10 << 7 | 8 << 12; }
void filter_off(u32 n)
{
	B(FILTERS_ON) &= ~(1u << n);
	FILTER(n, 0) = FILTER(n, 4) = FILTER(n, 8) = 0;
}
u32 filter_freq(u32 n) { return (~FILTER(n, 0xc) & 0xffffff) >> 1; }
u32 filter_strength(u32 n) { u32 v = FILTER(n, 0x10); return (v & 0x1ff) << (15 - (v >> 9 & 15)); }	/* 0-511: nothing there */

/*
 * Called all the time. Every 10 s a band in turn is searched twice. A line at the same place both times and clearly above the next one gets a filter. A filter with nothing to do says so in its strength
 * (15 in bits 9-12) and is taken away again, so a wrong guess costs nothing.
 */
u32 tones_found, tones_on;
void tone_run(void)
{
	enum { EVERY = 327680, TOGETHER = 16000, SETTLED = 2 * 32768 };
	static struct tone t[TONES], first;
	static u32 last, state, b, since[TONES], none[TONES], checked;

	for (u32 n = 0; ticks() - checked >= 32768 && n < TONES; n++) {
		if (!(tones_on >> n & 1) || ticks() - since[n] < SETTLED)
			continue;
		if (ticks() - since[n] < SETTLED + 40000)
			filter_slow(n);
		none[n] = (FILTER(n, 0x10) >> 9 & 15) == 15 ? none[n] + 1 : 0;
		if (none[n] >= 3) {
			filter_off(n);
			tones_on &= ~(1u << n);
		}
	}
	if (ticks() - checked >= 32768)
		checked = ticks();
	if (!state) {
		if (ticks() - last < EVERY)
			return;
		last = ticks();
		tone_start(b);
		state = 1;
		return;
	}
	if (ticks() - last < 2)
		return;
	if (!tone_done() && ticks() - last < 3276)
		return;
	tone_result(t);
	if (state == 1) {
		first = t[TONES - 1];
		first.strength = first.strength > t[TONES - 2].strength / 2 * 3 ? first.strength : 0;
		last = ticks();
		if (first.strength) {
			tone_start(b);
			state = 2;
			return;
		}
	} else if (t[TONES - 1].strength > t[TONES - 2].strength / 2 * 3 && t[TONES - 1].hz + TOGETHER > first.hz && t[TONES - 1].hz < first.hz + TOGETHER) {
		u32 free = TONES, hz = first.hz / 2 + t[TONES - 1].hz / 2;

		for (u32 n = 0; n < TONES; n++) {
			u32 at = tone_hz(filter_freq(n));

			if (!(tones_on >> n & 1))
				free = n;
			else if (at + TOGETHER > hz && at < hz + TOGETHER)
				break;			/* has one already */
			if (n == TONES - 1 && free < TONES) {
				filter_on(free, tone_freq(hz));
				since[free] = ticks();
				none[free] = 0;
				tones_on |= 1u << free;
				tones_found++;
				say("a tone at %u kHz, strength %u: filter %u", hz / 1000, t[TONES - 1].strength, free);
			}
		}
	}
	last = ticks();
	state = 0;
	b = (b + 1) % BANDS;
}
