/* SPDX-License-Identifier: MIT */
/*
 * Records the hardware accesses of the vendor's firmware. build.py adds 1 to the hardware addresses in its literal pools, so
 * that every access is unaligned and faults. This handler does the access correctly, writes it down and goes on.
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#define REG(a) (*(volatile u32 *)(a))
#define LOG 0x50100000u
#ifdef CHANMEM
#define MAX 0x3ff0u
#else
#define MAX 0xfff0u
#endif
/* The way to the shared memory is closed at times (clock changes): records wait in the core's own memory, above what the vendor's
 * firmware uses, until that has just sent a message itself */
#define BUF ((volatile u32 *)0x00230000u)
#define BUFMAX 2040u
#define BELL 0x40570008u

extern u32 vectors[48];
static u32 have, sent, lost, count;

static void note(u32 pc, u32 addr, u32 val)
{
	volatile u32 *r = BUF + 4 * have;

#ifdef ONLY				/* only writes to addresses ONLY to ONLYEND */
	if (!(addr & 1) || addr < ONLY || addr >= ONLYEND)
		return;
#endif
	if (have && r[-4] == pc && r[-3] == addr && r[-2] == val) {
		r[-1]++;
		return;
	}
	if (have >= BUFMAX) {
		lost++;
		return;
	}
	r[0] = pc;
	r[1] = addr;
	r[2] = val;
	r[3] = (REG(0x80040008) & 0xffff) << 16;
	have++;
}
#ifdef CHANMEM
/* Copies of the channel memory at 0xc0000000 while the vendor's firmware searches and tracks, one every CHANMEM seconds, 0x22000
 * bytes each, in turn at the 5 places from 0x50140000 on. Before each: number, time, engine state */
static u32 last, number, place;
static void channels(void)
{
	u32 t = REG(0x80040008), to = 0x50140000u + 0x24000u * place, i;

	if (t - last < CHANMEM * 32768u)
		return;
	last = t;
	REG(to) = 0;
	REG(to + 4) = t;
	for (i = 0; i < 16; i++) {
		REG(to + 0x40 + 4 * i) = REG(0xa0000800 + 4 * i);
		REG(to + 0x80 + 4 * i) = REG(0xa00101c0 + 4 * i);
	}
	for (i = 0; i < 0x22000; i += 4)
		REG(to + 0x100 + i) = REG(0xc0000000u + i);
	for (i = 0; i < 0x1e00; i += 4)		/* the software's own channel table and what follows */
		REG(to + 0x22100 + i) = REG(0x60001e00u + i);
	REG(to) = ++number;
	place = place == 4 ? 0 : place + 1;
}
#endif
static void flush(void)
{
	u32 i, k;

	for (i = 0; i < have && sent < MAX; i++) {
		sent++;
		for (k = 0; k < 4; k++)
			REG(LOG + 16 * sent + 4 * k) = BUF[4 * i + k];
	}
	have = 0;
	REG(LOG) = sent;
	REG(LOG + 12) = lost;
#ifdef CHANMEM
	channels();
#endif
}

#ifdef SNAPSHOT
#ifndef SNAPADDR
#define SNAPADDR 0xa0020014
#endif
#ifndef SNAPSTORE
#define SNAPSTORE 1
#endif
#ifndef SNAPFROM
#define SNAPFROM 0x80010000, 0x80010080, 0xa0030000, 0xa0030080, 0xa0050000, 0xa0050080, 0xa0010000, 0xa0010080, 0xa0010100, 0xa0010180, 0xa0010400
#endif
/* all system registers at the n-th radio command, as records with pc 0 */
static void snapshot(void)
{
	static const u32 from[] = { SNAPFROM };
	u32 i, k;

	if (++count != SNAPSHOT)
		return;
	for (i = 0; i < sizeof(from) / 4; i++)
		for (k = 0; k < 0x80; k += 4)
			note(0, from[i] + k, REG(from[i] + k));
#ifndef SNAPNORADIO
	for (k = 0; k < 0x100; k += 4) {		/* the radio chip's */
		u32 n = 200000;

		REG(0xa0020014) = k << 7 | 0x10000;
		while (!(REG(0xa0020004) & 0x1f) && --n)
			;
		note(0, 0xa0021000 + k, REG(0xa0020010));
		REG(0xa0020004) = 1;
	}
#endif
}
#endif

/* s: r8-r11, r4-r7 as pushed by the entry; f: the frame of the processor. 0: not ours */
u32 fault(u32 *s, u32 *f)
{
	u32 pc = f[6], op = *(u16 *)pc, addr, i;
	u32 *r[8] = { f, f + 1, f + 2, f + 3, s + 4, s + 5, s + 6, s + 7 };
	u32 *rd = r[op & 7], rn = *r[op >> 3 & 7], rm = *r[op >> 6 & 7], imm = op >> 6 & 31, v, top = op >> 11;
	u32 store, size = 4, sign = 0;

	if (top == 0x18 || top == 0x19) {			/* stmia, ldmia */
		u32 *b = r[op >> 8 & 7], a = *b, load = top & 1;

		if (!(a & 1))
			goto unknown;
		for (i = 0; i < 8; i++)
			if (op >> i & 1) {
				if (load) {
					v = REG(a & ~3u);
					*r[i] = v;
				} else {
					v = *r[i];
					REG(a & ~3u) = v;
				}
				note(pc, (a & ~3u) | !load, v);
				a += 4;
			}
		if (!load || !(op >> (op >> 8 & 7) & 1))
			*b = a;
		f[6] = pc + 2;
		return 1;
	}
	switch (top) {
	case 0x0c: store = 1; addr = rn + 4 * imm; break;
	case 0x0d: store = 0; addr = rn + 4 * imm; break;
	case 0x10: store = 1; addr = rn + 2 * imm; size = 2; break;
	case 0x11: store = 0; addr = rn + 2 * imm; size = 2; break;
	case 0x0a: case 0x0b:
		addr = rn + rm;
		switch (op >> 9 & 7) {
		case 0: store = 1; break;
		case 1: store = 1; size = 2; break;
		case 4: store = 0; break;
		case 5: store = 0; size = 2; break;
		case 7: store = 0; size = 2; sign = 1; break;
		default: goto unknown;
		}
		break;
	default: goto unknown;
	}
	if (!(addr & 1))
		goto unknown;
	addr &= ~1u;
#ifdef SNAPSHOT
	if (addr == SNAPADDR && store == SNAPSTORE)
		snapshot();
#endif
	if (size == 4) {
		if (store) {
			v = *rd;
			if (addr == 0xa0020000)			/* a value made from the address itself: (address << 6) */
				v &= ~0x40u;
			REG(addr) = v;
		} else {
			*rd = v = REG(addr);
		}
	} else if (store) {
		v = *rd & 0xffff;
		*(volatile u16 *)addr = v;
	} else {
		v = *(volatile u16 *)addr;
		*rd = v = sign ? (u32)(int)(short)v : v;
	}
	if ((addr & ~4u) == 0x80040008)			/* reading the time */
		;
	else
		note(pc, addr | store | (size == 2 ? 2 : 0), v);
	if (addr == BELL && store)
		flush();
	f[6] = pc + 2;
	return 1;
unknown:
	note(pc, 0xffffffff, op);
	note(f[5], 0xffffffff, *r[op >> 3 & 7]);
	return 0;
}

void setup(void)
{
	u32 i;

	for (i = 0; i < 48; i++)
		vectors[i] = REG(4 * i);
	{
		extern void entry(void);

		vectors[3] = (u32)entry | 1;
	}
	REG(LOG) = 0;
	have = sent = lost = count = 0;		/* nobody else clears the variables */
#ifdef CHANMEM
	last = number = place = 0;
#endif
	REG(0xe000ed08) = (u32)vectors;
}
