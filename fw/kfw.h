/* SPDX-License-Identifier: MIT */
/* Open firmware for the K140 GNSS core (Cortex-M0+): the hardware as far as known */
#ifndef KFW_H
#define KFW_H
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int8_t s8; typedef int16_t s16; typedef int64_t s64;
#define REG(a) (*(volatile u32 *)(a))

/* mailbox, shared with the main processor */
#define MBOX 0x40570000u
#define MBOX_RING REG(MBOX + 0x08)		/* bit 16 + n: interrupt n at the main processor */
#define MBOX_WORD(n) REG(MBOX + 0x80 + 4 * (n))
enum { W_RX_HEAD = 10, W_RX_TAIL, W_TX_HEAD, W_TX_TAIL };	/* names of the main processor's driver: rx is what we send */
/* the boot ROM copies the image from here into the core's own memory at 0x00200000 */
#define SHARED 0x50000000u
#define RING_OUT (SHARED + 0x200000)
#define RING_IN (SHARED + 0x300000)
#define RING_SIZE 0x100000u

/* io.c */
int send_message(u16 mid, const void *data, u32 len);	/* waits in a queue while io_closed */
extern int io_closed;
extern u32 io_lost, io_most;
int io_flush(void);
int receive_message(u16 *mid, u8 *data, u32 cap);	/* length, or -1: nothing there */
void say(const char *fmt, ...);				/* %u %d %x %s, to the log of the main processor */
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
/* div.c */
u64 udiv64(u64 n, u64 d);
s64 sdiv64(s64 n, s64 d);
#endif
