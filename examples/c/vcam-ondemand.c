/* vcam-ondemand.c - produce frames only while somebody watches: the way to
 * keep a real camera (and its LED) off until an application opens the virtual
 * one. Uses the private "client usage" event of v4l2loopback 0.13 and later.
 *
 *   cc -O2 -Wall -Wextra -o vcam-ondemand vcam-ondemand.c
 *   ./vcam-ondemand /dev/video10 [SECONDS]
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* Defined in v4l2loopback.c, not in an installed header. */
#define V4L2_EVENT_PRI_CLIENT_USAGE (V4L2_EVENT_PRIVATE_START + 0x08E00000 + 1)
enum { W = 640, H = 480, SIZE = W * H * 2 };

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static int send_frame(int fd, unsigned int n)
{
	static unsigned char f[SIZE];

	for (size_t i = 0; i < SIZE; i += 2) {
		f[i] = 16 + (i / 2 % W + n * 4) % 200;
		f[i + 1] = 128;
	}
	return write(fd, f, SIZE) == SIZE ? 0 : -1;
}

int main(int argc, char **argv)
{
	int fd = argc > 1 ? open(argv[1], O_RDWR) : -1;
	double end = argc > 2 ? now() + atof(argv[2]) : 1e18, start = now();
	struct v4l2_format fmt = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	struct v4l2_event_subscription sub = {
		.type = V4L2_EVENT_PRI_CLIENT_USAGE, .flags = V4L2_EVENT_SUB_FL_SEND_INITIAL };
	unsigned int frames = 0, active = 0;

	if (fd < 0) {
		fprintf(stderr, "usage: %s DEVICE [SECONDS]: %s\n", argv[0], strerror(errno));
		return 1;
	}
	fmt.fmt.pix.width = W;
	fmt.fmt.pix.height = H;
	fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
	fmt.fmt.pix.field = V4L2_FIELD_NONE;
	/* The first write() starts the OUTPUT stream: with exclusive_caps=1 the
	 * node now announces CAPTURE and applications can see a camera. */
	if (ioctl(fd, VIDIOC_S_FMT, &fmt) || send_frame(fd, 0)) {
		perror("cannot start the stream");
		return 1;
	}
	if (ioctl(fd, VIDIOC_SUBSCRIBE_EVENT, &sub)) {
		perror("VIDIOC_SUBSCRIBE_EVENT (v4l2loopback too old?)");
		return 1;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	while (now() < end) {
		/* Events arrive as POLLPRI. Idle: sleep. Active: one frame per 33 ms. */
		struct pollfd p = { .fd = fd, .events = POLLPRI };

		if (poll(&p, 1, active ? 33 : 200) > 0 && (p.revents & POLLPRI)) {
			struct v4l2_event ev;

			while (ioctl(fd, VIDIOC_DQEVENT, &ev) == 0) {
				__u32 count;

				memcpy(&count, &ev.u, sizeof(count));
				if (count == active)
					continue;
				active = count;
				printf("%5.1f s  %s (%u frames so far)\n", now() - start,
				       active ? "client connected: open the real camera here"
					      : "client gone: close the real camera here", frames);
				if (!ev.pending)
					break;
			}
		}
		if (active && !send_frame(fd, frames))
			frames++;
	}
	printf("%u frames produced\n", frames);
	return 0;
}
