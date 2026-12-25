/* SPDX-License-Identifier: MIT */
#include "seek.h"
#include "look.h"
#include "num.h"
#include "radio.h"
#include "when.h"

#ifndef TRACE
#define TRACE 0
#endif

#define NWIDE 4					/* wide searches at once, of two records each: one covers half of the code */
#define NSLOTS 22				/* records for narrow searches; they use the memory of the wide ones, which end when the time is known */
#define NJOBS 10
#define PARTS 8					/* records side by side for one satellite */
#define WIDE_REC(i) (TRACK_RECS + (i))
#define WIDE_AT(i) (CORR_FREE + TRACK_BUF * TRACK_RECS + WIDE_BUF * (i))
#define SLOT_REC(i) (TRACK_RECS + 2 * NWIDE + (i))
#define SLOT_AT(i) (CORR_FREE + TRACK_BUF * TRACK_RECS + NARROW_BUF * (i))
_Static_assert(SLOT_REC(NSLOTS) <= RECORDS && SLOT_AT(NSLOTS) <= 0x2c000 && WIDE_AT(2 * NWIDE) <= 0x2c000, "too many records");
#define SUMS_SHORT 120				/* sums of 7 ms in a wide search: many frequencies */
#define SUMS_LONG 360				/* only one frequency left: 2.5 s */

u32 seek_wide, seek_narrow, seek_hits, seek_cancelled, seek_lost;
static struct { u8 num; u32 f; u64 start; u32 since, sums, need; } wide[NWIDE];
static struct { u8 num, parts, slot[PARTS]; u32 f, since, bits; u64 start; s32 base; } job[NJOBS];
static u8 busy[NSLOTS];
u32 seek_busy;					/* records in use */
static u32 turn;

static u32 followed(void)
{
	u32 n = 0;

	for (u32 i = 0; i < NCH; i++)
		n += !!ch[i].num;
	return n;
}

static u32 used_slots(void)			/* the narrow searches share the memory with the wide ones */
{
	u32 n = 0;

	for (u32 k = 0; k < NSLOTS; k++)
		n += busy[k];
	return n;
}

/* ---- wide ---- */
static void wide_stop(u32 i)
{
	corr_stop(WIDE_REC(2 * i));
	corr_stop(WIDE_REC(2 * i + 1));
	wide[i].num = 0;
}
static void wide_step(u32 i)
{
	struct hit h[2];
	u32 q[2], k;
	int d0 = corr_done(WIDE_REC(2 * i)), d1 = corr_done(WIDE_REC(2 * i + 1));
	u32 num = wide[i].num;

	if ((!d0 || !d1) && ticks() - wide[i].since < wide[i].sums * 230 + 10000)
		return;
	wide_stop(i);
	seek_wide++;
	seek_lost += d0 < 0 || d1 < 0;
	q[0] = d0 > 0 ? corr_best(WIDE_AT(2 * i), &h[0]) : 0;
	q[1] = d1 > 0 ? corr_best(WIDE_AT(2 * i + 1), &h[1]) : 0;
	k = q[1] > q[0];
	if (q[k] < wide[i].need || chan_find(num))
		return;
	seek_hits++;
	say("G%u: %u percent, %d Hz, half %d", num, q[k], (s32)(wide[i].f - sig_if[GPS]) / 2099 + h[k].df, h[k].half);
	chan_start(num, wide[i].f + (u32)(h[k].df * 2099), wide[i].start + (u64)(s64)(h[k].half * (CHIP / 2) + CHIP / 6) + 512 * CHIP * k, -1);
}
static int wide_next(u32 i)
{
	for (u32 n = 0; n < naim; n++) {
		struct aim *a = &aim[turn++ % naim];
		s32 unc = (s32)a->unc, steps, f;
		u32 used = 0;

		if (sig_sys(a->num) != GPS || chan_find(a->num))
			continue;
		for (u32 m = 0; m < NWIDE; m++)
			used |= wide[m].num == a->num;
		if (used && unc < 700 * 2099)
			continue;
		steps = unc / (700 * 2099) + (unc % (700 * 2099) > 300 * 2099);
		f = (a->step & 1 ? -1 : 1) * ((a->step + 1) / 2) * 700 * 2099;
		if (++a->step > 2 * steps)
			a->step = 0;
		wide[i].num = a->num;
		wide[i].f = a->f + (u32)f;
		wide[i].sums = steps < 2 ? SUMS_LONG : SUMS_SHORT;
		wide[i].need = steps < 2 ? 127 : 142;
		wide[i].start = now64() + 6 * MS;
		wide[i].since = ticks();
		for (u32 h = 0; h < 2; h++)
			corr_wide(WIDE_REC(2 * i + h), a->num, wide[i].f, (u32)wide[i].start + h * 512 * CHIP, wide[i].sums, WIDE_AT(2 * i + h));
		return 1;
	}
	return 0;
}

/* ---- narrow ---- */
static void job_stop(u32 j)
{
	for (u32 p = 0; p < job[j].parts; p++) {
		corr_stop(SLOT_REC(job[j].slot[p]));
		busy[job[j].slot[p]] = 0;
	}
	job[j].num = 0;
}
static void job_step(u32 j)
{
	u32 num = job[j].num, part = 0;
	struct peak best = { 0 }, q;
	struct aim *a = aim_find(num);
	u64 epoch;

	for (u32 p = 0; p < job[j].parts; p++)
		if (!corr_done(SLOT_REC(job[j].slot[p])) && ticks() - job[j].since < job[j].bits * 656 + 10000)
			return;
	for (u32 p = 0; p < job[j].parts; p++) {
		if (corr_done(SLOT_REC(job[j].slot[p])) < 0) {
			seek_lost++;
			continue;
		}
		narrow_best(num, SLOT_AT(job[j].slot[p]), &q);
		if (q.z > best.z) {
			best = q;
			part = p;
		}
	}
	job_stop(j);
	seek_narrow++;
	epoch = job[j].start + (part * 32 + best.place) * (CHIP / 4);
	if (TRACE)
		say("N G%u: %u.%u sigma, part %u of %u, place %u, %d Hz", num, best.z / 16, best.z % 16 * 10 / 16, part, job[j].parts, best.place, best.df / 2099);
#ifdef PROBE
	{
		struct chan *c = chan_find(num);

		if (c) {				/* where it really is */
			s32 n;
			u64 e = chan_epoch(c, job[j].start + MS, &n);

			while (e > job[j].start + MS / 2)
				e -= periods(c->sys, c->f, 1);
			say("N G%u found %d/16 of a place and %d/16 Hz from the true place, snr %d", num, (s32)(s64)(epoch - e) / (CHIP / 64), (s32)(job[j].f + (u32)best.df - c->f) * 16 / 2099, c->snr);
		}
	}
#endif
	if (a)
		a->fails++;
	if (best.z < (job[j].bits < 100 ? 116 : job[j].bits < 200 ? 104 : 92) || chan_find(num))	/* 6.5 or 5.8 sigma */
		return;
	if (sig_sys(num) != GPS) {				/* the second code hides the frequency: +-37 Hz. The software finds it at this place */
		look_start(num, job[j].f, epoch, job[j].base, 60);
		return;
	}
	seek_hits++;
	say("G%u: %u.%u sigma, %d Hz, %d/4 from the middle", num, best.z / 16, best.z % 16 * 10 / 16, (s32)(job[j].f - sig_if[sig_sys(num)] + (u32)best.df) / 2099, (s32)(part * 32 + best.place) - (s32)job[j].parts * 16);
#ifdef CODETEST
	if (sig_sys(num) != GPS)
		best.df = 0;
#endif
	if (chan_start(num, job[j].f + (u32)best.df, epoch, job[j].base) && a)
		a->fails = 0;
}
static int job_start(struct aim *a, u32 bits)
{
	u32 j, n = 0, half = place_unc / 293 + 2, f;		/* CHIPs to both sides */
	s32 base;
	u64 e;

	for (j = 0; j < NJOBS && job[j].num; j++)
		;
	if (j == NJOBS)
		return 0;
	job[j].parts = (2 * half + 7) / 8;
	if (job[j].parts > PARTS)
		return 0;
	for (u32 s = 0; s < NSLOTS && n < job[j].parts; s++)
		if (!busy[s])
			job[j].slot[n++] = s;
	if (n < job[j].parts)
		return 0;
	e = time_symbol(a, now64() + 5 * MS, &base, &f);
	job[j].num = a->num;
	job[j].f = f;
	job[j].bits = bits;
	job[j].base = base;
	job[j].start = e - job[j].parts * 4 * CHIP;
	job[j].since = ticks();
	for (u32 p = 0; p < n; p++) {
		busy[job[j].slot[p]] = 1;
		corr_narrow(SLOT_REC(job[j].slot[p]), a->num, f, (u32)job[j].start + p * 8 * CHIP, bits, SLOT_AT(job[j].slot[p]));
	}
	return 1;
}

static void look_step(void)
{
	struct found r;
	struct aim *a;

	if (!look_run(&r))
		return;
	seek_narrow++;
	a = aim_find(r.num);
	if (a)
		a->fails++;
	if (TRACE)
		say("L G%u: %u.%u sigma, %d Hz", r.num, r.z / 16, r.z % 16 * 10 / 16, (s32)(r.f - sig_if[sig_sys(r.num)]) / 2099);
	if (r.z < 96 || chan_find(r.num))		/* 6 sigma */
		return;
	seek_hits++;
	say("G%u: %u.%u sigma, %d Hz, by software", r.num, r.z / 16, r.z % 16 * 10 / 16, (s32)(r.f - sig_if[sig_sys(r.num)]) / 2099);
	if (chan_start(r.num, r.f, r.epoch, r.base) && a)
		a->fails = 0;
}
static int look_next(struct aim *a)
{
	s32 base, parts = (s32)(2 * (place_unc / 293 + 2) + LOOK_CHIPS - 1) / LOOK_CHIPS, side;
	u32 f;
	u64 e;

	if (look_busy(a->num))
		return 0;
	e = time_symbol(a, now64() + 5 * MS, &base, &f);
	side = (s32)(a->fails % (u32)parts);		/* one part after the other, from the middle: 0, 1, -1, 2 ... */
	side = side & 1 ? (side + 1) / 2 : -side / 2;
	return look_start(a->num, f, e + (u64)((s64)side * LOOK_CHIPS * CHIP), base, a->fails / (u32)parts % 2 ? 200 : 100);
}

void seek_run(void)
{
	static u32 next, since;
	u32 i = next++, n = followed(), used = 0, known = 0;

	seek_busy = 0;
	for (u32 k = 0; k < NSLOTS; k++)
		seek_busy += busy[k];
	for (u32 k = 0; k < NWIDE; k++)
		seek_busy += wide[k].num ? 2 : 0;
	/* The engine must keep up: the samples stay for 20 ms only. Following satellites comes first */
	if (!n)
		chan_lag = 0;
	if (i % NWIDE < NWIDE && wide[i % NWIDE].num) {
		if (chan_lag > 12 * 16) {
			wide_stop(i % NWIDE);
			seek_cancelled++;
			chan_lag -= 4 * 16;		/* wait for the effect */
			return;
		}
		wide_step(i % NWIDE);
	}
	if (job[i % NJOBS].num)
		job_step(i % NJOBS);
	look_step();
	/* A channel keeps the delay it once got. When everything is quiet, those that know their time begin again, one after the other */
	if (!seek_busy && ticks() - since > 1600)
		for (u32 k = 0; k < NCH; k++)
			if (ch[k].num && ch[k].sure && ch[k].late > 9 * 16) {
				since = ticks();
				if (TRACE)
					say("R G%u: late %d, p %d", ch[k].num, ch[k].late, ch[k].p);
				chan_restart(&ch[k]);
				chan_lag = 0;
				break;
			}
	if (!naim || n == NCH || chan_lag > 8 * 16)
		return;
	for (u32 k = 0; k < naim; k++)			/* with too few predictions (no orbits yet) the wide search has to go on */
		known += aim[k].known;
	if (time_known && place_unc < 60000 && known >= 6) {
		struct aim *a = &aim[turn++ % naim];

		for (u32 k = 0; k < NWIDE; k++)
			if (wide[k].num) {
				wide_stop(k);
				since = ticks() + 3277;		/* the engine may still write there */
			}
		/* one after the other, so that the load shows */
		for (u32 k = 0; k < NSLOTS; k++)
			used += busy[k];
		if (used >= NSLOTS * 3 / 4 || (s32)(ticks() - since) < 1000)
			return;

#ifdef PROBE
		if (!a->known || (chan_find(a->num) && chan_find(a->num)->windows < 10) || ticks() - a->tried < 32768 * 3)
			return;
#else
		if (!a->known || chan_find(a->num) || look_busy(a->num) || ticks() - a->tried < 32768 * 3)
			return;
#endif
		if (sig_sys(a->num) != GPS && place_unc < 2000 ? look_next(a) : job_start(a, a->fails % 4 == 3 ? 250 : place_unc > 2000 && !a->fails ? 50 : 100))
			a->tried = since = ticks();
	} else if (!wide[i % NWIDE].num && !used_slots() && i % NWIDE < (n < 4 ? NWIDE : 2)) {
		wide_next(i % NWIDE);
	}
}
