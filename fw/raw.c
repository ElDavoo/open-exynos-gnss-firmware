/* SPDX-License-Identifier: MIT */
/*
 * Raw samples for the main processor while everything goes on, for signals whose code the correlation engine cannot make (Galileo). It asks with message 0x55 for a number of blocks of 1 KB (0: no more)
 * (4096 ticks each, 2 samples of 2 + 2 bits per byte) and has to take them out of a ring of 1 MB, 1/4 s, at +0x100000 of the shared memory.
 * At +0xff000: "GRAW", blocks written, most blocks that this core was behind, blocks lost, then the time (64 bits) at which the first block was seen to begin, the start of the rings, the number wanted.
 * After that: turns of the ring that were lost in an endless stream; their blocks have numbers but no samples.
 */
#include "raw.h"
#include "front.h"
#include "when.h"
#include "chan.h"
#define HEAD(n) REG(SHARED + 0xff000 + 4 * (n))
enum { ROOM = 1024, RING = 80 };
static u32 want, n, at, behind, lost;
static u64 from;				/* when block 0 began */

void raw_want(u32 blocks)
{
	u32 b = samples_block(0);
	u64 t;

	HEAD(0) = 0;
	while (samples_block(0) == b)			/* at most 1/4 ms */
		;
	t = now64();
	at = samples_block(0);
	from = t;
	want = blocks;
	n = behind = lost = 0;
	HEAD(1) = HEAD(2) = HEAD(3) = 0;
	HEAD(4) = (u32)t; HEAD(5) = (u32)(t >> 32); HEAD(6) = samples_start; HEAD(7) = blocks; HEAD(8) = 0;
	__asm__ volatile("dmb");
	HEAD(0) = 0x57415247;
}
int raw_run(void)
{
	if (n >= want)
		return 0;
	for (u32 i = 0; i < 24 && n < want; i++) {
		u32 now = samples_block(0), left = now >= at ? now - at : now + RING - at, gone = (u32)((now64() - from) >> 19) + RING / 2 - n - left;

		/*
		 * The ring only lasts 20 ms. After whole turns that nobody has seen the numbers must go on with the time. Who wants a few blocks
		 * gets told that they are bad; an endless stream has a hole
		 */
		if (gone >= RING && gone < 1u << 31) {
			n += gone / RING * RING;
			lost += gone / RING;
			HEAD(want == 0xffffffff ? 8 : 3) = lost;
			if (n >= want)
				break;
		}
		if (left > behind) {
			HEAD(2) = behind = left;
			if (left > RING - 3)
				HEAD(want == 0xffffffff ? 8 : 3) = ++lost;
		}
		if (!left)
			break;
		samples_copy_from(RINGS_AT + 0x1e000, at, SHARED + 0x100000 + 1024 * (n % ROOM));
		at = at + 1 == RING ? 0 : at + 1;
		__asm__ volatile("dmb");
		HEAD(1) = ++n;
	}
	if (n >= want)
		say("raw samples: %u blocks, at most %u behind, %u lost", n, behind, lost);
	return 1;
}
