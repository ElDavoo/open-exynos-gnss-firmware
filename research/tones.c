/* SPDX-License-Identifier: MIT */
/* Lists the strongest single tones in the bands of GPS, GLONASS and BeiDou, and what the eight filters do with them. See HARDWARE.md */
#include "kfw.h"
#include "front.h"
#include "radio.h"
#include "tone.h"
int main(void)
{
	struct front f;
	int r;

	memset(&f, 0, sizeof(f));
	r = front_start(&f);
	samples_all();
	host_wake();
	say("front end %d, mixer I %u Q %u error %u", r, f.mixer_i, f.mixer_q, f.mixer_error);
	wait_ticks(16000);
	/* 60 times the crystal of the modem, 1560 MHz: does a filter hold it, and is it gone then? */
	for (u32 round = 0;; round++) {
		static struct tone t[TONES];
		static const s32 beside[4] = { 0, 2000, -2000, 8000 };
		u32 first = 0, sum = 0;

		if (round & 1)
			filter_on(0, tone_freq(1560000000 + beside[round / 2 % 4]));
		else
			filter_off(0);
		wait_ticks(20000);
		for (u32 n = 0; n < 40; n++) {
			tone_search(2, t);
			for (u32 i = 0; i < TONES; i++)
				if (t[i].hz + 14000 > 1560000000 && t[i].hz < 1560014000)
					first += i == 7, sum += t[i].strength / 40;
		}
		if (round & 1)
			say("filter from %d Hz: strongest line %u of 40, mean %u; at %d Hz, strength %x, then %d Hz", beside[round / 2 % 4], first, sum, (s32)(tone_hz(filter_freq(0)) - 1560000000), REG(0xa00100a0), (wait_ticks(9000), (s32)(tone_hz(filter_freq(0)) - 1560000000)));
		else
			say("no filter: strongest line %u of 40, mean %u", first, sum);
	}
}
