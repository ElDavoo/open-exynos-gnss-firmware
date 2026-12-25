/* SPDX-License-Identifier: MIT */
#include "num.h"

/* angle of (x, y) in 1/65536 turn */
s32 angle(s64 x, s64 y)
{
	u64 ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
	s32 r, a;

	while ((ax | ay) >> 15) {
		ax >>= 1;
		ay >>= 1;
	}
	if (!(ax | ay))
		return 0;
	if (ay <= ax) {
		r = (s32)(((u32)ay << 15) / (u32)ax);
		a = 0;
	} else {
		r = (s32)(((u32)ax << 15) / (u32)ay);
		a = 1;
	}
	/* atan(r) / 2 pi = r / 8 + 0.0435 r (1 - r) */
	r = (r >> 2) + ((r * 1425 >> 15) * (32768 - r) >> 14);
	if (a)
		r = 16384 - r;
	if (x < 0)
		r = 32768 - r;
	return y < 0 ? -r : r;
}
u32 isqrt(u32 v)
{
	u32 r = 0;

	for (u32 b = 1u << 30; b; b >>= 2) {
		if (v >= r + b) {
			v -= r + b;
			r = r >> 1 | b;
		} else {
			r >>= 1;
		}
	}
	return r;
}
/* 100 log10(v / 256) */
s32 centibel(u32 v)
{
	s32 l = 0;

	if (!v)
		return -300;
	while (v >= 512) {
		v = (v + 1) >> 1;
		l += 30103;
	}
	while (v < 256) {
		v <<= 1;
		l -= 30103;
	}
	v -= 256;				/* log2(1 + x) = x + 0.345 x (1 - x) */
	return (l + (s32)(v * 30103 + (88 * v * (256 - v) >> 8) * 118) / 256) / 1000;
}
