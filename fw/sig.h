/* SPDX-License-Identifier: MIT */
/* The signals: GPS L1 C/A, GLONASS L1OF, BeiDou B1I. Satellites have the numbers of the host protocol (PROTOCOL.md of open-exynos-gnss) */
#ifndef SIG_H
#define SIG_H
#include "kfw.h"
enum { GPS, GLO, BDS };
#define NUM_GLO0 77				/* GLONASS: frequency channel + 77 */
#define NUM_BDS 138				/* BeiDou: number + 138; 176 to 201 (C38 to C63) are ours */
#define NUM_QZS 210				/* QZSS: 211 to 220 are the codes 193 to 202 */
u32 sig_sys(u32 num);
void sig_code(u32 num, u32 *w28, u32 *w2c);	/* start values of the code generators, and the frequency of a GLONASS channel */
/* the signs of the 20 periods of a data symbol, bit n: period n is inverted. GLONASS: the second half; BeiDou: its second code 00000100110101001110 */
extern const u32 sig_pattern[3];
extern const u32 sig_if[3];			/* frequency word of a satellite that does not move, with a perfect clock */
extern const s32 sig_off[3];			/* ours minus the main processor's */
extern const u16 sig_rate[3];			/* longer code period, in 2^-32 of 1/128 tick, for each unit of frequency more */
#endif
