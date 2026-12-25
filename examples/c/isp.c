/* isp.c - a small software ISP: raw Bayer to RGB, the work that a camera hides.
 *
 *   cc -O3 -Wall -Wextra -o isp isp.c -lm
 *   ./isp test out.ppm                       synthetic scene, prints the quality
 *   ./isp frame.raw 640 480 out.ppm [black]  one RGGB 8-bit frame
 *
 *   v4l2-ctl -d /dev/video0 --set-fmt-video=width=640,height=480,pixelformat=RGGB \
 *            --stream-mmap --stream-count=1 --stream-to=frame.raw
 *
 * Stages: black level, statistics, white balance, demosaicing, color matrix, gamma.
 * Not here: defects, lens shading, noise reduction, sharpening, tone mapping.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int W, H;
enum { R, G, B };

static int color_at(int x, int y)	/* RGGB: R G on even lines, G B on odd lines */
{
	return y & 1 ? (x & 1 ? B : G) : (x & 1 ? G : R);
}

static float at(const float *raw, int x, int y)
{
	/* Mirror at the borders: it keeps the color of the photosite. */
	x = x < 0 ? -x : x >= W ? 2 * W - 2 - x : x;
	y = y < 0 ? -y : y >= H ? 2 * H - 2 - y : y;
	return raw[y * W + x];
}

/* Bilinear demosaicing: average the nearest photosites of each missing color. */
static void demosaic(const float *raw, float *rgb)
{
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			float *p = rgb + 3 * (y * W + x), here = at(raw, x, y);
			float horizontal = (at(raw, x - 1, y) + at(raw, x + 1, y)) / 2;
			float vertical = (at(raw, x, y - 1) + at(raw, x, y + 1)) / 2;
			float diagonal = (at(raw, x - 1, y - 1) + at(raw, x + 1, y - 1) + at(raw, x - 1, y + 1) +
					  at(raw, x + 1, y + 1)) / 4;
			int c = color_at(x, y);

			if (c == G) {		/* the neighbors on a line are R on even lines, B on odd lines */
				p[G] = here;
				p[y & 1 ? B : R] = horizontal;
				p[y & 1 ? R : B] = vertical;
			} else {
				p[c] = here;
				p[G] = (horizontal + vertical) / 2;
				p[c == R ? B : R] = diagonal;
			}
		}
}

static void isp(const uint8_t *in, float black, const float ccm[3][3], uint8_t *out)
{
	float *raw = malloc(W * H * sizeof(*raw)), *rgb = malloc(3 * W * H * sizeof(*rgb));
	double sum[3] = { 0 }, count[3] = { 0 };

	if (!raw || !rgb)
		exit(1);
	/* 1. Black level: a sensor does not return 0 in the dark. 2. Statistics. */
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			float v = fmaxf(0, (in[y * W + x] - black) / (255 - black));

			raw[y * W + x] = v;
			if (in[y * W + x] < 250) {	/* a saturated photosite has lost its color */
				sum[color_at(x, y)] += v;
				count[color_at(x, y)]++;
			}
		}
	/* 3. Automatic white balance, "gray world": the average of a scene is gray. */
	double mean[3];

	for (int c = 0; c < 3; c++)
		mean[c] = count[c] && sum[c] > 0 ? sum[c] / count[c] : 1;
	float gain[3] = { mean[G] / mean[R], 1, mean[G] / mean[B] };

	fprintf(stderr, "gains: R %.2f  G 1.00  B %.2f\n", gain[R], gain[B]);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			raw[y * W + x] = fminf(1, raw[y * W + x] * gain[color_at(x, y)]);
	demosaic(raw, rgb);				/* 4 */
	for (int i = 0; i < W * H; i++)
		for (int c = 0; c < 3; c++) {
			const float *p = rgb + 3 * i;
			/* 5. The filters of the sensor are not the primaries of sRGB. 6. Gamma. */
			float v = ccm[c][0] * p[0] + ccm[c][1] * p[1] + ccm[c][2] * p[2];

			v = v < 0 ? 0 : v > 1 ? 1 : v;
			v = v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1 / 2.4f) - 0.055f;
			out[3 * i + c] = lrintf(v * 255);
		}
	free(raw);
	free(rgb);
}

static float to_linear(float v)
{
	return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

/* A scene whose average is gray, seen by a sensor with a black level and a color cast. */
static void scene(uint8_t *ref, uint8_t *raw, float black)
{
	static const float cast[3] = { 0.55f, 1, 0.65f };

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			float a = x * 0.021f, b = y * 0.017f;
			float s[3] = { 0.5f + 0.3f * sinf(a) * cosf(b), 0.5f + 0.3f * sinf(a + 2.094f) * cosf(b),
				       0.5f + 0.3f * sinf(a + 4.189f) * cosf(b) };
			int c = color_at(x, y);

			for (int k = 0; k < 3; k++)
				ref[3 * (y * W + x) + k] = lrintf(s[k] * 255);
			raw[y * W + x] = lrintf(black + to_linear(s[c]) * cast[c] * (255 - black));
		}
}

int main(int argc, char **argv)
{
	int test = argc == 3 && !strcmp(argv[1], "test");

	if (!test && argc < 5) {
		fputs("usage: isp test OUT.ppm | isp IN.raw WIDTH HEIGHT OUT.ppm [BLACK]\n", stderr);
		return 2;
	}
	W = test ? 640 : atoi(argv[2]);
	H = test ? 480 : atoi(argv[3]);
	if (W < 4 || H < 4 || W > 16384 || H > 16384 || W & 1 || H & 1)
		return 2;
	float black = test ? 16 : argc > 5 ? atof(argv[5]) : 0;
	static const float identity[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	uint8_t *raw = calloc(W, H), *ref = malloc(3 * W * H), *out = malloc(3 * W * H);

	if (!raw || !ref || !out)
		return 1;
	if (test) {
		scene(ref, raw, black);
	} else {
		FILE *f = fopen(argv[1], "rb");

		if (!f || fread(raw, 1, W * H, f) != (size_t)W * H) {
			fprintf(stderr, "%s: cannot read %d bytes\n", argv[1], W * H);
			return 1;
		}
		fclose(f);
	}
	isp(raw, black, identity, out);
	if (test) {
		double err = 0;

		for (int i = 0; i < 3 * W * H; i++)
			err += (double)(out[i] - ref[i]) * (out[i] - ref[i]);
		double psnr = 10 * log10(255.0 * 255.0 / (err / (3.0 * W * H)));

		printf("PSNR against the original scene: %.1f dB\n", psnr);
		if (psnr < 30)
			return 1;
	}
	FILE *f = fopen(argv[test ? 2 : 4], "wb");

	if (!f)
		return perror("output"), 1;
	fprintf(f, "P6\n%d %d\n255\n", W, H);
	fwrite(out, 3, W * H, f);
	return fclose(f) ? 1 : 0;
}
