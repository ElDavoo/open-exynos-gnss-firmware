/* SPDX-License-Identifier: MIT */
/* For research: which timer can wake the processor from its sleep? */
#include "front.h"
#include "radio.h"
#define T(o) REG(0x80060000 + (o))
#define NVIC_ENABLE REG(0xe000e100)
#define NVIC_PEND REG(0xe000e200)
#define NVIC_CLEAR REG(0xe000e280)
static u32 now(void)				/* channel 2 takes the counter */
{
	T(4) = 4;
	T(0) = (T(0) & ~0x7fu) | 4;
	while (!(T(0x30) & 4))
		;
	while (T(0) & 4)
		;
	T(0xc) = 4;
	return T(0x1c);
}
int main(void)
{
	struct front f;
	int r;

	memset(&f, 0, sizeof(f));
	r = front_start(&f);
	host_wake();
	say("tick: front end %d", r);
	__asm__ volatile("cpsid i");
	REG(0xe000e014) = 45750 - 1;
	REG(0xe000e018) = 0;
	REG(0xe000e010) = 7;
	say("SysTick: %x, %x, %x, pending %x", REG(0xe000e010), REG(0xe000e018), REG(0xe000e014), REG(0xe000ed04));
	say("timer before: %x %x %x %x %x %x", T(0), T(4), T(8), T(12), T(16), T(0x34));
	T(4) |= 0x100;
	T(0) |= 0x80;
	T(4) = 0x70;
	T(0x10) = 0;
	T(8) |= 0x800;
	say("timer runs: %x", T(0));
	NVIC_CLEAR = 0xffffffff;
	say("pending at rest %x, enabled %x", NVIC_PEND, NVIC_ENABLE);
	{
		u32 t = ticks(), v = now(), n;

		while (ticks() - t < 3277)
			;
		n = now();
		say("timer: %u steps in 0.1 s", n - v);
		T(0x28) = n + 100000;
		T(0) = (T(0) & ~0x7fu) | 0x20;
		T(0x10) |= 0x20;
		t = ticks();
		v = NVIC_PEND;
		while (NVIC_PEND == v && ticks() - t < 3277)
			;
		say("alarm after %u ticks, pending %x -> %x", ticks() - t, v, NVIC_PEND);
		T(4) = 0x20;
		T(0x10) &= ~0x20u;
		NVIC_CLEAR = 0xffffffff;
		say("after the acknowledge: pending %x", NVIC_PEND);
		REG(0xe000e180) = 0xffffffff;		/* only this one may wake */
		for (u32 way = 0; way < 6; way++) {
			u32 got = 0, turns = 0, p0, p1;

			REG(0xe000e180) = 0xffffffff;
			REG(0xe000e010) = 0;
			if (way == 1)
				REG(0xe000ed04) = 1u << 25 | 1u << 27;
			if (way == 2)
				REG(0xe000ed10) = 4;	/* deep */
			if (way == 3) {
				REG(0xe000ed10) = 0;
				REG(MBOX + 0x24) = 0xffffffff;
				REG(MBOX + 0x20) = 0xffffffff;
			}
			if (way == 4)			/* interrupt 14: the receiver */
				REG(0xa0030024) = 0xffffffff;
			for (n = 0; n < 10; n++) {
				T(4) = 0x20;
				if (way & 1)
					T(0xc) = 0x20;
				v = now();
				for (u32 g = 0; g < 100; g++)
					__asm__ volatile("nop");
				NVIC_CLEAR = 0xffffffff;
				NVIC_ENABLE = 1;
				T(0x28) = v + 22912;
				for (u32 g = 0; g < (way ? 100u : 30u); g++)	/* the slow clock of the timer has to see it */
					__asm__ volatile("nop");
				T(0) = (T(0) & ~0x7fu) | 0x20;
				for (u32 g = 0; g < 100; g++)
					__asm__ volatile("nop");
				if (way >= 2)
					T(4) = 0x20;
				T(0x10) |= 0x20;
				if (way >= 4)
					NVIC_CLEAR = 1;
				t = ticks();
				p0 = NVIC_PEND;
				while (!(NVIC_PEND & 1) && ticks() - t < 330) {
					if (way == 5)
						__asm__ volatile("wfe");
					else
						__asm__ volatile("dsb\n wfi\n isb");
					turns++;
				}
				got += ticks() - t;
				p1 = NVIC_PEND;
				T(4) = 0x20;
				T(0x10) &= ~0x20u;
			}
			say("way %u: %u ticks, %u turns, pending %x -> %x, enabled %x, ICSR %x", way, got / 10, turns / 10, p0, p1, NVIC_ENABLE, REG(0xe000ed04));
		}
	}
	for (;;) {
		u32 t = ticks();

		while (ticks() - t < 32768)
			;
		say("idle");
	}
}
