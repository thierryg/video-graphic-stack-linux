/* loopctl.c - replace v4l2loopback-ctl: talk to /dev/v4l2loopback directly.
 *
 *   cc -O2 -Wall -Wextra -o loopctl loopctl.c
 *   loopctl version | list
 *   loopctl add [/dev/videoN] [name=TEXT] [exclusive_caps=0|1] [max_buffers=N]
 *               [max_openers=N] [max_width=N] [max_height=N]
 *   loopctl delete DEV | query DEV
 *   loopctl get-caps DEV | set-caps DEV YUYV:1280x720[@30[/1]] | set-caps DEV any
 *   loopctl get-fps DEV | set-fps DEV 30[/1]
 *   loopctl timeout-image DEV MILLISECONDS FRAME.raw
 *
 * The same program exists in C++, Go, Rust, Python and Node.js.
 */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

/* From v4l2loopback.h, which distributions rarely install. */
struct loop_config {
	__s32 output_nr, unused;
	char card_label[32];
	__u32 min_width, max_width, min_height, max_height;
	__s32 max_buffers, max_openers, debug, announce_all_caps;
};
_Static_assert(sizeof(struct loop_config) == 72, "the size is part of the ioctl number");
#define LOOP_VERSION _IOR('~', 0, __u32)
#define LOOP_ADD     _IOW('~', 1, struct loop_config)
#define LOOP_REMOVE  _IOW('~', 2, __u32)
#define LOOP_QUERY   _IOWR('~', 3, struct loop_config)
#define CID_KEEP_FORMAT      (V4L2_CID_USER_BASE | 0xf000)
#define CID_TIMEOUT          (CID_KEEP_FORMAT + 2)
#define CID_TIMEOUT_IMAGE_IO (CID_KEEP_FORMAT + 3)

static void die(const char *what)
{
	fprintf(stderr, "loopctl: %s: %s\n", what, strerror(errno));
	exit(1);
}

static void usage(void)
{
	fputs("usage: loopctl version|list|add|delete|query|get-caps|set-caps|get-fps|set-fps|"
	      "timeout-image [DEVICE] [ARGUMENTS]\n", stderr);
	exit(2);
}

static int control(void)
{
	int fd = open("/dev/v4l2loopback", O_RDWR | O_CLOEXEC);

	if (fd < 0)
		die("/dev/v4l2loopback");
	return fd;
}

static int video(const char *dev)
{
	int fd = open(dev, O_RDWR | O_CLOEXEC);

	if (fd < 0)
		die(dev);
	return fd;
}

static int number(const char *dev)
{
	int n;
	char end;

	if (sscanf(dev, "/dev/video%d%c", &n, &end) != 1) {
		fprintf(stderr, "loopctl: %s is not /dev/videoN\n", dev);
		exit(2);
	}
	return n;
}

static void sysfs_get(int nr, const char *attr, char *buf, size_t len)
{
	char path[96];

	snprintf(path, sizeof(path), "/sys/devices/virtual/video4linux/video%d/%s", nr, attr);
	FILE *f = fopen(path, "r");

	if (!f)
		die(path);
	if (!fgets(buf, len, f))	/* an empty file means "no format" */
		buf[0] = 0;
	buf[strcspn(buf, "\n")] = 0;
	fclose(f);
}

static void set_fps(int nr, const char *fps)
{
	char path[96], text[40];
	unsigned int num, den = 1;

	if (sscanf(fps, "%u/%u", &num, &den) < 1 || !num || !den) {
		fprintf(stderr, "loopctl: bad rate %s\n", fps);
		exit(2);
	}
	snprintf(path, sizeof(path), "/sys/devices/virtual/video4linux/video%d/format", nr);
	int fd = open(path, O_WRONLY), n = snprintf(text, sizeof(text), "@%u/%u", num, den);

	if (fd < 0 || write(fd, text, n) != n)
		die(path);
	close(fd);
}

static void set_control(int fd, __u32 id, __s32 value)
{
	struct v4l2_control c = { .id = id, .value = value };

	if (ioctl(fd, VIDIOC_S_CTRL, &c) < 0)
		die("VIDIOC_S_CTRL");
}

static int by_number(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static void list(void)
{
	int fd = control(), nr[256], n = 0;
	glob_t g;

	if (glob("/sys/devices/virtual/video4linux/video*", 0, NULL, &g) == 0) {
		for (size_t i = 0; i < g.gl_pathc && n < 256; i++)
			nr[n++] = atoi(strrchr(g.gl_pathv[i], '/') + 6);
		globfree(&g);
	}
	qsort(nr, n, sizeof(*nr), by_number);
	for (int i = 0; i < n; i++) {
		struct loop_config c = { .output_nr = nr[i], .unused = -1 };
		char state[16], caps[64];

		if (ioctl(fd, LOOP_QUERY, &c) < 0)
			continue;	/* another virtual device, for example vivid */
		sysfs_get(nr[i], "state", state, sizeof(state));
		sysfs_get(nr[i], "format", caps, sizeof(caps));
		printf("/dev/video%d\t%.32s\t%s\t%s\n", nr[i], c.card_label, state, caps[0] ? caps : "any");
	}
	close(fd);
}

static void add(int argc, char **argv)
{
	struct loop_config c = { .output_nr = -1, .unused = -1, .announce_all_caps = -1 };
	const struct { const char *key; int *value; } keys[] = {
		{ "max_buffers=", &c.max_buffers }, { "max_openers=", &c.max_openers },
		{ "max_width=", (int *)&c.max_width }, { "max_height=", (int *)&c.max_height },
	};

	for (int i = 0; i < argc; i++) {
		size_t k;

		if (argv[i][0] == '/') {
			c.output_nr = c.unused = number(argv[i]);
			continue;
		}
		if (!strncmp(argv[i], "name=", 5)) {
			snprintf(c.card_label, sizeof(c.card_label), "%s", argv[i] + 5);
			continue;
		}
		if (!strncmp(argv[i], "exclusive_caps=", 15)) {
			c.announce_all_caps = !atoi(argv[i] + 15);
			continue;
		}
		for (k = 0; k < sizeof(keys) / sizeof(*keys); k++)
			if (!strncmp(argv[i], keys[k].key, strlen(keys[k].key))) {
				*keys[k].value = atoi(strchr(argv[i], '=') + 1);
				break;
			}
		if (k == sizeof(keys) / sizeof(*keys))
			usage();
	}
	if (c.max_buffers > 32) {	/* 0.15.3 does not check it: memory corruption */
		fputs("loopctl: max_buffers must be at most 32\n", stderr);
		exit(2);
	}
	int fd = control(), nr = ioctl(fd, LOOP_ADD, &c);

	if (nr < 0)
		die("add");
	printf("/dev/video%d\n", nr);
	close(fd);
}

static void query(int nr)
{
	struct loop_config c = { .output_nr = nr, .unused = -1 };
	int fd = control();

	if (ioctl(fd, LOOP_QUERY, &c) < 0)
		die("query");
	printf("device: /dev/video%d\nname: %.32s\nwidth: %u-%u\nheight: %u-%u\n"
	       "max_buffers: %d\nmax_openers: %d\nexclusive_caps: %d\n",
	       c.output_nr, c.card_label, c.min_width, c.max_width, c.min_height, c.max_height,
	       c.max_buffers, c.max_openers, !c.announce_all_caps);
	close(fd);
}

static void set_caps(const char *dev, const char *caps)
{
	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	char cc[5], fps[32] = "";
	int fd = video(dev);

	if (!strcmp(caps, "any")) {
		set_control(fd, CID_KEEP_FORMAT, 0);
		close(fd);
		return;
	}
	if (sscanf(caps, "%4c:%ux%u@%31s", cc, &f.fmt.pix.width, &f.fmt.pix.height, fps) < 3) {
		fputs("loopctl: expected FOURCC:WIDTHxHEIGHT[@FPS]\n", stderr);
		exit(2);
	}
	f.fmt.pix.pixelformat = v4l2_fourcc(cc[0], cc[1], cc[2], cc[3]);
	if (ioctl(fd, VIDIOC_S_FMT, &f) < 0)
		die("VIDIOC_S_FMT");
	set_control(fd, CID_KEEP_FORMAT, 1);	/* or close() would free the format */
	close(fd);
	if (fps[0])
		set_fps(number(dev), fps);
}

static void get_fps(const char *dev)
{
	struct v4l2_streamparm p = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	int fd = video(dev);

	/* With exclusive_caps=1 only one of the two types is valid at a time. */
	if (ioctl(fd, VIDIOC_G_PARM, &p) < 0) {
		p.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		if (ioctl(fd, VIDIOC_G_PARM, &p) < 0)
			die("VIDIOC_G_PARM");
	}
	printf("%u/%u\n", p.parm.capture.timeperframe.denominator, p.parm.capture.timeperframe.numerator);
	close(fd);
}

/* The picture is one raw frame in the current format of the device. */
static void timeout_image(const char *dev, int ms, const char *file)
{
	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	struct v4l2_requestbuffers r = { .count = 1, .type = V4L2_BUF_TYPE_VIDEO_OUTPUT,
					 .memory = V4L2_MEMORY_MMAP };
	struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT, .memory = V4L2_MEMORY_MMAP };
	int fd = video(dev);

	/* The button acts on the NEXT open: that file handle owns the timeout buffer. */
	set_control(fd, CID_TIMEOUT_IMAGE_IO, 1);
	close(fd);
	fd = video(dev);
	if (ioctl(fd, VIDIOC_G_FMT, &f) < 0 || ioctl(fd, VIDIOC_S_FMT, &f) < 0 ||
	    ioctl(fd, VIDIOC_REQBUFS, &r) < 0 || ioctl(fd, VIDIOC_QUERYBUF, &b) < 0)
		die("timeout buffer");
	void *p = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
	FILE *in = fopen(file, "rb");

	if (p == MAP_FAILED || !in)
		die(file);
	size_t n = fread(p, 1, f.fmt.pix.sizeimage, in);

	if (n != f.fmt.pix.sizeimage) {
		fprintf(stderr, "loopctl: %s: %zu bytes, expected %u\n", file, n, f.fmt.pix.sizeimage);
		exit(1);
	}
	fclose(in);
	munmap(p, b.length);
	close(fd);
	fd = video(dev);
	set_control(fd, CID_TIMEOUT, ms);
	close(fd);
}

int main(int argc, char **argv)
{
	const char *cmd = argc > 1 ? argv[1] : "", *dev = argc > 2 ? argv[2] : NULL;

	if (!strcmp(cmd, "version")) {
		__u32 v;
		int fd = control();

		if (ioctl(fd, LOOP_VERSION, &v) < 0)
			die("version");
		printf("%u.%u.%u\n", v >> 16, v >> 8 & 0xff, v & 0xff);
	} else if (!strcmp(cmd, "list")) {
		list();
	} else if (!strcmp(cmd, "add")) {
		add(argc - 2, argv + 2);
	} else if (!dev) {
		usage();
	} else if (!strcmp(cmd, "delete")) {
		/* The device number is the argument itself, not a pointer to it. */
		if (ioctl(control(), LOOP_REMOVE, (unsigned long)number(dev)) < 0)
			die("delete");
	} else if (!strcmp(cmd, "query")) {
		query(number(dev));
	} else if (!strcmp(cmd, "get-caps")) {
		char caps[64];

		sysfs_get(number(dev), "format", caps, sizeof(caps));
		puts(caps[0] ? caps : "any");
	} else if (!strcmp(cmd, "get-fps")) {
		get_fps(dev);
	} else if (!strcmp(cmd, "set-caps") && argc == 4) {
		set_caps(dev, argv[3]);
	} else if (!strcmp(cmd, "set-fps") && argc == 4) {
		set_fps(number(dev), argv[3]);
	} else if (!strcmp(cmd, "timeout-image") && argc == 5) {
		timeout_image(dev, atoi(argv[3]), argv[4]);
	} else {
		usage();
	}
	return 0;
}
