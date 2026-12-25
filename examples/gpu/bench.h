/* bench.h - shared by all the GPU examples: one YUYV frame in, one RGBA frame out.
 *
 * The conversion is BT.601, limited range, with integers only. Each API must
 * therefore give exactly the same bytes as the CPU reference below.
 */
#ifndef BENCH_H
#define BENCH_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { W = 1920, H = 1080, IN_SIZE = W * H * 2, OUT_SIZE = W * H * 4, RUNS = 50 };

static inline double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static inline uint8_t clamp8(int v)
{
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

static inline uint32_t yuv_to_rgba(int y, int u, int v)
{
	int c = 298 * (y - 16) + 128, d = u - 128, e = v - 128;

	return clamp8((c + 409 * e) >> 8) | clamp8((c - 100 * d - 208 * e) >> 8) << 8 |
	       clamp8((c + 516 * d) >> 8) << 16 | 0xff000000u;
}

/* One YUYV group is 4 bytes, Y0 U Y1 V, for two pixels. */
static inline void convert_lines(const uint8_t *in, uint32_t *out, int first, int last)
{
	for (int i = first * W / 2; i < last * W / 2; i++) {
		const uint8_t *p = in + i * 4;

		out[i * 2] = yuv_to_rgba(p[0], p[1], p[3]);
		out[i * 2 + 1] = yuv_to_rgba(p[2], p[1], p[3]);
	}
}

static inline uint8_t *make_frame(void)		/* noise: every code appears */
{
	uint8_t *p = malloc(IN_SIZE);
	uint32_t s = 2463534242u;

	for (int i = 0; p && i < IN_SIZE; i++) {
		s ^= s << 13, s ^= s >> 17, s ^= s << 5;
		p[i] = s >> 8;
	}
	return p ? p : (perror("malloc"), exit(1), p);
}

/* Compare with the CPU and print one line of the result table. */
static inline int report(const char *name, const uint8_t *in, const void *out, double all_ms, double run_ms)
{
	uint32_t *ref = malloc(OUT_SIZE);

	convert_lines(in, ref, 0, H);
	int same = !memcmp(ref, out, OUT_SIZE);

	printf("| %s | %.2f | %.2f | %s |\n", name, all_ms, run_ms, same ? "yes" : "NO");
	free(ref);
	return !same;
}
#endif
