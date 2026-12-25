/* SPDX-License-Identifier: MIT */
/* Says hello and answers every message */
#include "kfw.h"

int main(void)
{
	static u8 b[4096];
	u32 n = 0;

	say("open firmware on the GNSS core, processor %x, chip %x", REG(0xe000ed00), REG(0x80043000 + 0));
	for (;;) {
		u16 mid;
		int len = receive_message(&mid, b, sizeof(b));

		if (len >= 0)
			say("message %x with %d bytes: %x %x %x", mid, len, b[0], b[1], b[2]);
		if (!(++n & 0xfffff))
			say("still here, %u", n >> 20);
	}
}
