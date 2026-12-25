/* SPDX-License-Identifier: MIT */
/* What the processor offers for tracing */
#include "kfw.h"
int main(void)
{
	REG(0xe000ed08) = 0x1000;
	say("CPUID %x MPU_TYPE %x VTOR %x", REG(0xe000ed00), REG(0xe000ed90), REG(0xe000ed08));
	say("DWT_CTRL %x BP_CTRL %x DEMCR %x DHCSR %x", REG(0xe0001000), REG(0xe0002000), REG(0xe000edfc), REG(0xe000edf0));
	say("ROM table %x %x %x %x", REG(0xe00ff000), REG(0xe00ff004), REG(0xe00ff008), REG(0xe00ff00c));
	for (u32 a = 0x60000000; a < 0x60080000; a += 0x4000) {
		u32 old = REG(a), ok;

		if (a == 0x60004000)
			continue;
		REG(a) = 0xa5a5c3c3;
		ok = REG(a) == 0xa5a5c3c3;
		REG(a) = old;
		say("%x %s", a, ok ? "RAM" : "nothing");
		if (!ok)
			break;
	}
	for (;;)
		;
}
