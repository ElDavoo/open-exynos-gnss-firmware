/* SPDX-License-Identifier: MIT */
#ifndef NUM_H
#define NUM_H
#include "kfw.h"
s32 angle(s64 x, s64 y);			/* of (x, y), in 1/65536 turn */
u32 isqrt(u32 v);
s32 centibel(u32 v);				/* 100 log10(v / 256) */
#endif
