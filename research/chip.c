/* SPDX-License-Identifier: MIT */
/* Powers the radio chip and reads its version */
#include "radio.h"

int main(void)
{
	u32 v = 0;
	int r = radio_power(), w = host_wake();

	say("radio power: %d, host awake: %d", r, w);
	r = radio_read(0x48, &v);
	say("version register: %x (%d)", v, r);
	r = radio_read(0xd0, &v);
	say("register d0: %x (%d)", v, r);
	radio_write(0x3c, 0x461dcc);
	r = radio_read(0x3c, &v);
	say("register 3c after writing 461dcc: %x (%d)", v, r);
	for (;;)
		;
}
