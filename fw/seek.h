/* SPDX-License-Identifier: MIT */
/* Looks for satellites: wide searches for GPS as long as the time is unknown, narrow and more sensitive ones after that */
#ifndef SEEK_H
#define SEEK_H
#include "kfw.h"
void seek_run(void);				/* as often as possible */
extern u32 seek_wide, seek_narrow, seek_hits, seek_cancelled, seek_lost, seek_busy;
#endif
