/* SPDX-License-Identifier: MIT */
#include "radio.h"
#include "when.h"
#include "num.h"

struct aim aim[NAIM];
u32 naim, default_f, default_unc, place_unc = 30000;
u8 time_known;
static s64 shift;				/* time of the satellites - expected time, 1/65536 ms */
static s32 fshift;				/* the same for the frequency */
static u8 fshift_known;

struct aim *aim_find(u32 num)
{
	for (u32 i = 0; i < naim; i++)
		if (aim[i].num == num)
			return &aim[i];
	return NULL;
}
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
void aims_take(const u8 *d, s32 len)
{
	static struct aim old[NAIM];
	u32 nold = naim, mask;

	if (len < 0x4c + 48)
		return;
	memcpy(old, aim, sizeof(aim));
	mask = le32(d + 8);
	naim = 0;
	default_f = sig_if[GPS];
	default_unc = 4500 * 2099;
	for (s32 o = 0x4c + 48; o + 12 <= len; o += 48) {
		u8 e[48] = { 0 };
		struct aim *a = &aim[naim];

		memcpy(e, d + o, len - o < 48 ? (u32)(len - o) : 48);
		if (!e[8]) {				/* the default */
			default_f = le32(e + 0x1c) + (u32)sig_off[GPS];
			default_unc = le32(e + 0x20);
			continue;
		}
		if (naim >= NAIM || (e[8] > 32 && e[8] < 70) || (e[8] > 83 && e[8] < 139) || (e[8] > NUM_BDS + 63 && e[8] <= NUM_QZS) || e[8] > NUM_QZS + 10)
			continue;
		memset(a, 0, sizeof(*a));
		a->num = e[8];
		a->f = default_f;
		a->unc = default_unc;
		if (e[10] == 3) {
			a->known = 1;
			a->clock = (u64)le32(e) << 7 | (u64)le32(e + 4) << 39;
			a->bit = le32(e + 0x0c);
			a->sub = le32(e + 0x10);
			a->tunc = le32(e + 0x14);
			if (a->tunc > 10000)		/* the search takes as long as this is; beyond it a satellite has to tell the time by itself */
				a->tunc = 10000;
			a->ms = e[0x18] | e[0x19] << 8;
			a->f = le32(e + 0x1c) + (u32)sig_off[sig_sys(a->num)];
			a->unc = le32(e + 0x20);
		}
		naim++;
	}
	if (!naim)
		for (u32 p = 1; p <= 32; p++)
			if (mask >> (p - 1) & 1)
				aim[naim++] = (struct aim){ .num = p, .f = default_f, .unc = default_unc };
	for (u32 i = 0; i < naim; i++)			/* go on where we were */
		for (u32 k = 0; k < nold; k++)
			if (old[k].num == aim[i].num) {
				aim[i].step = old[k].step;
				aim[i].fails = old[k].fails;
				aim[i].tried = old[k].tried;
			}
}

static u32 cycle(u32 num) { return sig_sys(num) == GLO ? 86400000 : 604800000; }	/* GLONASS counts days, in ms */
/* length of a ms of the satellite, in 1/256 unit */
static s64 length(u32 num, u32 f)
{
	u32 sys = sig_sys(num);

	return ((s64)MS << 8) + (((s64)(s32)(f - sig_if[sys]) * sig_rate[sys]) >> 24);
}
/* the satellite's time at a clock as the main processor expects it, 1/65536 ms */
static s64 expected(const struct aim *a, u64 clock)
{
	return ((s64)(a->bit * 20 + a->ms) << 16) + (a->sub >> 5) + sdiv64((s64)(clock - a->clock) << 24, length(a->num, a->f));
}
static s64 wrap(s64 t, u32 num)			/* a difference of times */
{
	s64 w = (s64)cycle(num) << 16;

	/* once is enough; a loop would become a division of 64 bits */
	if (t > w / 2)
		t -= w;
	if (t < -w / 2)
		t += w;
	return t;
}

void time_update(void)
{
	const struct chan *best = NULL, *fbest = NULL;
	s64 sum = 0;
	u32 weight = 0;

	for (u32 i = 0; i < NCH; i++) {
		const struct chan *c = &ch[i];
		const struct aim *a;

		if (!c->num || c->windows < 4 || c->snr < 128 || !(a = aim_find(c->num)) || !a->known)
			continue;
		if (!fbest || c->snr > fbest->snr)
			fbest = c;
		/* BeiDou's second code only fits at the right ms: such a satellite counts more than any other */
		if (c->sure && (!best || (c->sys == BDS) > (best->sys == BDS) || ((c->sys == BDS) == (best->sys == BDS) && c->snr > best->snr)))
			best = c;
	}
	if (fbest) {
		fshift = (s32)(fbest->f - aim_find(fbest->num)->f);
		fshift_known = 1;
		/* A strong signal has weak echoes at steps of 1 kHz, 24 dB below it and at another place of the code. A channel on such an echo looks
		 * healthy, but is some km wrong. Its frequency gives it away */
		for (u32 i = 0; i < NCH; i++) {
			struct chan *c = &ch[i];
			struct aim *a;
			s32 d;

			if (!c->num || c->drop || c->snr > fbest->snr / 8 || !(a = aim_find(c->num)) || !a->known)
				continue;
			d = (s32)(c->f - a->f) - fshift;
			if (d > 500 * 2099 || d < -500 * 2099) {
				say("G%u is an echo, %d Hz beside", c->num, d / 2099);
				c->drop = 1;
				a->tried = ticks() - 32768 * 3;		/* search the right one at once */
				a->fails = 0;
			}
		}
	}
	if (!best)
		return;
	/* the mean of all that agree with the strongest one */
	for (u32 pass = 0; pass < 2; pass++) {
		for (u32 i = 0; i < NCH; i++) {
			const struct chan *c = pass ? &ch[i] : best;
			const struct aim *a;
			s32 p;
			u64 e;
			s64 d;

			if (!c->num || !c->sure || c->snr < 128 || !(a = aim_find(c->num)) || !a->known)
				continue;
			e = chan_epoch(c, now64(), &p);
			d = wrap(((s64)(c->base + p) << 16) - expected(a, e), c->num);
			if (!pass) {
				shift = d;
				break;
			}
			d -= shift;
			if (d < 20000 && d > -20000) {
				sum += d;
				weight++;
			}
		}
	}
	if (weight)
		shift += (s32)sum / (s32)weight;
	time_known = 1;
	for (u32 i = 0; i < NCH; i++) {			/* who disagrees by whole ms follows */
		struct chan *c = &ch[i];
		const struct aim *a;
		s32 b;

		if (!c->num || !c->sure || !(a = aim_find(c->num)) || !a->known || (b = time_base(a, c)) < 0 || b == c->base)
			continue;
		say("G%u: %d ms corrected by %d", c->num, c->base, b - c->base);
		chan_set_time(c, b);
	}
}
u64 time_symbol(const struct aim *a, u64 clock, s32 *base, u32 *f)
{
	s64 t = expected(a, clock) + shift, w = (s64)cycle(a->num) << 16;
	u32 in, rest;

	*f = a->f + (u32)(fshift_known ? fshift : 0);
	if (t < 0)
		t += w;
	if (t >= w)
		t -= w;
	in = (u32)(t - ((s64)((u32)(t >> 16) / 20 * 20) << 16));	/* place in the symbol, 1/65536 ms */
	rest = (20 << 16) - in;
	t += rest;
	*base = (s32)(t >> 16);
	if ((u32)*base >= cycle(a->num))
		*base -= (s32)cycle(a->num);
	return clock + (u64)((s64)rest * length(a->num, *f) >> 24);
}
s32 time_base(const struct aim *a, const struct chan *c)
{
	s32 p, ms, off;
	u64 e = chan_epoch(c, now64(), &p);
	s64 t = expected(a, e) + shift;

	if (place_unc > 100000)				/* 300 km are a ms */
		return -1;
	ms = (s32)((t + 32768) >> 16);			/* a period begins at e: a whole ms */
	off = (s32)(t - ((s64)ms << 16));
	if ((u32)(off < 0 ? -off : off) > 3000 + place_unc * 2 / 5)
		return -1;
	ms -= p;
	return ms < 0 ? ms + (s32)cycle(a->num) : ms;
}

/* ---- GPS: the time from the data bits ---- */
static int known_bit(u32 pos, u32 sf)		/* -1, 1, or 0: unknown */
{
	u32 b;

	if (pos >= 298 || pos == 58 || pos == 59)
		b = 0;
	else if (pos < 8)
		b = 0x8b >> (7 - pos) & 1;
	else if (pos >= 30 && pos < 47)
		b = (sf + 1 >= 100800 ? sf + 1 - 100800 : sf + 1) >> (46 - pos) & 1;
	else if (pos == 47)
		b = 0;
	else if (pos == 48)
		b = 1;
	else if (pos >= 49 && pos < 52)
		b = (sf % 5 + 1) >> (51 - pos) & 1;
	else
		return 0;
	return b ? -1 : 1;
}
/* Which bit of the week is it? In every subframe 34 bits only depend on the time, which is known within seconds. Each bit is compared with the
 * one before, so neither phase nor polarity matter */
static void time_read(struct chan *c);
void time_find(struct chan *c)
{
	static const u8 pos[29] = { 1, 2, 3, 4, 5, 6, 7, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 59 };
	static s8 k[12][29];			/* known bit against the one before, for each subframe in question */
	const struct aim *a = aim_find(c->num);
	u32 from = c->bits > NBITS ? c->bits - NBITS + 1 : 1, best = 0, second = 0, where = 0, sf0, wrapped = c->bits - c->bits % NBITS, guess, range;
	s32 p, first;
	u64 e;

	if (c->sys != GPS || c->bits < 62)
		return;
	if (c->hn >= 100) {
		chan_recheck(c);
		time_read(c);
	}
	if (c->sure || !a || !a->known || c->bits < 200)
		return;
	chan_recheck(c);
	/* our bit 0 begins at period 'first' */
	first = (s32)c->n - (s32)c->ph - 20 * (s32)c->bits;
	e = chan_epoch(c, now64(), &p);
	guess = (u32)((expected(a, e) >> 16) - (p - first) + 10) / 20;
	range = a->tunc / 20 + 3;
	if (guess < range + 300)
		return;
	sf0 = (guess - range + from) / 300;
	for (u32 n = 0; n < 12; n++)
		for (u32 i = 0; i < 29; i++)
			k[n][i] = known_bit(pos[i], (sf0 + n) % 100800) * known_bit(pos[i] - 1, (sf0 + n) % 100800);
	for (u32 h = guess - range; h != guess + range + 1; h++) {
		u32 z, sq = 0, used = 0;
		s32 sum = 0;

		for (u32 n = 0; n < 12 && (sf0 + n) * 300 < h + c->bits; n++)
			for (u32 i = 0; i < 29; i++) {
				u32 j = (sf0 + n) * 300 + pos[i] - h;	/* our number */
				s32 v;

				if (j < from || j >= c->bits)
					continue;
				v = c->d[j >= wrapped ? j - wrapped : j - wrapped + NBITS] >> 4;
				sum += k[n][i] * v;
				sq += (u32)(v * v);
				used++;
			}
		if (sum <= 0 || !sq)
			continue;
		z = isqrt((u32)udiv64((u64)((s64)sum * sum) << 8, sq));		/* 16 sigma */
		if (used < 28)						/* too few to be sure */
			z = 0;
		if (z > best) {
			second = best;
			best = z;
			where = h;
		} else if (z > second) {
			second = z;
		}
	}
	if (best > 83 && best - second > 24) {
		c->base = (s32)(where * 20) - first;
		if (c->base < 0)
			c->base += 604800000;
		c->sure = 1;
		say("G%u has told the time: %u ms, %u against %u", c->num, c->base, best, second);
		time_update();				/* the others follow this one: their own symbols may be a ms off */
	}
}

/* Without any knowledge of the time: the second word of each GPS subframe tells it. The beginning (8 bits), two parities of 6 bits, two bits that
 * are 0 and the number of the subframe, which follows from the time, have to be right */
static int word_ok(u32 w, u32 *data)		/* w: the last two bits of the word before, then 30 bits */
{
	static const u32 mask[6] = { 0xec7cd2, 0x763e69, 0xbb1f34, 0x5d8f9a, 0xaec7cd, 0x2dea27 };
	u32 d29 = w >> 31, d30 = w >> 30 & 1, d = (w >> 6 & 0xffffff) ^ (d30 ? 0xffffff : 0), par = 0;

	for (u32 i = 0; i < 6; i++) {
		u32 x = d & mask[i];

		x ^= x >> 16; x ^= x >> 8; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1;
		par = par << 1 | ((i == 0 || i == 2 || i == 5 ? d29 : d30) ^ (x & 1));
	}
	*data = d;
	return par == (w & 63);
}
static void time_read(struct chan *c)
{
	u32 from = c->bits > NBITS - 10 ? c->bits - NBITS + 10 : 0, j = c->read > from ? c->read : from;

	if (j < 3)
		j = 3;
	for (; j + 60 <= c->bits; j++) {		/* bit j as the first one of a subframe */
		u32 w[2] = { 0 }, d[2], b = 0, tow;
		s32 first;

		c->read = j + 1;
		for (u32 i = 0; i < 8; i++) {		/* the beginning 10001011, compared bit by bit */
			b = b << 1 | (c->d[(j + i) % NBITS] < 0);
		}
		if ((b & 0x7f) != (((0x8b >> 1) ^ 0x8b) & 0x7f))
			continue;
		b = 1;						/* its first bit; the two before it are found backwards */
		w[0] = 1;
		for (u32 i = 1; i < 60; i++) {
			b ^= c->d[(j + i) % NBITS] < 0;
			w[i / 30] = w[i / 30] << 1 | b;
			if (i == 28 || i == 29)
				w[1] = w[1] << 1 | b;
		}
		b = 1 ^ (c->d[j % NBITS] < 0);			/* last bit before */
		w[0] = (w[0] & 0x3fffffff) | b << 30 | (b ^ (c->d[(j - 1) % NBITS] < 0)) << 31;
		if (b) {					/* that bit has to be 0: turn everything round */
			w[0] = ~w[0];
			w[1] = ~w[1];
		}
		if (!word_ok(w[0], &d[0]) || !word_ok(w[1], &d[1]) || d[0] >> 16 != 0x8b || w[1] & 3)
			continue;
		tow = d[1] >> 7;				/* in 6 s, of the next subframe */
		if (!tow || tow > 100800 || (d[1] >> 2 & 7) != (tow - 1) % 5 + 1)
			continue;
		first = (s32)c->n - (s32)c->ph - 20 * (s32)c->bits + 20 * (s32)j;
		c->base = (s32)((tow - 1) * 6000) - first;
		if (c->base < 0)
			c->base += 604800000;
		c->sure = 1;
		say("G%u: read the time, %u s", c->num, (tow - 1) * 6);
		time_update();
		return;
	}
}

/* ---- navigation data: whole subframes of GPS and BeiDou (300 bits), strings of GLONASS (85 bits in 2 s, then a time mark) ---- */
void tell_words(struct chan *c)
{
	static const u16 length_of[3] = { 300, 100, 300 };
	static const u16 head = 0x712;			/* BeiDou: 11100010010 */
	u32 len = length_of[c->sys], bn0, at, j, k, w[14] = { 0 }, invert = 0, b = 0;

	if (!c->sure || c->level < 450 || c->bits < 20 || (c->sys == BDS && (c->num < NUM_BDS + 6 || c->num > NUM_BDS + 58)))	/* no geostationary ones */
		return;
	bn0 = (u32)(c->base + (s32)c->n - (s32)c->ph) / 20 - c->bits;	/* number of our bit 0 in the week or day */
	j = c->told;
	if (c->bits > NBITS - 10 && j < c->bits - NBITS + 10)
		j = c->bits - NBITS + 10;
	if (j < 3)
		j = 3;
	j += (len - (bn0 + j) % len) % len;
	if (j + len > c->bits)
		return;
	at = bn0 + j;
	w[0] = 56;
	c->told = j + len;
#define FLIP(i) (c->d[(j + (u32)(i)) % NBITS] < 0)		/* different from the bit before */
	if (c->sys == GLO) {					/* the bits are the differences themselves; the first one is 0 */
		w[1] = c->num | (at / 100 % 15 + 1) << 8 | 15u << 16;
		w[3] = at * 2;					/* 10 ms */
		for (u32 i = 1; i < 85; i++)
			w[4 + i / 25] |= (u32)FLIP(i) << (24 - i % 25);
	} else {
		w[1] = c->num | (at / 300 % 5 + 1) << 8 | 0x3ffu << 16;
		w[3] = at;
		if (c->sys == BDS) {				/* the known beginning tells the polarity */
			for (u32 i = 0; i < 11; i++) {
				b ^= i ? FLIP(i) : 0;
				k = b ^ (head >> (10 - i) & 1);
				invert += k;
			}
			b = invert > 5;
			for (u32 i = 0; i < 300; i++) {
				b ^= i ? FLIP(i) : 0;
				w[4 + i / 30] = w[4 + i / 30] << 1 | b;
			}
		} else {					/* with the last two bits of the word before, as the parity needs them */
			for (s32 i = -2; i < 300; i++) {
				k = i < 0 ? 0 : (u32)i / 30;
				b ^= FLIP(i);
				w[4 + k] = w[4 + k] << 1 | b;
				if (i >= 0 && (u32)i % 30 >= 28 && k < 9)
					w[5 + k] = w[5 + k] << 1 | b;
			}
		}
	}
	send_message(0x51, w, 56);
}
