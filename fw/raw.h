/* SPDX-License-Identifier: MIT */
#ifndef RAW_H
#define RAW_H
#include "kfw.h"
void raw_want(u32 blocks);	/* so many KB of the samples of GPS into the shared memory, from now on */
int raw_run(void);		/* 1: at work. Has to come at least every 15 ms */
#endif
