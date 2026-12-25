/* v4l2-capture.c - streaming capture with memory-mapped buffers.
 *
 *   cc -O2 -Wall -Wextra -o v4l2-capture v4l2-capture.c
 *   ./v4l2-capture /dev/video0 1280 720 YUYV 60 > out.yuv
 *   ffplay -f rawvideo -pixel_format yuyv422 -video_size 1280x720 out.yuv
 *
 * Raw frames go to stdout; the negotiated format and the measured frame
 * rate go to stderr.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define NBUF 4

static void die(const char *what)
{
	perror(what);
	exit(EXIT_FAILURE);
}

static void xioctl(int fd, unsigned long req, void *arg, const char *name)
{
	int r;

	do
		r = ioctl(fd, req, arg);
	while (r == -1 && errno == EINTR);
	if (r == -1)
		die(name);
}

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/video0";
	unsigned int w = argc > 2 ? strtoul(argv[2], NULL, 10) : 640;
	unsigned int h = argc > 3 ? strtoul(argv[3], NULL, 10) : 480;
	const char *cc = argc > 4 ? argv[4] : "YUYV";
	int count = argc > 5 ? atoi(argv[5]) : 30;
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	struct { void *p; size_t len; } map[NBUF];
	double first = 0, last = 0;
	unsigned int lost = 0, seq = 0;

	if (strlen(cc) != 4) {
		fputs("the pixel format is a 4-character code, for example YUYV\n", stderr);
		return 2;
	}
	int fd = open(dev, O_RDWR | O_NONBLOCK);
	if (fd < 0)
		die(dev);

	/* 1. Negotiate: the driver may adjust every field, so read them back. */
	struct v4l2_format f = { .type = type };
	f.fmt.pix.width = w;
	f.fmt.pix.height = h;
	f.fmt.pix.pixelformat = v4l2_fourcc(cc[0], cc[1], cc[2], cc[3]);
	f.fmt.pix.field = V4L2_FIELD_NONE;
	xioctl(fd, VIDIOC_S_FMT, &f, "VIDIOC_S_FMT");
	fprintf(stderr, "%s: %ux%u %.4s stride=%u size=%u\n", dev, f.fmt.pix.width,
		f.fmt.pix.height, (char *)&f.fmt.pix.pixelformat, f.fmt.pix.bytesperline,
		f.fmt.pix.sizeimage);

	/* 2. Allocate buffers in the driver, map them, and queue them all. */
	struct v4l2_requestbuffers rb = { .count = NBUF, .type = type, .memory = V4L2_MEMORY_MMAP };
	xioctl(fd, VIDIOC_REQBUFS, &rb, "VIDIOC_REQBUFS");
	if (rb.count > NBUF)
		rb.count = NBUF;
	for (unsigned int i = 0; i < rb.count; i++) {
		struct v4l2_buffer b = { .type = type, .memory = V4L2_MEMORY_MMAP, .index = i };

		xioctl(fd, VIDIOC_QUERYBUF, &b, "VIDIOC_QUERYBUF");
		map[i].len = b.length;
		map[i].p = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
		if (map[i].p == MAP_FAILED)
			die("mmap");
		xioctl(fd, VIDIOC_QBUF, &b, "VIDIOC_QBUF");
	}
	xioctl(fd, VIDIOC_STREAMON, &type, "VIDIOC_STREAMON");

	/* 3. Dequeue a filled buffer, consume it, give it back. */
	for (int n = 0; n < count; n++) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		struct v4l2_buffer b = { .type = type, .memory = V4L2_MEMORY_MMAP };
		int r = poll(&pfd, 1, 2000);

		if (r <= 0) {
			fprintf(stderr, "no frame after 2 s\n");
			return EXIT_FAILURE;
		}
		xioctl(fd, VIDIOC_DQBUF, &b, "VIDIOC_DQBUF");
		last = b.timestamp.tv_sec + b.timestamp.tv_usec / 1e6;
		if (n == 0)
			first = last;
		else if (b.sequence > seq + 1)
			lost += b.sequence - seq - 1;	/* gap in sequence = dropped frame */
		seq = b.sequence;
		if (!(b.flags & V4L2_BUF_FLAG_ERROR) &&
		    fwrite(map[b.index].p, 1, b.bytesused, stdout) != b.bytesused)
			die("write");
		xioctl(fd, VIDIOC_QBUF, &b, "VIDIOC_QBUF");
	}
	xioctl(fd, VIDIOC_STREAMOFF, &type, "VIDIOC_STREAMOFF");
	fprintf(stderr, "%d frames, %.2f fps, %u lost\n", count,
		count > 1 && last > first ? (count - 1) / (last - first) : 0.0, lost);
	for (unsigned int i = 0; i < rb.count; i++)
		munmap(map[i].p, map[i].len);
	close(fd);
	return 0;
}
