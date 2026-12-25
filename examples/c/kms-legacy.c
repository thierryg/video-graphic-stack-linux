/* kms-legacy.c - the legacy KMS path with bare ioctls, without libdrm.
 *
 *   cc -O2 -Wall -Wextra -I/usr/include/libdrm -o kms-legacy kms-legacy.c
 *   ./kms-legacy /dev/dri/card0 60        from a text console, not from a desktop
 *
 * It shows each step that libdrm hides: version, capabilities, resources,
 * connector, encoder, CRTC, dumb buffers, page flips and events. New programs
 * should use the atomic API: see kms-atomic.c.
 */
#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define PTR(p) ((__u64)(uintptr_t)(p))

struct buffer {
	__u32 handle, pitch, fb;
	__u64 size;
	uint8_t *map;
};

static int card;

static int call(unsigned long req, void *arg)
{
	int r;

	do
		r = ioctl(card, req, arg);
	while (r < 0 && (errno == EINTR || errno == EAGAIN));
	return r;
}

static void must(const char *what, unsigned long req, void *arg)
{
	if (call(req, arg) < 0) {
		fprintf(stderr, "%s: %s\n", what, strerror(errno));
		exit(1);
	}
}

static struct buffer create(__u32 w, __u32 h)
{
	struct drm_mode_create_dumb c = { .width = w, .height = h, .bpp = 32 };

	must("CREATE_DUMB", DRM_IOCTL_MODE_CREATE_DUMB, &c);
	struct drm_mode_map_dumb m = { .handle = c.handle };
	struct drm_mode_fb_cmd2 f = { .width = w, .height = h, .pixel_format = DRM_FORMAT_XRGB8888,
				      .handles = { c.handle }, .pitches = { c.pitch } };

	must("ADDFB2", DRM_IOCTL_MODE_ADDFB2, &f);
	must("MAP_DUMB", DRM_IOCTL_MODE_MAP_DUMB, &m);
	void *p = mmap(NULL, c.size, PROT_READ | PROT_WRITE, MAP_SHARED, card, m.offset);

	if (p == MAP_FAILED) {
		perror("mmap");
		exit(1);
	}
	return (struct buffer){ c.handle, c.pitch, f.fb_id, c.size, p };
}

static void destroy(struct buffer *b)
{
	struct drm_mode_destroy_dumb d = { .handle = b->handle };

	munmap(b->map, b->size);
	call(DRM_IOCTL_MODE_RMFB, &b->fb);
	call(DRM_IOCTL_MODE_DESTROY_DUMB, &d);
}

static void draw(const struct buffer *b, __u32 w, __u32 h, int frame)
{
	for (__u32 y = 0; y < h; y++) {
		__u32 *line = (__u32 *)(b->map + y * b->pitch);

		for (__u32 x = 0; x < w; x++)
			line[x] = ((x + frame * 8) & 0xff) << 16 | (y & 0xff) << 8;
	}
}

int main(int argc, char **argv)
{
	int frames = argc > 2 ? atoi(argv[2]) : 60, done = 0;

	card = open(argc > 1 ? argv[1] : "/dev/dri/card0", O_RDWR | O_CLOEXEC);
	if (card < 0) {
		perror("open");
		return 1;
	}
	/* 1. Which driver, which features? */
	char name[32] = "";
	struct drm_version v = { .name = name, .name_len = sizeof(name) - 1 };
	struct drm_get_cap cap = { .capability = DRM_CAP_DUMB_BUFFER };

	must("VERSION", DRM_IOCTL_VERSION, &v);
	must("GET_CAP", DRM_IOCTL_GET_CAP, &cap);
	printf("driver %s %d.%d.%d, dumb buffers: %llu\n", name, v.version_major, v.version_minor,
	       v.version_patchlevel, (unsigned long long)cap.value);

	/* 2. Resources: the first call gives the counts, the second fills the arrays. */
	__u32 crtcs[16], conns[32];
	struct drm_mode_card_res res = { 0 };

	must("GETRESOURCES", DRM_IOCTL_MODE_GETRESOURCES, &res);
	if (res.count_crtcs > 16 || res.count_connectors > 32)
		return 1;
	res = (struct drm_mode_card_res){ .count_crtcs = res.count_crtcs, .crtc_id_ptr = PTR(crtcs),
					  .count_connectors = res.count_connectors, .connector_id_ptr = PTR(conns) };
	must("GETRESOURCES", DRM_IOCTL_MODE_GETRESOURCES, &res);

	/* 3. A connected connector. count_modes = 0 makes the kernel probe it (EDID, slow). */
	struct drm_mode_modeinfo modes[128];
	struct drm_mode_get_connector conn = { 0 };
	__u32 i, encoders[8];

	for (i = 0; i < res.count_connectors; i++) {
		conn = (struct drm_mode_get_connector){ .connector_id = conns[i] };
		must("GETCONNECTOR", DRM_IOCTL_MODE_GETCONNECTOR, &conn);
		if (conn.connection == 1 && conn.count_modes)
			break;
	}
	if (i == res.count_connectors || conn.count_encoders > 8) {
		fputs("no connected connector\n", stderr);
		return 1;
	}
	conn = (struct drm_mode_get_connector){ .connector_id = conns[i], .modes_ptr = PTR(modes),
						.count_modes = conn.count_modes < 128 ? conn.count_modes : 128,
						.encoders_ptr = PTR(encoders), .count_encoders = conn.count_encoders };
	__u32 room = conn.count_modes;

	must("GETCONNECTOR", DRM_IOCTL_MODE_GETCONNECTOR, &conn);
	if (conn.count_modes > room) {
		fputs("the mode list changed, try again\n", stderr);
		return 1;
	}
	struct drm_mode_modeinfo mode = modes[0];	/* preferred modes come first */

	/* 4. The encoder says which CRTCs can drive this connector. */
	struct drm_mode_get_encoder enc = { .encoder_id = encoders[0] };

	must("GETENCODER", DRM_IOCTL_MODE_GETENCODER, &enc);
	__u32 c = 0;

	while (c < res.count_crtcs && !(enc.possible_crtcs & (1u << c)))
		c++;
	if (c == res.count_crtcs)
		return 1;
	printf("connector %u, encoder %u, crtc %u, mode %s, %u kHz\n", conn.connector_id, enc.encoder_id,
	       crtcs[c], mode.name, mode.clock);

	/* 5. Save the old state, then set the mode with the first buffer. */
	struct drm_mode_crtc old = { .crtc_id = crtcs[c] };
	struct buffer buf[2] = { create(mode.hdisplay, mode.vdisplay), create(mode.hdisplay, mode.vdisplay) };
	struct drm_mode_crtc set = { .crtc_id = crtcs[c], .fb_id = buf[0].fb, .mode = mode, .mode_valid = 1,
				     .set_connectors_ptr = PTR(&conn.connector_id), .count_connectors = 1 };

	must("GETCRTC", DRM_IOCTL_MODE_GETCRTC, &old);
	draw(&buf[0], mode.hdisplay, mode.vdisplay, 0);
	must("SETCRTC", DRM_IOCTL_MODE_SETCRTC, &set);

	/* 6. Draw in the back buffer, flip, wait for the event. */
	__u64 first = 0, last = 0;

	for (int f = 1; f <= frames; f++) {
		struct buffer *back = &buf[f & 1];
		struct drm_mode_crtc_page_flip flip = { .crtc_id = crtcs[c], .fb_id = back->fb,
							.flags = DRM_MODE_PAGE_FLIP_EVENT, .user_data = f };
		struct pollfd p = { .fd = card, .events = POLLIN };
		char events[1024];

		draw(back, mode.hdisplay, mode.vdisplay, f);
		must("PAGE_FLIP", DRM_IOCTL_MODE_PAGE_FLIP, &flip);
		if (poll(&p, 1, 1000) != 1) {
			fputs("no flip event\n", stderr);
			break;
		}
		ssize_t n = read(card, events, sizeof(events));	/* only complete events */

		for (ssize_t o = 0; o < n;) {
			struct drm_event_vblank *e = (void *)(events + o);

			if (e->base.type == DRM_EVENT_FLIP_COMPLETE) {
				last = e->tv_sec * 1000000ull + e->tv_usec;
				if (!first)
					first = last;
				done++;
			}
			o += e->base.length;
		}
	}
	printf("%d flips, %.1f per second\n", done, last > first ? (done - 1) * 1e6 / (last - first) : 0.0);

	/* 7. Wait for one vblank without a flip. Some virtual drivers have no vblank. */
	union drm_wait_vblank w = { .request = { .type = _DRM_VBLANK_RELATIVE, .sequence = 1 } };

	if (call(DRM_IOCTL_WAIT_VBLANK, &w) < 0)
		printf("WAIT_VBLANK: %s\n", strerror(errno));
	else
		printf("vblank sequence %u\n", w.reply.sequence);

	if (old.mode_valid) {
		old.set_connectors_ptr = PTR(&conn.connector_id);
		old.count_connectors = 1;
		call(DRM_IOCTL_MODE_SETCRTC, &old);
	}
	destroy(&buf[0]);
	destroy(&buf[1]);
	return done == frames ? 0 : 1;
}
