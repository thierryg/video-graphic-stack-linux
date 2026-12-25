/* vcam-feed.c - act as a camera: write generated YUYV frames to v4l2loopback.
 *
 *   cc -O2 -Wall -Wextra -o vcam-feed vcam-feed.c
 *   ./vcam-feed /dev/video10 1280 720 30 [frames]
 *
 * The frame shows the eight 75 % color bars and a white line that moves, so a
 * frozen or torn picture is visible at once. frames = 0 runs until Ctrl-C.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

static void on_signal(int s)
{
	(void)s;
	stop = 1;
}

/* 75 % bars, BT.601 limited range: white, yellow, cyan, green, magenta, red, blue, black */
static const uint8_t bars[8][3] = {
	{ 180, 128, 128 }, { 162, 44, 142 }, { 131, 156, 44 }, { 112, 72, 58 },
	{ 84, 184, 198 },  { 65, 100, 212 }, { 35, 212, 114 }, { 16, 128, 128 },
};

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/video10";
	unsigned int w = argc > 2 ? strtoul(argv[2], NULL, 10) : 1280;
	unsigned int h = argc > 3 ? strtoul(argv[3], NULL, 10) : 720;
	unsigned int fps = argc > 4 ? strtoul(argv[4], NULL, 10) : 30;
	unsigned long frames = argc > 5 ? strtoul(argv[5], NULL, 10) : 0;

	if (!w || !h || w % 2 || !fps) {
		fputs("width must be even; width, height and fps must not be 0\n", stderr);
		return 2;
	}
	int fd = open(dev, O_RDWR);
	if (fd < 0) {
		perror(dev);
		return 1;
	}
	/* The producer sets the format on the OUTPUT side of the loopback. */
	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	f.fmt.pix.width = w;
	f.fmt.pix.height = h;
	f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
	f.fmt.pix.field = V4L2_FIELD_NONE;
	f.fmt.pix.bytesperline = w * 2;
	f.fmt.pix.sizeimage = w * h * 2;
	f.fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
	if (ioctl(fd, VIDIOC_S_FMT, &f) < 0) {
		perror("VIDIOC_S_FMT");
		return 1;
	}
	if (f.fmt.pix.width != w || f.fmt.pix.height != h ||
	    f.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) {
		fprintf(stderr, "driver changed the format to %ux%u %.4s\n", f.fmt.pix.width,
			f.fmt.pix.height, (char *)&f.fmt.pix.pixelformat);
		return 1;
	}
	struct v4l2_streamparm p = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	p.parm.output.timeperframe.numerator = 1;
	p.parm.output.timeperframe.denominator = fps;
	ioctl(fd, VIDIOC_S_PARM, &p);	/* optional: informs the readers */

	size_t size = (size_t)w * h * 2;
	uint8_t *buf = malloc(size);
	struct timespec next;

	if (!buf)
		return 1;
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	clock_gettime(CLOCK_MONOTONIC, &next);
	for (unsigned long n = 0; !stop && (!frames || n < frames); n++) {
		unsigned int line = n * 4 % h;

		for (unsigned int y = 0; y < h; y++)
			for (unsigned int x = 0; x < w; x += 2) {
				const uint8_t *c = bars[x * 8 / w];
				uint8_t *q = buf + ((size_t)y * w + x) * 2;
				int on = y >= line && y < line + 4;

				q[0] = q[2] = on ? 235 : c[0];	/* Y0, Y1 */
				q[1] = on ? 128 : c[1];		/* Cb */
				q[3] = on ? 128 : c[2];		/* Cr */
			}
		if (write(fd, buf, size) != (ssize_t)size) {
			perror("write");
			break;
		}
		/* An absolute deadline does not accumulate drift. */
		next.tv_nsec += 1000000000L / fps;
		if (next.tv_nsec >= 1000000000L) {
			next.tv_nsec -= 1000000000L;
			next.tv_sec++;
		}
		clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
	}
	free(buf);
	close(fd);
	return 0;
}
