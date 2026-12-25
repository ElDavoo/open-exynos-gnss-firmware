/* SPDX-License-Identifier: MIT */
/* All registers after front_start(), to compare with the vendor's firmware: trace/snapcmp.py */
#include "front.h"
#include "radio.h"

int main(void)
{
	static const u32 from[] = { 0x80010000, 0x80010080, 0xa0030000, 0xa0030080, 0xa0050000, 0xa0050080, 0xa0010000, 0xa0010080, 0xa0010100, 0xa0010180, 0xa0010400 };
	static u32 snap[11][32], rf[64];
	struct front f = { 0 };

	front_start(&f);
	samples_on(0);
	wait_ticks(300);
	for (u32 i = 0; i < 11; i++)
		for (u32 k = 0; k < 32; k++)
			snap[i][k] = REG(from[i] + 4 * k);
	for (u32 k = 0; k < 64; k++)
		radio_read(4 * k, &rf[k]);
	host_wake();
	for (u32 i = 0; i < 11; i++)
		for (u32 k = 0; k < 32; k += 4)
			say("SNAP %x %x %x %x %x", from[i] + 4 * k, snap[i][k], snap[i][k + 1], snap[i][k + 2], snap[i][k + 3]);
	for (u32 k = 0; k < 64; k += 4)
		say("SNAP %x %x %x %x %x", 0xa0021000 + 4 * k, rf[k], rf[k + 1], rf[k + 2], rf[k + 3]);
	for (;;)
		;
}
