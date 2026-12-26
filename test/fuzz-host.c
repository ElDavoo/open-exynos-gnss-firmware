/* SPDX-License-Identifier: MIT */
/* Fuzzing (libFuzzer) of what the firmware reads: messages of the main processor through the ring in shared memory, the list of satellites, and data bits from the radio.
 * On a PC, with memory instead of the hardware. usage: test/fuzz.sh [SECONDS] */
#include <stdlib.h>
#include "../fw/when.c"
#include "../fw/chan.h"
struct chan ch[NCH];
u32 chan_undone, chan_missed; s32 chan_lag, chan_lag_top;
static u64 clock_now;
static volatile u32 sink;
u64 now64(void) { return clock_now; }
u32 ticks(void) { return (u32)(clock_now >> 16); }
void say(const char *f, ...) { sink += *f; }
int send_message(u16 mid, const void *d, u32 n) { for (u32 i = 0; i < n; i++) sink += ((const u8 *)d)[i] + mid; return 0; }
u64 chan_epoch(const struct chan *c, u64 clock, s32 *p) { *p = c->p; return clock - c->last; }
void chan_recheck(struct chan *c) { (void)c; }
void chan_set_time(struct chan *c, s32 base) { c->base = base; c->sure = 1; }

int LLVMFuzzerTestOneInput(const u8 *d, size_t n)
{
	u32 len, f;
	s32 base;
	u8 *list;

	if (n < 8)
		return 0;
	memset(ch, 0, sizeof(ch)); memset(aim, 0, sizeof(aim)); naim = 0; time_known = 0; shift = 0; fshift = 0; fshift_known = 0;
	clock_now = (u64)d[0] << 40 | (u64)d[1] << 33 | 1 << 20;
	place_unc = d[2] << d[3] % 16;
	for (u32 twice = 0; twice < 2; twice++) {
		len = d[4] | d[5] << 8;
		if (len > n - 8)
			len = n - 8;
		list = malloc(len + !len);		/* exactly as long as the message: a byte more is found */
		memcpy(list, d + 8, len);
		aims_take(list, (s32)len);
		free(list);
	}
	d += 8 + len; n -= 8 + len;
	if (naim > NAIM)
		abort();
	for (u32 i = 0; i < NCH && n >= 24; i++) {	/* channels as the radio could leave them */
		struct chan *c = &ch[i];

		c->num = naim ? aim[d[0] % naim].num : d[0] % 32 + 1;
		c->sys = sig_sys(c->num);
		c->sync = 1; c->sure = d[1] & 1; c->ph = d[1] >> 1 & 15; c->windows = 10; c->hn = d[1] & 128 ? 120 : 0;
		c->bits = (d[2] | d[3] << 8) % 9000; c->n = c->bits * 20 + c->ph; c->p = (s32)c->n;
		c->told = c->bits ? (d[4] | d[5] << 8) % c->bits : 0;
		c->read = c->bits ? (d[6] | d[7] << 8) % c->bits : 0;
		c->base = (s32)((d[8] | d[9] << 8 | d[10] << 16 | (u32)d[11] << 24) % 604800000);
		c->snr = d[12] | d[13] << 8; c->level = d[14] | d[15] << 8; c->last = d[16] << 8;
		c->f = (naim ? aim[0].f : default_f) + (d[17] << 12);
		d += 24; n -= 24;
		for (u32 k = 0; k < NBITS; k++)
			c->d[k] = n ? (d[k / 8 % n] >> k % 8 & 1 ? -900 : 900) : 900;
		if (n > 190) { d += 188; n -= 188; }
		if (c->sys == GLO && c->sure)
			c->base %= 86400000;
		time_find(c);
		tell_words(c);
	}
	time_update();
	for (u32 i = 0; i < naim; i++)
		sink += (u32)time_symbol(&aim[i], clock_now, &base, &f) + (u32)time_base(&aim[i], &ch[0]);
	return 0;
}
