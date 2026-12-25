/* SPDX-License-Identifier: MIT */
#ifndef FRONT_H
#define FRONT_H
#include "kfw.h"
struct front { u32 version, middle, bad; };
int front_start(struct front *f);		/* 0: ok */
/* The samples of all three systems into rings of 20 ms in the sample memory, for the correlation engine */
#define RINGS_AT 0x2c000
void samples_all(void);
void samples_on(u32 system);
u32 samples_block(u32 system);			/* the block of 1 KB being written */
u32 samples_raw(u32 system);
u32 samples_ring(void);				/* blocks in the ring */
void samples_copy(u32 block, u32 to);
#endif
