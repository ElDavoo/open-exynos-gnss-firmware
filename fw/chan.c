/* SPDX-License-Identifier: MIT */
#include "chan.h"
#include "num.h"
#include "radio.h"

#ifndef TRACE
#define TRACE 0
#endif
#ifndef SOFTWIPE
#define SOFTWIPE 1
#endif

struct chan ch[NCH];
s32 chan_lag, chan_lag_top;
u32 chan_undone, chan_missed, chan_dead;
static u32 alive, woken;			/* the last news in any record; the last start of the engine */
static struct { u8 used; u32 since; } pool[TRACK_RECS];

/* early and late are half a chip before and after: this many places of 1/4 CHIP; and half a chip in units, for the discriminator */
static const u8 side[3] = { 2, 4, 1 };
static const u16 slope[3] = { 1024, 2048, 512 };
/* the engine counts the code from a slightly wrong frequency: correction per ms, 1/1024 unit */
static const s16 drift[3] = { 546, 2, 551 };

u64 now64(void)
{
	static u64 last;

	last += (u32)((NOW32 << 12) - (u32)last);
	return last;
}
u64 periods(u32 sys, u32 f, s32 n)
{
	return (u64)((s64)MS * n + (((s64)(s32)(f - sig_if[sys]) * n * sig_rate[sys]) >> 32));
}

struct chan *chan_find(u32 num)
{
	for (u32 i = 0; i < NCH; i++)
		if (ch[i].num == num)
			return &ch[i];
	return NULL;
}
static void give(struct chan *c)
{
	corr_stop(c->rec);
	pool[c->rec].used = 0;
	pool[c->rec].since = ticks();
}
/* What the oscillator turns in a time (units) beside the middle: 2^32 of its words are an eighth of the clock. 1 / 2^OSC */
static s64 turns(u32 time, u32 f) { return (s64)(s32)time * (s32)f >> 10; }
static int start(struct chan *c, u64 epoch)
{
	u32 i;

	/* the engine writes the old state back into a record that has just been stopped: take the one that has rested longest */
	u32 best = TRACK_RECS;

	for (i = 0; i < TRACK_RECS; i++)
		if (!pool[i].used && (best == TRACK_RECS || ticks() - pool[i].since > ticks() - pool[best].since))
			best = i;
	if (best == TRACK_RECS)
		return 0;
	pool[best].used = 1;
	c->rec = best;
	c->buf = CORR_FREE + TRACK_BUF * best;
	c->t = epoch - MID_AT;
	c->last = (u32)c->t;
	c->moved = ticks();
	corr_track(c->rec, c->num, c->f, c->last, c->buf);
	c->p = 0;
	c->rd = 0;
	c->n = 0;
	c->late = 0;
	c->dcode = c->dfreq = c->trim = 0;
	memset(c->si, 0, (u8 *)&c->d - (u8 *)c->si);	/* all sums */
	return 1;
}
/* a moment some ms ahead at which a period begins; with a known time (ms) a symbol: so that nothing of it is wasted */
static s32 ahead(u32 sys, u32 f, u64 *epoch, s32 time)
{
	s64 late = (s64)(now64() - *epoch);
	s32 n = (late > 0 ? (s32)sdiv64(late, MS) : -(s32)sdiv64(-late, MS)) + 7;

	if (time >= 0)
		n += (20 - (time + n) % 20) % 20;

	*epoch += periods(sys, f, n);
	return n;
}
int chan_open(struct chan *c, u32 num, u32 f, u64 epoch, s32 base)
{
	s32 n;

	memset(c, 0, sizeof(*c));
	c->began = ticks();
	c->sys = sig_sys(num);
	c->f = f;
	n = ahead(c->sys, f, &epoch, base);
	c->num = num;
	if (!start(c, epoch)) {
		c->num = 0;
		return 0;
	}
	c->base = -1;
	if (base >= 0) {
		c->base = base + n;
		c->sync = c->sure = 1;
		c->ph = (u32)c->base % 20;
	}
	return 1;
}
struct chan *chan_start(u32 num, u32 f, u64 epoch, s32 base)
{
	struct chan *c = chan_find(0);

	return c && chan_open(c, num, f, epoch, base) ? c : NULL;
}
void chan_restart(struct chan *c)
{
	s32 p, n, base = c->base;
	u64 e = chan_epoch(c, now64(), &p);
	u32 ph = c->sync ? (c->ph + 20u * 1000 + (u32)(p - (s32)c->n)) % 20 : 0;	/* of period p */

	n = ahead(c->sys, c->f, &e, base >= 0 ? base + p : -1);
	give(c);
	c->osc += turns((u32)(e - MID_AT - c->t), c->f - sig_if[c->sys]);
	c->slips += c->lock;			/* the oscillator begins anew */
	c->lock = 0;
	c->off = 8192 * 16;
	if (!start(c, e)) {
		c->num = 0;
		return;
	}
	c->ph = (ph + (u32)n) % 20;
	if (base >= 0)
		c->base = base + p + n;
}
void chan_end(struct chan *c)
{
	give(c);
	c->num = 0;
}
void chan_set_time(struct chan *c, s32 base)
{
	c->base = base;
	c->sure = 1;
	if (!c->sync || (u32)(base + (s32)c->n) % 20 != c->ph) {
		c->sync = 1;
		c->ph = (u32)(base + (s32)c->n) % 20;
		memset(c->si, 0, (u8 *)&c->d - (u8 *)c->si);
	}
}
u64 chan_epoch(const struct chan *c, u64 clock, s32 *p)
{
	u64 e = c->t + MID_AT;
	s32 k = (s32)sdiv64((s64)(clock - e), MS);

	e += periods(c->sys, c->f, k);
	while (e > clock) {
		e -= periods(c->sys, c->f, 1);
		k--;
	}
	while (e + periods(c->sys, c->f, 1) <= clock) {
		e += periods(c->sys, c->f, 1);
		k++;
	}
	*p = c->p + k;
	return e;
}

void chan_phase(const struct chan *c, u64 e, s32 p, s32 *whole, u32 *frac)
{
	s64 t = c->osc + turns((u32)(e - c->t), c->f - sig_if[c->sys]) + ((s64)c->rest << 16) +
		(((s64)c->pace * (p - (s32)c->n + 10) * 3277 >> 16) << 8);		/* the sum lies 10 ms before its end */

	*whole = (s32)(t >> 32);
	*frac = (u32)t >> 16;
}
#define PACE (6 * 65536 / 50 * 256)		/* 6 Hz */
/* One sum of 20 ms: twice its angle does not know the symbol. A loop of 3 Hz follows it */
static void phase(struct chan *c, s32 i, s32 q)
{
	s32 e;

	/* The loop of the frequency stays within some Hz. Every 25 Hz the sums look the same: there it would hold just as well, and be wrong */
	if (c->windows < 6 || c->pace > PACE || c->pace < -PACE) {
		c->pace = 0;
		c->off = 8192 * 16;
	}
	c->rest += c->pace >> 8;
	e = (s16)(angle((s64)i * i - (s64)q * q, 2 * (s64)i * q) - 2 * c->rest) / 2;
	c->rest += e * 5 / 32;
	c->pace += e * 3;
	c->off += (e < 0 ? -e : e) - c->off / 16;
	if (c->lock && c->off > 6000 * 16) {
		c->lock = 0;
		c->slips++;
	} else if (!c->lock && c->off < 4500 * 16) {
		c->lock = 1;
	}
}

/* The engine keeps the state of a channel in its record, and only takes changes right after it has written it */
void chan_adjust(struct chan *c)
{
	u32 r = REC(c->rec), t = W(r + 0x38), t0 = ticks(), seen = t, f;
	s32 n, l;

	if (t == c->last) {
		c->polled = t0;
		return;
	}
	c->moved = alive = t0;
	/* what the record says counts: the engine may have undone the last change */
	f = W(r + 0x40);
	chan_undone += f != c->f;
	c->f = f;
	n = ((s32)(t - c->last) + MS / 2) / MS;
	c->p += n;
	c->trim += drift[c->sys] * n;
	if (c->trim >= 100 << 10 || c->trim <= -(100 << 10)) {
		c->dcode += c->trim / 1024;
		c->trim %= 1024;
	}
	if ((c->dcode || c->dfreq) && t0 - c->polled < 50) {	/* seen too late: next time */
		for (u32 i = 0; i < 200; i++)			/* it writes some words more */
			__asm__ volatile("nop");
		if (c->dcode) {
			t += (u32)c->dcode;
			W(r + 0x38) = t;
			c->dcode = 0;
		}
		if (c->dfreq) {
			c->f += (u32)c->dfreq;
			c->pace -= c->dfreq * 160;	/* the sums turn slower by that: 0.02 s * 65536 * 256 / 2099 */
			W(r + 0x40) = c->f;
			c->dfreq = 0;
		}
	}
	c->osc += turns(seen - c->last, f - sig_if[c->sys]);	/* not before the changes: they are in a hurry */
	c->t += (s64)(s32)(t - c->last);
	c->last = t;
	l = (s32)((NOW32 << 12) - t) / (MS / 16);
	chan_lag = l > chan_lag ? l : chan_lag - (chan_lag - l) / 16;
	if (l > chan_lag_top)
		chan_lag_top = l;
	c->late = l;
	/* It visits a record every 7 ms and works on 7 ms (this word + 1), so a delay stays for ever: a longer step makes up for it */
	W(r + 0x20) = l > 3 * 16 ? 8 : 6;
}

/* The loops, twice per second. sum: seconds of one sum * 65536 / 100, for the frequency */
static void window(struct chan *c)
{
	s64 sig = c->pow - c->noise;
	s32 snr = (s32)sdiv64(sig * 256, c->noise + 1), df, err = 0, strong;

	if (!c->sync)				/* 4 ms instead of 20 */
		snr *= 5;
	c->windows += c->windows < 255;
	c->snr = c->windows < 3 ? snr : c->snr + (snr - c->snr) / 4;
	c->level = c->windows < 3 ? snr : c->level + (snr - c->level) / 16;
	strong = c->snr > 1500;			/* 25 dB-Hz */
	/* turns / 65536 in 10 ms or 4 ms, to units of the frequency */
	df = angle(c->re, c->im);
	df = c->sync ? df * 205 / 64 : df * 8;
	if (c->windows > 3)
		df = strong ? df / 2 : c->snr > 400 ? df / 4 : df / 8;
	c->dfreq += df;
	if (sig > 0) {
		if (sig < c->noise / 4)
			sig = c->noise / 4;
		err = (s32)sdiv64(c->ear * slope[c->sys], sig);
		if (err > CHIP / 2) err = CHIP / 2;
		if (err < -CHIP / 2) err = -CHIP / 2;
		err /= c->windows < 3 ? 2 : strong ? 4 : c->snr > 400 ? 8 : 16;
		c->dcode += err;
		c->cycles -= err * 770;		/* a unit is 0.752 wavelengths */
	}
#ifdef CODETEST
	if (c->sys != GPS)
		c->dcode = c->dfreq = 0;
#endif
	c->re = c->im = c->ear = c->pow = c->noise = 0;
	c->count = 0;
	chan_window(c);
}

/* the end of a sum of 20 ms, or of 4 ms as long as the symbols are unknown */
static void sum_up(struct chan *c)
{
	s32 ai, aq, bi = 0, bq = 0, i, q;

	if (c->sync) {
		ai = c->si[0] + c->si[1]; aq = c->sq[0] + c->sq[1];
		bi = c->si[2] + c->si[3]; bq = c->sq[2] + c->sq[3];
	} else {
		ai = c->pi; aq = c->pq;
		bi = c->si[0]; bq = c->sq[0];
	}
	c->re += ai * bi + aq * bq;
	c->im += ai * bq - aq * bi;
	i = c->sync ? ai + bi : bi;
	q = c->sync ? aq + bq : bq;
	c->pow += i * i + q * q;
	c->ear += (c->li - c->ei) * i + (c->lq - c->eq) * q;
	c->noise += (c->ni[0] * c->ni[0] + c->nq[0] * c->nq[0] + c->ni[1] * c->ni[1] + c->nq[1] * c->nq[1]) / 2;
	if (c->sync) {
		s32 d = (s32)(((s64)i * c->pi + (s64)q * c->pq) >> 6);

		c->d[c->bits % NBITS] = d > 32767 ? 32767 : d < -32767 ? -32767 : d;
		c->bits++;
		phase(c, i, q);
	}
	c->pi = i;
	c->pq = q;
	memset(c->si, 0, (u8 *)&c->pi - (u8 *)c->si);
	if (++c->count == (c->sync ? 25 : 125))
		window(c);
}

/* As long as nobody knows where the symbols begin: try all 20 possibilities */
static u32 edge(const struct chan *c, s32 *best, s32 *second)	/* the period at which symbols begin, from the energies so far */
{
	u32 where = 0;

	*best = *second = 0;
	for (u32 h = 0; h < 20; h++) {		/* the energy falls evenly to both sides of the right place */
		s32 sum = (s32)(c->he[h] / 64) * 5 - (s32)(c->he[(h + 10) % 20] / 64) * 5;

		for (u32 k = 1; k < 10; k++)
			sum += (s32)(c->he[(h + k) % 20] / 64 + c->he[(h + 20 - k) % 20] / 64) * (5 - (s32)k);
		if (sum > *best) {
			*second = *best;
			*best = sum;
			where = h;
		} else if (sum > *second) {
			*second = sum;
		}
	}
	return where;
}
static void edges(struct chan *c, s32 i, s32 q)
{
	u32 m = c->n % 20, pat = sig_pattern[c->sys], where;
	s32 best, second, sum = 0;

	for (u32 h = 0, k = m; h < 20; h++, k = k ? k - 1 : 19) {	/* k: place in the symbol if one begins at period h */
		if (pat >> k & 1) {
			c->hi[h] -= i;
			c->hq[h] -= q;
		} else {
			c->hi[h] += i;
			c->hq[h] += q;
		}
		if (k == 19) {
			if (c->n >= 20)
				c->he[h] += (u32)(c->hi[h] * c->hi[h] + c->hq[h] * c->hq[h]) >> 8;
			c->hi[h] = c->hq[h] = 0;
		}
	}
	if (m != 19)
		return;
	c->hn++;
	if (c->sync || c->hn < 40 || c->hn % 10)
		return;
	where = edge(c, &best, &second);
	for (u32 h = 0; h < 20; h++)			/* compared with the energy of the noise in one possibility */
		sum += (s32)(c->he[h] / 64) / 20;
	if (best / 10 > sum / (s32)isqrt(c->hn) * 3 && best - second > best / 64) {
		c->sync = 1;
		c->ph = (c->n + 20 - where) % 20;	/* of this period */
		memset(c->si, 0, (u8 *)&c->hi - (u8 *)c->si);
		c->bits = c->told = 0;
		c->windows = 1;
		say("G%u: symbols begin at %u after %u (%u over %u of %u)", c->num, where, c->hn, best / 10, second / 10, sum);
	}
}
/* After some seconds the energies tell it better: the first decision may be wrong by a ms or two */
void chan_recheck(struct chan *c)
{
	s32 best, second, d, ph;

	if (c->hn < 100)
		return;
	ph = ((s32)(c->n % 20) + 20 - (s32)edge(c, &best, &second)) % 20;
	d = ph - c->ph;
	if (d > 10)
		d -= 20;
	if (d < -10)
		d += 20;
	if (!d || d > 4 || d < -4)
		return;
	say("G%u: symbols begin %d ms earlier", c->num, d);
	ph = c->ph + d;
	if (ph < 0) {
		ph += 20;
		c->bits--;
	} else if (ph >= 20) {
		ph -= 20;
		c->d[c->bits++ % NBITS] = 0;
	}
	c->ph = ph;
}

static inline s32 re(u32 v) { return (s8)v; }
static inline s32 im(u32 v) { return (s8)(v >> 8); }
#define PAIR_AT(a, k) (*(volatile u16 *)(SMEM + (a) + 2 * (k)))
#ifdef CODETEST
/* for research: energy of 20 ms for all 20 shifts of the second code (with) and of whole symbols (without), at the middle place */
static void codetest(struct chan *c, u32 at)
{
	static struct { s32 a[2][20][2]; u32 e[2][20], n, num; } T[4];
	u32 v = *(volatile u16 *)(SMEM + at + 2 * MID), k;

	if (c->sys != GPS)
		return;
	for (k = 0; k < 4 && T[k].num != c->num; k++)
		;
	if (k == 4)
		for (k = 0; k < 4 && T[k].num; k++)
			;
	if (k == 4)
		return;
	if (!c->n)
		memset(&T[k], 0, sizeof(T[k]));
	T[k].num = c->num;
	for (u32 t = 0; t < 2; t++)
		for (u32 h = 0; h < 20; h++) {
			u32 m = (c->n % 20 + 20 - h) % 20;
			s32 s = t && sig_pattern[CODETEST] >> m & 1 ? -1 : 1, *z = T[k].a[t][h];

			z[0] += s * (s8)v;
			z[1] += s * (s8)(v >> 8);
			if (m == 19) {
				T[k].e[t][h] += T[k].n >= 20 ? (u32)(z[0] * z[0] + z[1] * z[1]) >> 8 : 0;
				z[0] = z[1] = 0;
			}
		}
	if (++T[k].n % 2000 == 0)
		for (u32 t = 0; t < 2; t++) {
			u32 *e = T[k].e[t];

			say("C G%u %s %u: %u %u %u %u %u %u %u %u %u %u  %u %u %u %u %u %u %u %u %u %u", c->num, t ? "with" : "without", T[k].n, e[0] / 1000, e[1] / 1000, e[2] / 1000, e[3] / 1000, e[4] / 1000, e[5] / 1000, e[6] / 1000,
			    e[7] / 1000, e[8] / 1000, e[9] / 1000, e[10] / 1000, e[11] / 1000, e[12] / 1000, e[13] / 1000, e[14] / 1000, e[15] / 1000, e[16] / 1000, e[17] / 1000, e[18] / 1000, e[19] / 1000);
		}
}
#endif
#ifdef SUMTEST
/* how large do the sums get? Lines with the largest one and the noise (square, times 16) of some thousand ms */
static void sumtest(struct chan *c, s32 a, s32 b, s32 x, s32 y)
{
	static struct { u32 n, noise, power, cut; s32 top; } t[NCH];
	u32 i = c - ch;

	a = a < 0 ? -a : a; b = b < 0 ? -b : b;
	t[i].top = a > t[i].top ? a : t[i].top;
	t[i].top = b > t[i].top ? b : t[i].top;
	t[i].cut += (a >= 127) + (b >= 127);
	t[i].noise += x * x + y * y;
	t[i].power += a * a + b * b;
	if (++t[i].n == 4096) {
		say("SUM G%u snr %d top %d cut %u noise %u power %u", c->num, c->snr, t[i].top, t[i].cut, t[i].noise >> 8, t[i].power >> 8);
		memset(&t[i], 0, sizeof(t[i]));
	}
}
#endif
#ifdef LIMIT				/* a test: as if the end came earlier */
#define CUT(x) ((x) > LIMIT ? LIMIT : (x) < -LIMIT ? -LIMIT : (x))
#else
#define LIMIT 127
#define CUT(x) (x)
#endif
#ifndef SAVE
#define SAVE 1
#endif
static void read_sums(struct chan *c)
{
	u32 wp = track_next(c->buf), s = side[c->sys];

	while (c->rd != wp && wp < TRACK_ENTRIES && !c->drop) {
		u32 a = track_entry(c->buf, c->rd), v = PAIR_AT(a, MID), e = PAIR_AT(a, MID - s), l = PAIR_AT(a, MID + s), x = PAIR_AT(a, 1), y = PAIR_AT(a, 38), k;
		s32 er = re(e), em = im(e), lr = re(l), lm = im(l);
		s32 vr = CUT(re(v)), vm = CUT(im(v));

		/* Cut off at 8 bits: half a chip beside it there is half of the signal, so both sides together are what is missing here. In a simulation less than 1 dB is missing up to 50 dB-Hz (sdr/clip.py) */
		if (SAVE && (vr >= LIMIT || vr <= -LIMIT || vm >= LIMIT || vm <= -LIMIT)) {
			s32 r = er + lr, i = em + lm;

			if (vr >= LIMIT ? r > vr : vr <= -LIMIT && r < vr)
				vr = r;
			if (vm >= LIMIT ? i > vm : vm <= -LIMIT && i < vm)
				vm = i;
		}

		/*
		 * "Double delta": 2 (L1 - E1) - (L2 - E2) with the places half as far from the middle. The slope for the signal itself is the same, but
		 * a reflection that comes more than a quarter of a chip later has the same share in both parts and vanishes; a closer one counts half
		 */
		if (c->sharp && s > 1) {
			u32 e1 = PAIR_AT(a, MID - s / 2), l1 = PAIR_AT(a, MID + s / 2);

			er = 2 * re(e1) - er; em = 2 * im(e1) - em;
			lr = 2 * re(l1) - lr; lm = 2 * im(l1) - lm;
		}

#ifdef CODETEST
		codetest(c, a);
#endif
#ifdef SUMTEST
		sumtest(c, re(v), im(v), re(x), im(x));
#endif
		if (!c->sure && c->sys == GPS)
			edges(c, vr, vm);
		k = c->sync ? c->ph / 5u : 0;
		if (SOFTWIPE && c->sync && sig_pattern[c->sys] >> c->ph & 1) {
			c->si[k] -= vr; c->sq[k] -= vm;
			c->ei -= er; c->eq -= em;
			c->li -= lr; c->lq -= lm;
			c->ni[0] -= re(x); c->nq[0] -= im(x);
			c->ni[1] -= re(y); c->nq[1] -= im(y);
		} else {
			c->si[k] += vr; c->sq[k] += vm;
			c->ei += er; c->eq += em;
			c->li += lr; c->lq += lm;
			c->ni[0] += re(x); c->nq[0] += im(x);
			c->ni[1] += re(y); c->nq[1] += im(y);
		}
		c->rd = c->rd + 1 == TRACK_ENTRIES ? 0 : c->rd + 1;
		c->n++;
		if (c->sync) {
			if (++c->ph == 20) {
				c->ph = 0;
				sum_up(c);
			}
		} else if (!(c->n & 3)) {
			sum_up(c);
		}
	}
}

/*
 * The engine works in steps of 7 ms. Samples stay for 20 ms; if some were overwritten before their use (flag 0x40), or sums were not read in time,
 * the time would shift
 */
int chan_broken(struct chan *c)
{
	u32 r = REC(c->rec), lost = (W(r + 0x10) ^ W(r + 0x14)) & 0x40, far = c->p - (s32)c->n > 20 || c->p - (s32)c->n < -14, still = ticks() - c->moved > 3277;

	if ((lost || far || still) && TRACE)
		say("R G%u: %s, p %d n %u late %d", c->num, lost ? "samples lost" : far ? "sums lost" : "stands still", c->p, c->n, c->late);
	return lost || far || still;
}
/*
 * The engine can stop as a whole (seen on 27 December 2026 after 30 s with 12 channels; why and how often is not known). New records do not
 * help then: all channels stand still for ever. So it is started from nothing, and the channels go on
 */
void chan_watch(void)
{
	u32 old = 0;

	for (u32 i = 0; i < NCH; i++)
		old += ch[i].num && ticks() - ch[i].began > 6554;
	if (old < 2 || ticks() - alive < 6554 || ticks() - woken < 16384)
		return;
	say("the correlation engine stands still: started again, %u channels", old);
	woken = alive = ticks();
	chan_dead++;
	corr_init();
	for (u32 i = 0; i < NCH; i++)
		if (ch[i].num)
			chan_restart(&ch[i]);
}
void chan_run(struct chan *c)
{
	chan_adjust(c);
	read_sums(c);
	if (!c->drop && chan_broken(c)) {
		chan_missed++;
		chan_restart(c);
	}
}
