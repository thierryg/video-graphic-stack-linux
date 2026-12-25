/* v4l2-enum.c - list every V4L2 node with its capabilities, formats, frame
 * sizes, frame rates and controls, using only the kernel UAPI.
 *
 *   cc -O2 -Wall -Wextra -o v4l2-enum v4l2-enum.c
 *   ./v4l2-enum [/dev/videoN ...]
 */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int xioctl(int fd, unsigned long req, void *arg)
{
	int r;

	do
		r = ioctl(fd, req, arg);
	while (r == -1 && errno == EINTR);
	return r;
}

static void print_intervals(int fd, __u32 fourcc, __u32 w, __u32 h)
{
	struct v4l2_frmivalenum iv = { .pixel_format = fourcc, .width = w, .height = h };

	for (; xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &iv) == 0; iv.index++) {
		if (iv.type != V4L2_FRMIVAL_TYPE_DISCRETE) {
			printf(" %.2f-%.2f",
			       (double)iv.stepwise.max.denominator / iv.stepwise.max.numerator,
			       (double)iv.stepwise.min.denominator / iv.stepwise.min.numerator);
			break;
		}
		/* An interval is a duration: invert it to get frames per second. */
		printf(" %.2f", (double)iv.discrete.denominator / iv.discrete.numerator);
	}
}

static void print_formats(int fd, __u32 type)
{
	struct v4l2_fmtdesc fmt = { .type = type };

	for (; xioctl(fd, VIDIOC_ENUM_FMT, &fmt) == 0; fmt.index++) {
		struct v4l2_frmsizeenum sz = { .pixel_format = fmt.pixelformat };

		printf("  [%u] %.4s  %s%s%s\n", fmt.index, (char *)&fmt.pixelformat,
		       (char *)fmt.description,
		       fmt.flags & V4L2_FMT_FLAG_COMPRESSED ? " (compressed)" : "",
		       fmt.flags & V4L2_FMT_FLAG_EMULATED ? " (emulated)" : "");
		for (; xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &sz) == 0; sz.index++) {
			if (sz.type != V4L2_FRMSIZE_TYPE_DISCRETE) {
				printf("      %ux%u .. %ux%u step %ux%u\n",
				       sz.stepwise.min_width, sz.stepwise.min_height,
				       sz.stepwise.max_width, sz.stepwise.max_height,
				       sz.stepwise.step_width, sz.stepwise.step_height);
				break;
			}
			printf("      %4ux%-4u fps:", sz.discrete.width, sz.discrete.height);
			print_intervals(fd, fmt.pixelformat, sz.discrete.width, sz.discrete.height);
			putchar('\n');
		}
	}
}

static void print_controls(int fd)
{
	struct v4l2_query_ext_ctrl q = { .id = V4L2_CTRL_FLAG_NEXT_CTRL };

	for (; xioctl(fd, VIDIOC_QUERY_EXT_CTRL, &q) == 0; q.id |= V4L2_CTRL_FLAG_NEXT_CTRL) {
		if (q.type == V4L2_CTRL_TYPE_CTRL_CLASS) {
			printf("  -- %s --\n", q.name);
			continue;
		}
		if (q.flags & V4L2_CTRL_FLAG_DISABLED)
			continue;
		printf("  %-32s min=%lld max=%lld step=%llu default=%lld%s\n", q.name,
		       (long long)q.minimum, (long long)q.maximum,
		       (unsigned long long)q.step, (long long)q.default_value,
		       q.flags & V4L2_CTRL_FLAG_INACTIVE ? " (inactive)" : "");
	}
}

static int describe(const char *path)
{
	struct v4l2_capability cap = { 0 };
	int fd = open(path, O_RDWR | O_NONBLOCK);
	__u32 caps;

	if (fd < 0 || xioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
		fprintf(stderr, "%s: %s\n", path, strerror(errno));
		if (fd >= 0)
			close(fd);
		return 1;
	}
	/* capabilities covers the whole device; device_caps covers this node. */
	caps = cap.capabilities & V4L2_CAP_DEVICE_CAPS ? cap.device_caps : cap.capabilities;
	printf("%s: \"%s\" driver=%s bus=%s kernel=%u.%u.%u\n", path, cap.card, cap.driver,
	       cap.bus_info, cap.version >> 16, (cap.version >> 8) & 0xff, cap.version & 0xff);
	printf("  caps:%s%s%s%s%s\n",
	       caps & (V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE) ? " capture" : "",
	       caps & (V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_VIDEO_OUTPUT_MPLANE) ? " output" : "",
	       caps & (V4L2_CAP_VIDEO_M2M | V4L2_CAP_VIDEO_M2M_MPLANE) ? " mem2mem" : "",
	       caps & V4L2_CAP_META_CAPTURE ? " metadata" : "",
	       caps & V4L2_CAP_STREAMING ? " streaming" : "");
	if (caps & V4L2_CAP_VIDEO_CAPTURE)
		print_formats(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE);
	if (caps & V4L2_CAP_VIDEO_CAPTURE_MPLANE)
		print_formats(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	if (caps & V4L2_CAP_VIDEO_OUTPUT)
		print_formats(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT);
	print_controls(fd);
	close(fd);
	return 0;
}

int main(int argc, char **argv)
{
	int rc = 0;

	if (argc > 1) {
		for (int i = 1; i < argc; i++)
			rc |= describe(argv[i]);
		return rc;
	}
	glob_t g;

	if (glob("/dev/video[0-9]*", 0, NULL, &g)) {
		fputs("no /dev/video* node\n", stderr);
		return 1;
	}
	for (size_t i = 0; i < g.gl_pathc; i++)
		rc |= describe(g.gl_pathv[i]);
	globfree(&g);
	return rc;
}
