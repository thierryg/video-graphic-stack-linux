/* vlc-to-vcam.c - play any media with libVLC and show it as a webcam: the
 * decoded pictures are rendered in memory and written to v4l2loopback.
 *
 *   cc -O2 -Wall -Wextra -o vlc-to-vcam vlc-to-vcam.c $(pkg-config --cflags --libs libvlc)
 *   ./vlc-to-vcam /dev/video10 1280 720 movie.mkv
 *   ./vlc-to-vcam /dev/video10 1280 720 rtsp://camera.local/stream :network-caching=200
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vlc/vlc.h>

struct sink {
	int fd;
	size_t size;
	void *pixels;
	unsigned long frames;
};

/* libVLC asks where to write the next picture... */
static void *lock(void *opaque, void **planes)
{
	struct sink *s = opaque;

	planes[0] = s->pixels;
	return NULL;		/* picture identifier: not needed with one buffer */
}

/* ...and calls this when the presentation time of the picture is reached, so
 * that VLC's clock paces the virtual camera. */
static void display(void *opaque, void *picture)
{
	struct sink *s = opaque;

	(void)picture;
	if (write(s->fd, s->pixels, s->size) == (ssize_t)s->size)
		s->frames++;
	else
		fprintf(stderr, "write: %s\n", strerror(errno));
}

int main(int argc, char **argv)
{
	if (argc < 5) {
		fprintf(stderr, "usage: %s DEVICE WIDTH HEIGHT MRL [:option ...]\n", argv[0]);
		return 2;
	}
	unsigned int w = strtoul(argv[2], NULL, 10) & ~1u, h = strtoul(argv[3], NULL, 10);
	struct sink s = { .fd = open(argv[1], O_RDWR), .size = (size_t)w * h * 2 };
	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };

	if (s.fd < 0) {
		perror(argv[1]);
		return 1;
	}
	f.fmt.pix.width = w;
	f.fmt.pix.height = h;
	f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
	f.fmt.pix.field = V4L2_FIELD_NONE;
	f.fmt.pix.bytesperline = w * 2;
	f.fmt.pix.sizeimage = s.size;
	f.fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
	if (!s.size || ioctl(s.fd, VIDIOC_S_FMT, &f) < 0 || f.fmt.pix.sizeimage != s.size) {
		perror("VIDIOC_S_FMT");
		return 1;
	}
	if (posix_memalign(&s.pixels, 32, s.size))	/* VLC writes with SIMD instructions */
		return 1;

	static const char *const args[] = { "--quiet", "--no-audio", "--no-video-title-show" };
	libvlc_instance_t *vlc = libvlc_new(3, args);

	if (!vlc)
		return 1;
	libvlc_media_t *media = strstr(argv[4], "://") ? libvlc_media_new_location(vlc, argv[4])
						      : libvlc_media_new_path(vlc, argv[4]);
	for (int i = 5; i < argc; i++)
		libvlc_media_add_option(media, argv[i]);
	libvlc_media_player_t *mp = libvlc_media_player_new_from_media(media);

	libvlc_media_release(media);		/* the player keeps its own reference */
	/* "YUY2" is the VLC name of V4L2's YUYV; VLC converts and scales. */
	libvlc_video_set_format(mp, "YUY2", w, h, w * 2);
	libvlc_video_set_callbacks(mp, lock, NULL, display, &s);
	if (libvlc_media_player_play(mp) < 0)
		return 1;
	for (;;) {
		libvlc_state_t st = libvlc_media_player_get_state(mp);

		if (st == libvlc_Ended || st == libvlc_Error)
			break;
		usleep(100000);
	}
	libvlc_media_player_stop(mp);		/* no callback runs after this returns */
	printf("%lu frames sent to %s\n", s.frames, argv[1]);
	libvlc_media_player_release(mp);
	libvlc_release(vlc);
	free(s.pixels);
	close(s.fd);
	return s.frames ? 0 : 1;
}
