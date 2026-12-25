/* SPDX-License-Identifier: MIT */
/*
 * Search for GLONASS and BeiDou satellites whose time is known, by software: the engine delivers sums of 1 ms at 40 places, the second code is
 * taken away here, and 20 ms are added up in phase at 7 frequencies. The engine's own narrow search cannot take the second code away: with
 * BeiDou it only sees 7 % of the energy, with GLONASS half of it
 */
#ifndef LOOK_H
#define LOOK_H
#include "chan.h"
#define LOOK_CHIPS 8				/* what one of them covers, with some overlap */
int look_start(u32 num, u32 f, u64 epoch, s32 base, u32 symbols);	/* 0: none free */
int look_busy(u32 num);				/* 0: any */
struct found { u32 num, z, f; u64 epoch; s32 base; };	/* z: 1/16 sigma */
int look_run(struct found *r);			/* as often as possible; 1: one is finished */
#endif
