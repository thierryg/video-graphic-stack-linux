/* yuv-cpu.c - the reference: scalar, vector (SIMD) and threads.
 *   cc -O3 -Wall -Wextra -o yuv-cpu yuv-cpu.c -pthread
 */
#include "bench.h"
#include <pthread.h>
#include <unistd.h>

__attribute__((noinline, optimize("no-tree-vectorize"))) static void scalar(const uint8_t *in, uint32_t *out)
{
	convert_lines(in, out, 0, H);
}

/* The same C code: the compiler writes the vector instructions. */
#if defined(__x86_64__)
__attribute__((noinline, target("avx2")))
#else
__attribute__((noinline))
#endif
static void vector(const uint8_t *restrict in, uint32_t *restrict out, int first, int last)
{
	for (int i = first * W / 2; i < last * W / 2; i++) {
		int d = in[i * 4 + 1] - 128, e = in[i * 4 + 3] - 128;
		int a = 298 * (in[i * 4] - 16) + 128, b = 298 * (in[i * 4 + 2] - 16) + 128;
		int r = 409 * e, g = -100 * d - 208 * e, l = 516 * d;

		out[i * 2] = clamp8((a + r) >> 8) | clamp8((a + g) >> 8) << 8 | clamp8((a + l) >> 8) << 16 | 0xff000000u;
		out[i * 2 + 1] = clamp8((b + r) >> 8) | clamp8((b + g) >> 8) << 8 | clamp8((b + l) >> 8) << 16 | 0xff000000u;
	}
}

struct job { const uint8_t *in; uint32_t *out; int first, last; };

static void *worker(void *arg)
{
	struct job *j = arg;

	vector(j->in, j->out, j->first, j->last);
	return NULL;
}

static void threads(const uint8_t *in, uint32_t *out)
{
	enum { N = 4 };
	pthread_t t[N];
	struct job j[N];

	for (int i = 0; i < N; i++) {
		j[i] = (struct job){ in, out, H * i / N, H * (i + 1) / N };
		if (pthread_create(&t[i], NULL, worker, &j[i]))
			exit(1);
	}
	for (int i = 0; i < N; i++)
		pthread_join(t[i], NULL);
}

int main(void)
{
	uint8_t *in = make_frame();
	uint32_t *out = malloc(OUT_SIZE);
	int bad = 0;

#if defined(__x86_64__)
	if (!__builtin_cpu_supports("avx2"))
		return fputs("this program needs AVX2\n", stderr), 1;
#endif
	for (int method = 0; method < 3; method++) {
		static const char *const names[] = { "CPU, scalar", "CPU, vector", "CPU, vector, 4 threads" };

		memset(out, 0, OUT_SIZE);	/* touch the pages before the measurement */
		double t = now_ms();

		for (int i = 0; i < RUNS; i++) {
			if (method == 0)
				scalar(in, out);
			else if (method == 1)
				vector(in, out, 0, H);
			else
				threads(in, out);
		}
		t = (now_ms() - t) / RUNS;
		bad |= report(names[method], in, out, t, t);
	}
	return bad;
}
