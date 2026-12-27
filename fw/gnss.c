/* SPDX-License-Identifier: MIT */
/*
 * Receiver for GPS, GLONASS and BeiDou on the K140 core. The correlation engine searches and correlates; this program runs the loops, finds the
 * data bits and the time, and sends the measurements in the same messages as the vendor's firmware (PROTOCOL.md of open-exynos-gnss).
 */
#include "front.h"
#include "num.h"
#include "radio.h"
#include "seek.h"
#include "raw.h"
#include "tone.h"
#ifndef TONES_ON
#define TONES_ON 1			/* look for interfering tones every 10 s and filter them */
#endif
#include "when.h"

#ifndef TRACE
#define TRACE 0				/* two lines per second and satellite */
#endif

static void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static void tell_clock(void)
{
	u8 m[20] = { 20 };
	u64 t = now64() >> 7;

	put32(m + 12, (u32)t);
	put32(m + 16, (u32)(t >> 32));
	send_message(0x34, m, 20);
}

/* the delays of the other systems against GPS, so that they are those of the vendor's firmware, in units */
static const s16 delay[3] = { 0, -48, -14 };	/* 0.143 m each */

static void tell_measurements(void)
{
	static u8 m[16 + 116 * NCH];
	u64 now = now64();
	u32 n = 0;

	memset(m, 0, sizeof(m));
	put32(m, 0x15d0);
	put32(m + 4, (u32)(now >> 7));
	put32(m + 8, (u32)(now >> 39));
	for (u32 i = 0; i < NCH; i++) {
		struct chan *c = &ch[i];
		u8 *r = m + 16 + 116 * n;
		s32 p, cn;
		u64 e;

		if (!c->num || !c->sync || c->windows < 4 || c->snr < 40)
			continue;
		e = chan_epoch(c, now, &p) + (u64)(s64)(delay[c->sys] + (c->trim >> 10) + c->dcode);	/* with the corrections that wait */
		r[0] = c->num;
		r[2] = 1;
		put32(r + 4, (u32)(e >> 7));
		r[8] = e & 127;
		put32(r + 0x18, c->f - (u32)sig_off[c->sys]);
		if (c->sure) {
			u32 ms = (u32)(c->base + p) % (c->sys == GLO ? 86400000 : 604800000);

			r[2] |= 0x28;
			r[0x1e] = ms % 20;
			put32(r + 0x20, ms / 20);
		}
		put32(r + 0x24, (u32)(c->cycles >> 10));
		put32(r + 0x28, (u32)c->cycles);
		if (c->lock) {				/* ours: the phase of the carrier */
			s32 whole;
			u32 frac;

			chan_phase(c, chan_epoch(c, now, &p), p, &whole, &frac);
			put32(r + 0x2c, (u32)whole);
			put32(r + 0x30, frac | (u32)c->slips << 16 | 0xa5000000);
		}
		cn = centibel((u32)c->snr * 50);		/* 50 sums of 20 ms in a second; 0.1 dB */
		if (cn < 0)
			cn = 0;
		r[0x42] = cn;
		r[0x43] = cn >> 8;
		n++;
	}
	m[12] = n;
	m[13] = 0x80 | front_gain();		/* ours */
	send_message(0x49, m, 16 + 116 * n);
}

/* twice per second and satellite */
void chan_window(struct chan *c)
{
	const struct aim *a;

	/* 25 energies of 20 ms: 25 % of the noise in one window, 5 % in 'level' */
	c->weak = c->level < (c->windows < 8 ? 100 : 30) ? c->weak + 1 : 0;
	if (c->weak > (c->windows < 12 ? 3 : 8) || (!c->sync && c->windows > 60)) {
		say("G%u lost after %u s, level %d", c->num, c->windows / 2, c->level);
		c->drop = 1;
		return;
	}
	if (TRACE)
		say("W G%u n %u snr %d f %d code %d p %d n %u sync %u%u undone %u late %d/16 slots %u", c->num, c->windows, c->snr, (s32)(c->f - sig_if[c->sys]) / 2099, c->dcode, c->p, c->n, c->sync, c->sure, chan_undone, c->late, seek_busy);
	c->sharp = c->snr > (c->sharp ? 2000 : 3000);	/* about 26 and 28 dB-Hz */
	if (c->sure)
		return tell_words(c);
	if (time_known && (a = aim_find(c->num)) && a->known) {
		s32 b = time_base(a, c);

		if (b >= 0) {
			say("G%u: time %d ms from the others", c->num, b);
			chan_set_time(c, b);
			return;
		}
	}
	if (c->sync)
		time_find(c);
}

/*
 * Sleep for half a millisecond. The processor has no SysTick; channel 5 of the timer at 0x80060000 (22.9 MHz) wakes it with interrupt 0. All
 * interrupts stay masked: a pending one only wakes. Reading the counter (channel 2) disarms the alarm, so it is set last
 */
#define TIMER(o) REG(0x80060000 + (o))
#define NAP 11456
static u32 idle_time;
static void idle_init(void)
{
	__asm__ volatile("cpsid i");
	REG(0xe000e180) = 0xffffffff;
	TIMER(4) |= 0x100;
	TIMER(0) |= 0x80;			/* runs */
	TIMER(4) = 0x70;
	TIMER(0x10) = 0;
	TIMER(8) |= 0x800;
	REG(0xe000e280) = 0xffffffff;
	REG(0xe000e100) = 1;
}
static void idle(void)
{
	u32 now, t;

	TIMER(4) = 4;				/* the counter into +0x1c */
	TIMER(0) = (TIMER(0) & ~0x7fu) | 4;
	while (!(TIMER(0x30) & 4) || TIMER(0) & 4)
		;
	TIMER(0xc) = 4;
	now = TIMER(0x1c);
	TIMER(4) = 0x20;
	TIMER(0xc) = 0x20;			/* without this the last alarm goes on */
	__asm__ volatile("nop\n nop\n nop\n nop\n nop\n nop\n nop\n nop");
	REG(0xe000e280) = 1;
	TIMER(0x28) = now + NAP;
	TIMER(0) = (TIMER(0) & ~0x7fu) | 0x20;
	TIMER(0x10) |= 0x20;
	t = ticks();
	__asm__ volatile("dsb\n wfi\n isb");
	idle_time += ticks() - t;
	TIMER(4) = 0x20;
	TIMER(0x10) &= ~0x20u;
}

static u8 inbox[3400];
int main(void)
{
	static const u8 version[] = "\x20\0\0\0" "open-exynos-gnss firmware 0.7";
	struct front f;
	u32 last, second = 0, opened, more = 0;
	int r, w;

	memset(&f, 0, sizeof(f));
	r = front_start(&f);
	samples_all();
	w = host_wake();
	say("open GNSS firmware: front end %d, main processor %d, radio chip %x, middle %u, %u errors", r, w, f.version, f.middle, f.bad);
	say("mixer: I %u Q %u, error %u, with fixed values %u, %u ticks", f.mixer_i, f.mixer_q, f.mixer_error, f.mixer_fixed, f.mixer_ticks);
	/* the time is that of the samples and stays 0 until the first one: the main processor must not get that, it would do without the time of day */
	for (last = ticks(); !NOW32 && ticks() - last < 65536;)
		;
	say("first sample after %u ticks", ticks() - last);
	wait_ticks(330);
	corr_init();
	now64();
	idle_init();
	last = opened = ticks();
	send_message(0x4d, version, sizeof(version));
	tell_clock();
	send_message(0x4e, "\x08\0\0\0\0\0\0\0", 8);
	for (;;) {
		u16 mid;
		int n;

		for (u32 i = 0; i < NCH; i++) {
			if (!ch[i].num)
				continue;
			chan_run(&ch[i]);
			if (ch[i].drop)
				chan_end(&ch[i]);
		}
		chan_watch();
		seek_run();
		raw_run();
#if TONES_ON
		tone_run();
#endif
		/* once per second the main processor is asked for, gets everything, and may sleep again */
		if (io_closed && ticks() - last >= 32768 && host_access(1)) {
			last += 32768;
			second++;
#ifdef STALL						/* test: the engine finds no way out of the first record */
			if (second % 40 == 39)
				W(REC(0)) = (W(REC(0)) & ~0x7fffu) | REC(0) >> 3;
#endif
			time_update();
			tell_measurements();
			if (second % 10 == 5) {
				say("%u s: %u aims, %u wide, %u narrow, %u hits, %u cancelled, %u lost, %u restarts, %u undone, behind %d ms, asleep %u %%, level %x, queue %u words, %u without room", second, naim,
				    seek_wide, seek_narrow, seek_hits, seek_cancelled, seek_lost, chan_missed, chan_undone, chan_lag_top / 16, idle_time / 3277, REG(0xa0010014), io_most, io_lost);
				idle_time = 0;
				chan_lag_top = 0;
			}
			io_closed = 0;
			more = !io_flush();
			opened = ticks();
		}
		if (!io_closed) {
			n = receive_message(&mid, inbox, sizeof(inbox));
			if (n >= 0 && mid == 0x13)
				aims_take(inbox, n);
			if (n >= 12 && mid == 0x54)		/* only our own host software: how well our place is known, m */
				place_unc = inbox[4] | inbox[5] << 8 | inbox[6] << 16 | (u32)inbox[7] << 24;
			if (n >= 8 && mid == 0x55)		/* only our own host software: raw samples */
				raw_want(n >= 12 ? inbox[8] | inbox[9] << 8 | inbox[10] << 16 | (u32)inbox[11] << 24 : inbox[4] | inbox[5] << 8);	/* the longer message: up to 12 days, 0 ends it */
			if (n >= 0 && mid == 0x50) {		/* the end */
				send_message(0x50, "\x08\0\0\0\0\0\0\0", 8);
				radio_off();
				for (;;)
					__asm__ volatile("cpsid i\n wfi");
			}
			if (more && io_flush()) {
				more = 0;
				opened = ticks();
			}
			if (ticks() - opened > (more ? 9800 : 1600))	/* 50 ms for answers */
				io_closed = 1;
		} else if (ticks() - last < 32768) {
			if (!raw_run())				/* they go into its memory: it has to stay awake */
				host_access(0);
			if (!REG(0xa0010014)) {		/* the crystal has gone */
				io_closed = 0;
				say("no clock");
				send_message(0x4f, "\x08\0\0\0\1\0\0\0", 8);	/* please start me again */
				for (;;)		/* silent: the main processor starts us again */
					;
			}
		}
		if (!raw_run())
			idle();
	}
}
