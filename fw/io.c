/* SPDX-License-Identifier: MIT */
#include "kfw.h"

void *memcpy(void *d, const void *s, size_t n)
{
	volatile u8 *p = d;
	const u8 *q = s;

	while (n--)
		*p++ = *q++;
	return d;
}
void *memset(void *d, int c, size_t n)
{
	volatile u8 *p = d;

	while (n--)
		*p++ = c;
	return d;
}

static void put(u32 *at, const void *d, u32 n)
{
	const u8 *p = d;

	while (n--) {
		*(volatile u8 *)(RING_OUT + *at) = *p++;
		*at = (*at + 1) & (RING_SIZE - 1);
	}
}

/* The shared memory is only within reach while the main processor's side has been asked for. Messages wait here meanwhile */
int io_closed;
u32 io_lost, io_most;				/* messages without room; the most words that waited */
static u32 queue[1600], queued;			/* words: mid | length << 16, data */
static u32 sent;
/* sends what fits; true if nothing is left. */
int io_flush(void)
{
	while (sent < queued) {
		u32 len = queue[sent] >> 16;

		if (send_message((u16)queue[sent], queue + sent + 1, len) < 0)
			return 0;
		sent += 1 + ((len + 3) >> 2);
	}
	queued = sent = 0;
	return 1;
}
int send_message(u16 mid, const void *data, u32 len)
{
	static u16 seq;
	static u8 channel_seq;
	u32 head, used, betp = len + 10;

	if (io_closed) {
		if (queued + 1 + ((len + 3) >> 2) > sizeof(queue) / 4) {
			io_lost++;
			return -1;
		}
		queue[queued] = mid | len << 16;
		memcpy(queue + queued + 1, data, len);
		queued += 1 + ((len + 3) >> 2);
		if (queued > io_most)
			io_most = queued;
		return 0;
	}
	head = MBOX_WORD(W_RX_HEAD);
	used = (head - MBOX_WORD(W_RX_TAIL)) & (RING_SIZE - 1);
	{
	u8 link[12] = { 0xcd, 0xab, seq, seq >> 8, 0x00, 0xc0, betp + 12, (betp + 12) >> 8, 0, channel_seq };
	u8 h[8] = { 0xa0, 0xa3, len, len >> 8, 5, 0, mid, mid >> 8 };

	if (used + betp + 32 > RING_SIZE)
		return -1;
	put(&head, link, 12);
	put(&head, h, 8);
	put(&head, data, len);
	put(&head, "\xb0\xb3\0\0", 2 + (-betp & 3));
	seq++;
	channel_seq++;
	__asm__ volatile("dmb");
	MBOX_WORD(W_RX_HEAD) = head;
	MBOX_RING = 1u << (16 + 2);
	}
	return 0;
}

int receive_message(u16 *mid, u8 *data, u32 cap)
{
	u32 head = MBOX_WORD(W_TX_HEAD), tail = MBOX_WORD(W_TX_TAIL), i, n, total;
	u8 h[20];

#define IN(k) (*(volatile u8 *)(RING_IN + ((tail + (k)) & (RING_SIZE - 1))))
	if (((head - tail) & (RING_SIZE - 1)) < 32)
		return -1;
	for (i = 0; i < 20; i++)
		h[i] = IN(i);
	total = h[6] | h[7] << 8;
	n = h[14] | h[15] << 8;
	*mid = h[18] | h[19] << 8;
	if (h[0] != 0xcd || h[1] != 0xab || total < 22 || n > cap) {
		MBOX_WORD(W_TX_TAIL) = head;		/* lost: start again */
		return -1;
	}
	for (i = 0; i < n; i++)
		data[i] = IN(20 + i);
	MBOX_WORD(W_TX_TAIL) = (tail + ((total + 3) & ~3u)) & (RING_SIZE - 1);
	return n;
}

void say(const char *f, ...)
{
	static u8 b[200];
	u32 n = 16;
	va_list a;

	va_start(a, f);
	for (; *f && n < sizeof(b) - 14; f++) {
		char t[12];
		u32 v, k = 0, base = 10;

		if (*f != '%') {
			b[n++] = *f;
			continue;
		}
		if (*++f == '%') {
			b[n++] = '%';
			continue;
		}
		if (*f == 's') {
			const char *s = va_arg(a, const char *);

			while (*s && n < sizeof(b) - 1)
				b[n++] = *s++;
			continue;
		}
		v = va_arg(a, u32);
		if (*f == 'd' && (s32)v < 0) {
			b[n++] = '-';
			v = -v;
		}
		if (*f == 'x')
			base = 16;
		do
			t[k++] = "0123456789abcdef"[v % base];
		while (v /= base);
		while (k)
			b[n++] = t[--k];
	}
	va_end(a);
	send_message(0x3e, b, n);
}
/* names the compiler uses */
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
