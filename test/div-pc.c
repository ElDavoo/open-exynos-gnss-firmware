/* SPDX-License-Identifier: MIT */
/* 64 bit divisions for the tests on a PC, which divides by itself */
#include "kfw.h"
u64 udiv64(u64 n, u64 d) { return n / d; }
s64 sdiv64(s64 n, s64 d) { return n / d; }
