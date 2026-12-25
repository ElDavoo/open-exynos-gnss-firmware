/* SPDX-License-Identifier: MIT */
#ifndef RADIO_H
#define RADIO_H
#include "kfw.h"
u32 ticks(void);			/* 32768 Hz */
void wait_ticks(u32 n);
void crystal_on(void);
void radio_off(void);
void clocks_on(void);
void speedy_open(void);
int radio_power(void);			/* everything above, in the right order; 0: ok */
int host_wake(void);
void host_release(void);
/* The same without waiting, to be called again and again: open = 1 asks for the shared memory, 0 gives it back. True: done */
int host_access(int open);			/* opens the way to the shared memory; 0: ok */
int radio_read(u32 reg, u32 *val);	/* 0: ok */
int radio_write(u32 reg, u32 val);
#endif
