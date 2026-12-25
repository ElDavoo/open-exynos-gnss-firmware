/* SPDX-License-Identifier: MIT */
/* the Cortex-M0+ cannot divide */
#include "kfw.h"

u64 udivmod(u32 n, u32 d)
{
	u32 q = 0, r = 0;

	for (int i = 31; i >= 0; i--) {
		r = r << 1 | (n >> i & 1);
		if (r >= d) {
			r -= d;
			q |= 1u << i;
		}
	}
	return (u64)r << 32 | q;
}
u32 __aeabi_uidiv(u32 n, u32 d) { return (u32)udivmod(n, d); }
u64 __aeabi_uidivmod(u32 n, u32 d) { return udivmod(n, d); }
s32 __aeabi_idiv(s32 n, s32 d)
{
	u32 q = (u32)udivmod(n < 0 ? -(u32)n : (u32)n, d < 0 ? -(u32)d : (u32)d);

	return (n < 0) != (d < 0) ? -(s32)q : (s32)q;
}
u64 __aeabi_idivmod(s32 n, s32 d)
{
	s32 q = __aeabi_idiv(n, d);

	return (u64)(u32)(n - q * d) << 32 | (u32)q;
}

/* 64 bit arithmetic for the compiler */
u64 __aeabi_llsl(u64 v, int n)
{
	u32 l = (u32)v, h = (u32)(v >> 32);

	if (n >= 32)
		return (u64)(l << (n - 32)) << 32;
	return n ? (u64)(h << n | l >> (32 - n)) << 32 | l << n : v;
}
u64 __aeabi_llsr(u64 v, int n)
{
	u32 l = (u32)v, h = (u32)(v >> 32);

	if (n >= 32)
		return h >> (n - 32);
	return n ? (u64)(h >> n) << 32 | (l >> n | h << (32 - n)) : v;
}
long long __aeabi_lasr(long long v, int n)
{
	u32 l = (u32)v;
	s32 h = (s32)(v >> 32);

	if (n >= 32)
		return (long long)(h >> (n > 63 ? 31 : n - 32));
	return n ? (long long)((u64)(u32)(h >> n) << 32 | (l >> n | (u32)h << (32 - n))) : v;
}
u64 __aeabi_lmul(u64 a, u64 b)
{
	u32 al = (u32)a, bl = (u32)b, x = al & 0xffff, y = al >> 16, u = bl & 0xffff, w = bl >> 16;
	u32 lo = x * u, m1 = y * u, m2 = x * w, hi = y * w, t = (lo >> 16) + (m1 & 0xffff) + (m2 & 0xffff);

	hi += (m1 >> 16) + (m2 >> 16) + (t >> 16) + al * (u32)(b >> 32) + (u32)(a >> 32) * bl;
	return (u64)hi << 32 | (t << 16 | (lo & 0xffff));
}
u64 udiv64(u64 n, u64 d)
{
	u64 q = 0, r = 0;

	for (int i = 63; i >= 0; i--) {
		r = r << 1 | (n >> i & 1);
		if (r >= d) {
			r -= d;
			q |= 1ull << i;
		}
	}
	return q;
}
long long sdiv64(long long n, long long d)
{
	u64 q = udiv64(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d);

	return (n < 0) != (d < 0) ? -(long long)q : (long long)q;
}
