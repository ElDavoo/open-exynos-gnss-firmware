/* SPDX-License-Identifier: MIT */
/* Bare access to the GNSS core of the Exynos 7870 through /dev/gnss_ipc, for research. Stop the GPS service first.
 * kep reset | cmd FLAGS CMD P1 P2 | peek ADDR WORDS FILE | run IMAGE SECONDS [FILE] | shm OFFSET SIZE FILE
 * | stream IMAGE SECONDS FILE: samples from fw/stream.c without a gap */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
struct load { uint32_t size, offset; uint64_t data; };
struct bcmd { uint16_t flags, cmd; uint32_t p1, p2, ret; };
static int fd;
static int cmd(int flags, int c, uint32_t p1, uint32_t p2, uint32_t *ret)
{
	struct bcmd b = { flags, c, p1, p2, 0 };
	int r = ioctl(fd, _IO('K', 3), &b);

	if (r) fprintf(stderr, "command %#x(%#x): %s\n", c, p1, strerror(errno));
	if (ret) *ret = b.ret;
	return r;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int c, char **v)
{
	uint32_t r;

	fd = open("/dev/gnss_ipc", O_RDWR);
	if (fd < 0 || c < 2) { perror("gnss_ipc"); return 1; }
#define N(i) strtoul(v[i], 0, 0)
	if (!strcmp(v[1], "reset")) { printf("%d\n", ioctl(fd, _IO('K', 0), 0)); return 0; }
	if (!strcmp(v[1], "shm")) {
		uint32_t n = N(3); void *b = malloc(n); struct load f = { n, N(2), (uintptr_t)b };
		FILE *o;
		if (ioctl(fd, _IO('K', 4), &f)) { perror("read"); return 1; }
		o = fopen(v[4], "wb"); fwrite(b, 1, n, o); fclose(o); return 0;
	}
	ioctl(fd, _IO('K', 0), 0); usleep(30000);
	if (cmd(0, 0x21, 0, 0, &r)) return 1;
	printf("0x21: %#x\n", r);
	if (cmd(0, 0x22, 0, 0, &r)) return 1;
	printf("0x22: %#x\n", r);
	if (!strcmp(v[1], "cmd")) { if (!cmd(N(2), N(3), N(4), N(5), &r)) printf("%#x\n", r); }
	if (!strcmp(v[1], "peek")) {
		uint32_t a = N(2), n = N(3), bad = 0; FILE *o = fopen(v[4], "wb"); double t = now();
		for (uint32_t i = 0; i < n; i++) {
			r = 0xdeadbeef;
			if (cmd(0, 5, a + 4 * i, 0, &r)) { bad++; break; }
			fwrite(&r, 4, 1, o);
		}
		fclose(o); printf("%u words in %.1f s, %u errors, last %#x\n", n, now() - t, bad, r);
	}
	if (!strcmp(v[1], "run")) {
		uint8_t *b = calloc(1, 1 << 21); FILE *i = fopen(v[2], "rb"); size_t n = fread(b, 1, 1 << 21, i), got = 0;
		struct load l = { n, 0, (uintptr_t)b }; double t = now(); FILE *o = c > 4 ? fopen(v[4], "wb") : NULL;
		if (ioctl(fd, _IO('K', 1), &l)) { perror("load"); return 1; }
		cmd(4, 1, 0x50000000, n, NULL);
		while (now() - t < atof(v[3])) {
			struct pollfd p = { fd, POLLIN, 0 }; ssize_t k;
			poll(&p, 1, 200);
			while ((k = read(fd, b, 4096)) > 0) {
				if (!got) printf("first data after %.3f s\n", now() - t);
				got += k;
				if (o) fwrite(b, 1, k, o);
				if (got < 400) { for (int q = 0; q < k && q < 64; q++) printf("%02x", b[q]); puts(""); }
			}
		}
		printf("%zu bytes received\n", got); if (o) fclose(o);
	}
	if (!strcmp(v[1], "stream")) {
		enum { HEAD = 0xff000, RING = 0x100000, BLOCKS = 1024, B = 1024 };
		static uint8_t b[1 << 20]; FILE *i = fopen(v[2], "rb"), *o = fopen(v[4], "wb"); size_t n = fread(b, 1, sizeof(b), i);
		struct load l = { n, 0, (uintptr_t)b }; uint32_t h[4] = { 0 }, at = 0, most = 0; double t, t0, busy = 0;
		size_t cap = (size_t)(atof(v[3]) + 2) * 4400 * B, fill = 0; uint8_t *all = malloc(cap); memset(all, 1, cap);
		static uint32_t zero[4]; struct load z = { sizeof(zero), HEAD, (uintptr_t)zero };
		if (ioctl(fd, _IO('K', 1), &l) || ioctl(fd, _IO('K', 1), &z)) { perror("load"); return 1; }
		cmd(4, 1, 0x50000000, n, NULL); t = t0 = now();
		while (now() - t < atof(v[3])) {
			struct load r = { sizeof(h), HEAD, (uintptr_t)h };
			if (ioctl(fd, _IO('K', 4), &r)) { perror("read"); return 1; }
			if (h[0] != 0x4d415453) { if (now() - t0 > 5) { puts("no stream"); break; } t = now(); usleep(20000); continue; }
			if (fill + (h[1] - at) * B > cap) break;
			if (h[1] - at > most) most = h[1] - at;
			if (h[1] - at > BLOCKS - 24) { printf("lost %u blocks\n", h[1] - at); at = h[1]; }
			while (at != h[1]) {
				uint32_t k = h[1] - at, f = at % BLOCKS; if (k > BLOCKS - f) k = BLOCKS - f;
				struct load d = { k * B, RING + f * B, (uintptr_t)(all + fill) }; double q = now();
				if (fill + k * B > cap) break;
				if (ioctl(fd, _IO('K', 4), &d)) { perror("read"); return 1; }
				busy += now() - q; fill += k * B; at += k;
			}
			usleep(20000);
		}
		printf("%u blocks, at most %u waiting, firmware %u behind, %.1f s, reading %.1f %% of one processor\n", at, most, h[2], now() - t, 100 * busy / (now() - t));
		fwrite(all, 1, fill, o); fclose(o);
	}
	ioctl(fd, _IO('K', 0), 0);
	return 0;
}
