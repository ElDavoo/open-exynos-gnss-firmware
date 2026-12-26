/* SPDX-License-Identifier: MIT */
#include "sig.h"

u32 sig_sys(u32 num) { return num < 70 || num > NUM_QZS ? GPS : num < 84 ? GLO : BDS; }		/* QZSS sends the signal of GPS */

/*
 * 96250 Hz, 96244.1 Hz, 96250 Hz * 1561.098 / 1575.42, in units of 16.369 MHz / 2^35: so the main processor counts. Measured, the code fits the
 * carrier best with 5.5, 5.8 and 4.5 Hz more (sdr/rates.py)
 */
const s32 sig_off[3] = { 11460, 12170, 9530 };
const u32 sig_if[3] = { 202035000 + 11460, 202022620 + 12170, 200198330 + 9530 };
/* 2^32 * (1 ms = 2095232) / carrier frequency / 2099.05 */
const u16 sig_rate[3] = { 2721, 2676, 2746 };

/* IS-GPS-200, table 3-Ia: the first 10 chips of each code, octal. The generator G2 starts with these against ones, mirrored */
static const u16 first10[32] = {
	01440, 01620, 01710, 01744, 01133, 01455, 01131, 01454, 01626, 01504, 01642, 01750, 01764, 01772, 01775, 01776,
	01156, 01467, 01633, 01715, 01746, 01763, 01063, 01706, 01743, 01761, 01770, 01774, 01127, 01453, 01625, 01712,
};
/* IS-QZSS-PNT, table 3.2.2-1: the same for the codes 193 to 202 */
static const u16 first10_qzs[10] = { 0727, 0170, 030, 0472, 01237, 0414, 01050, 01630, 0571, 0732 };
/* BeiDou interface document B1I 3.0, table 4-1: the stages of G2 whose sum is the second part of the code, three digits of base 16 */
static const u16 phase[63] = {
	0x13, 0x14, 0x15, 0x16, 0x18, 0x19, 0x1a, 0x1b, 0x27, 0x34, 0x35, 0x36, 0x38, 0x39, 0x3a, 0x3b, 0x45, 0x46, 0x48, 0x49, 0x4a,
	0x4b, 0x56, 0x58, 0x59, 0x5a, 0x5b, 0x68, 0x69, 0x6a, 0x6b, 0x89, 0x8a, 0x8b, 0x9a, 0x9b, 0xab, 0x127, 0x134, 0x136, 0x138, 0x13a,
	0x13b, 0x145, 0x149, 0x156, 0x158, 0x15a, 0x15b, 0x169, 0x189, 0x19a, 0x19b, 0x237, 0x257, 0x279, 0x345, 0x349, 0x356, 0x358, 0x35a, 0x35b, 0x369,
};
const u32 sig_pattern[3] = { 0, 0xffc00, 1u << 5 | 1u << 8 | 1u << 9 | 1u << 11 | 1u << 13 | 1u << 16 | 1u << 17 | 1u << 18 };

void sig_code(u32 num, u32 *w28, u32 *w2c)
{
	u32 sys = sig_sys(num), r = 0;

	*w28 = 0x3ff;
	if (sys == GPS) {
		u32 v = num > NUM_QZS ? first10_qzs[num - NUM_QZS - 1] ^ 0x3ff : num ? first10[num - 1] ^ 0x3ff : 0;

		for (u32 i = 0; i < 10; i++)
			r |= (v >> i & 1) << (9 - i);
		*w2c = 0x3ff | r << 16;
	} else if (sys == GLO) {
		/* the channel's distance as a phase of 34 bits per sample of 8.1845 MHz: -(395656.25 + 562500 k) / 8184500 */
		s64 k = 1582625 + 2250000 * (s64)((s32)num - NUM_GLO0);
		u64 x = udiv64(((k < 0 ? (u64)-k : (u64)k) << 32) + 4092250, 8184500);

		if (k > 0)
			x = -x;
		*w28 |= (u32)(x & 3) << 30;
		*w2c = (u32)(x >> 2);
	} else {
		/* the first 11 chips of the shifted G2, first one in bit 0 */
		u32 g = 0x2aa, t = phase[num - NUM_BDS - 1], tap = 0;	/* stage n in bit 11 - n */

		for (; t; t >>= 4)
			tap |= 1u << (11 - (t & 15));
		for (u32 i = 0; i < 11; i++) {
			u32 x = g & tap, f = g & 0x7cd;

			x ^= x >> 8; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1;
			f ^= f >> 8; f ^= f >> 4; f ^= f >> 2; f ^= f >> 1;
			r |= (x & 1) << i;
			g = g >> 1 | (f & 1) << 10;
		}
		*w2c = 0x2aa | r << 16;
	}
}
