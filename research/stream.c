/* SPDX-License-Identifier: MIT */
/* The samples of the radio, without a gap, into a ring of 1024 blocks of 1 KB at +0x100000 of the shared memory.
 * Head at +0xff000: "STAM", blocks written since the start, most blocks this core was behind, free. */
#include "front.h"
#include "radio.h"
#define HEAD(n) REG(SHARED + 0xff000 + 4 * (n))
#define BLOCKS 1024

int main(void)
{
	struct front f = { 0 };
	int r = front_start(&f), w;
	u32 at, n = 0, behind = 0, ring = samples_ring();

	samples_on(0);
	w = host_wake();
	say("front end %d, host %d, radio chip %x, middle %u, %u errors, level %x", r, w, f.version, f.middle, f.bad, REG(0xa0010014));
	if (r || w)
		return 1;
	at = samples_block(0);
	HEAD(1) = HEAD(2) = 0;
	HEAD(0) = 0x4d415453;
	for (;;) {
		u32 now = samples_block(0), left = now >= at ? now - at : now + ring - at;

		if (left > behind)
			HEAD(2) = behind = left;
		if (!left)
			continue;
		samples_copy(at, SHARED + 0x100000 + 1024 * (n % BLOCKS));
		at = at + 1 == ring ? 0 : at + 1;
		__asm__ volatile("dmb");
		HEAD(1) = ++n;
	}
}
