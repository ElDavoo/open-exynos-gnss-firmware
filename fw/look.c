/* SPDX-License-Identifier: MIT */
#include "look.h"
#include "num.h"
#include "radio.h"
#define FREQS 7					/* 12.5 Hz apart */

static struct look {
	struct chan c;
	u32 symbols, done;
	u64 epoch;
	s32 base;
	u32 f;
	s16 a[4][40][2];			/* sums of 5 ms */
	u32 e[FREQS][40];
} look[NLOOK];

int look_busy(u32 num)
{
	for (u32 i = 0; i < NLOOK; i++)
		if (look[i].c.num && (!num || look[i].c.num == num))
			return 1;
	return 0;
}
int look_start(u32 num, u32 f, u64 epoch, s32 base, u32 symbols)
{
	struct look *l = NULL;

	for (u32 i = 0; i < NLOOK; i++)
		if (!look[i].c.num)
			l = &look[i];
	if (!l)
		return 0;
	memset(l, 0, sizeof(*l));
	if (!chan_open(&l->c, num, f, epoch, base))
		return 0;
	l->symbols = symbols;
	l->f = f;
	l->epoch = l->c.t + MID_AT;
	l->base = l->c.base;
	return 1;
}
static void symbol(struct look *l)
{
	/* cos and sin of n / 16 turn, times 64 */
	static const s8 co[16] = { 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24, 0, 24, 45, 59 };

	for (u32 k = 0; k < 40; k++)
		for (s32 f = 0; f < FREQS; f++) {
			s32 i = 0, q = 0;

			for (s32 s = 0; s < 4; s++) {
				u32 w = (u32)(s * (f - FREQS / 2)) & 15;	/* turn back by f - 3 steps */
				s32 x = l->a[s][k][0], y = l->a[s][k][1], cw = co[w], sw = co[(w + 12) & 15];

				i += x * cw + y * sw;
				q += y * cw - x * sw;
			}
			i >>= 6;
			q >>= 6;
			l->e[f][k] += (u32)(i * i + q * q) >> 4;
		}
	memset(l->a, 0, sizeof(l->a));
	l->done++;
}
static void result(struct look *l, struct found *r)
{
	u32 top = 0, tf = 0, tk = 0, mean = 0, cells = 0, var = 0;

	for (u32 f = 0; f < FREQS; f++)
		for (u32 k = 0; k < 40; k++)
			if (l->e[f][k] > top) {
				top = l->e[f][k];
				tf = f;
				tk = k;
			}
	/* the noise: everything more than 9 places away */
	for (u32 f = 0; f < FREQS; f++)
		for (u32 k = 0; k < 40; k++)
			if (k > tk + 9 || k + 9 < tk) {
				mean += l->e[f][k] >> 8;
				cells++;
			}
	mean /= cells;
	for (u32 f = 0; f < FREQS; f++)
		for (u32 k = 0; k < 40; k++)
			if (k > tk + 9 || k + 9 < tk) {
				s32 d = (s32)((l->e[f][k] >> 8) - mean);

				var += (u32)(d * d) / 16;
			}
	/* the spread cannot be smaller than that of so many symbols */
	var = isqrt(var / cells * 16);
	if (var * isqrt(l->done * 256) < mean * 14)
		var = mean * 14 / isqrt(l->done * 256);
	r->num = l->c.num;
	r->z = ((top >> 8) - mean) * 16 / (var + 1);
	r->f = l->f + (u32)(((s32)tf - FREQS / 2) * 26238);			/* 12.5 Hz */
	r->epoch = l->epoch + (u64)((s64)((s32)tk - MID) * (CHIP / 4));
	r->base = l->base;
}
int look_run(struct found *r)
{
	static u32 next;
	struct look *l = &look[next++ % NLOOK];
	struct chan *c = &l->c;
	u32 wp;

	if (!c->num)
		return 0;
	chan_adjust(c);
	wp = track_next(c->buf);
	while (c->rd != wp && wp < TRACK_ENTRIES) {
		volatile u32 *p = (volatile u32 *)(SMEM + track_entry(c->buf, c->rd));
		s16 *a = l->a[c->ph / 5u][0];
		u32 neg = sig_pattern[c->sys] >> c->ph & 1;

		for (u32 k = 0; k < 20; k++, a += 4) {
			u32 v = p[k];

			if (neg) {
				a[0] -= (s8)v; a[1] -= (s8)(v >> 8); a[2] -= (s8)(v >> 16); a[3] -= (s8)(v >> 24);
			} else {
				a[0] += (s8)v; a[1] += (s8)(v >> 8); a[2] += (s8)(v >> 16); a[3] += (s8)(v >> 24);
			}
		}
		c->rd = c->rd + 1 == TRACK_ENTRIES ? 0 : c->rd + 1;
		c->n++;
		if (++c->ph == 20) {
			c->ph = 0;
			symbol(l);
		}
	}
	if (chan_broken(c)) {
		chan_end(c);
		r->num = 0;
		return 0;
	}
	if (l->done < l->symbols)
		return 0;
	result(l, r);
	chan_end(c);
	return 1;
}
