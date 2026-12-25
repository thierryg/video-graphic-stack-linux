/* raster.c - the pixel algorithms of Chapter 3 on an XRGB8888 framebuffer in
 * system memory: rectangle, gradients, disk, Bresenham and Wu lines, circle,
 * Lissajous curve, alpha blending, color key, bilinear scaling, box blur and
 * Floyd-Steinberg dithering.
 *
 *   cc -O2 -Wall -Wextra -o raster raster.c -lm && ./raster out.ppm
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

struct image {
	int w, h;
	size_t stride;		/* bytes per line, may exceed w * 4 */
	uint8_t *data;
};

static struct image image_new(int w, int h)
{
	struct image im = { .w = w, .h = h, .stride = ((size_t)w * 4 + 63) & ~(size_t)63 };

	im.data = calloc(h, im.stride);
	if (!im.data)
		exit(1);
	return im;
}

static inline uint32_t *px(const struct image *im, int x, int y)
{
	return (uint32_t *)(im->data + (size_t)y * im->stride) + x;
}

static inline uint32_t rgb(int r, int g, int b)
{
	return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

static inline int ch(uint32_t c, int shift) { return c >> shift & 0xff; }

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
	return rgb(lround(ch(a, 16) + (ch(b, 16) - ch(a, 16)) * t),
		   lround(ch(a, 8) + (ch(b, 8) - ch(a, 8)) * t),
		   lround(ch(a, 0) + (ch(b, 0) - ch(a, 0)) * t));
}

static void put(struct image *im, int x, int y, uint32_t c)
{
	if (x >= 0 && y >= 0 && x < im->w && y < im->h)
		*px(im, x, y) = c;
}

/* "Source over" with an opaque destination: Co = Cs * a + Cd * (1 - a) */
static void blend(struct image *im, int x, int y, uint32_t c, double a)
{
	if (x >= 0 && y >= 0 && x < im->w && y < im->h)
		*px(im, x, y) = mix(*px(im, x, y), c, a);
}

static void linear_gradient(struct image *im, int x0, int y0, int w, int h, uint32_t a, uint32_t b)
{
	for (int y = y0; y < y0 + h; y++)
		for (int x = x0; x < x0 + w; x++)
			put(im, x, y, mix(a, b, (double)(x - x0) / (w - 1)));
}

static void radial_disk(struct image *im, int xc, int yc, int r, uint32_t a, uint32_t b)
{
	for (int y = -r; y <= r; y++)
		for (int x = -r; x <= r; x++)
			if (x * x + y * y <= r * r)	/* compare squares: no sqrt for the test */
				put(im, xc + x, yc + y, mix(a, b, sqrt(x * x + y * y) / r));
}

/* Bresenham: integer only, one pixel per step along the major axis. */
static void line(struct image *im, int x0, int y0, int x1, int y1, uint32_t c)
{
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
	int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;

	for (;;) {
		put(im, x0, y0, c);
		if (x0 == x1 && y0 == y1)
			return;
		int e2 = 2 * err;

		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

/* Wu: split the intensity between the two pixels around the exact position. */
static void line_aa(struct image *im, double x0, double y0, double x1, double y1, uint32_t c)
{
	int steep = fabs(y1 - y0) > fabs(x1 - x0);

	if (steep) {
		double t = x0; x0 = y0; y0 = t;
		t = x1; x1 = y1; y1 = t;
	}
	if (x0 > x1) {
		double t = x0; x0 = x1; x1 = t;
		t = y0; y0 = y1; y1 = t;
	}
	double grad = x1 == x0 ? 0 : (y1 - y0) / (x1 - x0), yy = y0;

	for (int x = lround(x0); x <= lround(x1); x++, yy += grad) {
		int y = floor(yy);
		double f = yy - y;

		blend(im, steep ? y : x, steep ? x : y, c, 1 - f);
		blend(im, steep ? y + 1 : x, steep ? x : y + 1, c, f);
	}
}

static void lissajous(struct image *im, int xc, int yc, int r, uint32_t c)
{
	double px0 = xc, py0 = yc + r;

	for (int i = 1; i <= 400; i++) {
		double t = i * 2 * M_PI / 400;
		double x = xc + r * sin(3 * t), y = yc + r * cos(2 * t);

		line_aa(im, px0, py0, x, y, c);
		px0 = x;
		py0 = y;
	}
}

static void blit_keyed(struct image *d, int dx, int dy, const struct image *s, uint32_t key)
{
	for (int y = 0; y < s->h; y++)
		for (int x = 0; x < s->w; x++)
			if (*px(s, x, y) != key)
				put(d, dx + x, dy + y, *px(s, x, y));
}

static struct image scale_bilinear(const struct image *s, int w, int h)
{
	struct image d = image_new(w, h);

	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			/* Sample at pixel centers, clamped to the source area. */
			double u = fmin(fmax((x + 0.5) * s->w / w - 0.5, 0), s->w - 1);
			double v = fmin(fmax((y + 0.5) * s->h / h - 0.5, 0), s->h - 1);
			int x0 = u, y0 = v;
			int x1 = x0 + 1 < s->w ? x0 + 1 : x0, y1 = y0 + 1 < s->h ? y0 + 1 : y0;

			*px(&d, x, y) = mix(mix(*px(s, x0, y0), *px(s, x1, y0), u - x0),
					    mix(*px(s, x0, y1), *px(s, x1, y1), u - x0), v - y0);
		}
	return d;
}

static struct image box_blur(const struct image *s, int n)
{
	struct image d = image_new(s->w, s->h);

	for (int y = 0; y < s->h; y++)
		for (int x = 0; x < s->w; x++) {
			int r = 0, g = 0, b = 0, k = 0;

			for (int j = y - n; j <= y + n; j++)
				for (int i = x - n; i <= x + n; i++)
					if (i >= 0 && j >= 0 && i < s->w && j < s->h) {
						uint32_t c = *px(s, i, j);

						r += ch(c, 16), g += ch(c, 8), b += ch(c, 0), k++;
					}
			*px(&d, x, y) = rgb(r / k, g / k, b / k);
		}
	return d;
}

/* Reduce to black and white; push the error to the pixels not yet visited. */
static void dither_fs(struct image *im)
{
	float *e = calloc((size_t)im->w * im->h, sizeof(*e));

	if (!e)
		exit(1);
	for (int y = 0; y < im->h; y++)
		for (int x = 0; x < im->w; x++) {
			uint32_t c = *px(im, x, y);
			float v = 0.2126f * ch(c, 16) + 0.7152f * ch(c, 8) + 0.0722f * ch(c, 0)
				  + e[y * im->w + x];
			int out = v >= 128 ? 255 : 0;
			float q = v - out;

			*px(im, x, y) = rgb(out, out, out);
			if (x + 1 < im->w)
				e[y * im->w + x + 1] += q * 7 / 16;
			if (y + 1 < im->h) {
				if (x)
					e[(y + 1) * im->w + x - 1] += q * 3 / 16;
				e[(y + 1) * im->w + x] += q * 5 / 16;
				if (x + 1 < im->w)
					e[(y + 1) * im->w + x + 1] += q * 1 / 16;
			}
		}
	free(e);
}

int main(int argc, char **argv)
{
	struct image im = image_new(640, 320), s = image_new(40, 40);

	for (int y = 0; y < im.h; y++)
		for (int x = 0; x < im.w; x++)
			*px(&im, x, y) = rgb(250, 250, 252);

	linear_gradient(&im, 10, 10, 200, 60, rgb(200, 30, 40), rgb(30, 60, 200));
	radial_disk(&im, 280, 60, 48, rgb(255, 230, 80), rgb(220, 60, 20));
	line(&im, 350, 15, 470, 55, rgb(0, 0, 0));
	line_aa(&im, 350, 45, 470, 85, rgb(0, 0, 0));
	lissajous(&im, 560, 65, 50, rgb(20, 120, 60));

	for (int y = 100; y < 180; y++)			/* two half-transparent squares */
		for (int x = 10; x < 90; x++) {
			blend(&im, x, y, rgb(230, 40, 40), 0.5);
			blend(&im, x + 40, y + 20, rgb(40, 80, 230), 0.5);
		}
	for (int y = 0; y < s.h; y++)			/* green-screen source */
		for (int x = 0; x < s.w; x++)
			*px(&s, x, y) = (x / 5 + y / 5) % 2 ? rgb(0, 255, 0) : rgb(60, 60, 60);
	linear_gradient(&im, 150, 100, 110, 100, rgb(120, 180, 250), rgb(250, 200, 120));
	blit_keyed(&im, 185, 130, &s, rgb(0, 255, 0));

	struct image big = scale_bilinear(&s, 100, 100), soft = box_blur(&big, 5);

	blit_keyed(&im, 290, 100, &big, 0xffffffff);
	blit_keyed(&im, 410, 100, &soft, 0xffffffff);

	struct image dith = image_new(300, 90);

	linear_gradient(&dith, 0, 0, 300, 90, rgb(0, 0, 0), rgb(255, 255, 255));
	blit_keyed(&im, 10, 220, &dith, 0xffffffff);
	dither_fs(&dith);
	blit_keyed(&im, 325, 220, &dith, 0xffffffff);

	FILE *f = fopen(argc > 1 ? argv[1] : "raster.ppm", "wb");

	if (!f)
		return 1;
	fprintf(f, "P6\n%d %d\n255\n", im.w, im.h);
	for (int y = 0; y < im.h; y++)
		for (int x = 0; x < im.w; x++) {
			uint32_t c = *px(&im, x, y);
			uint8_t o[3] = { ch(c, 16), ch(c, 8), ch(c, 0) };

			fwrite(o, 1, 3, f);
		}
	fclose(f);
	free(im.data), free(s.data), free(big.data), free(soft.data), free(dith.data);
	return 0;
}
