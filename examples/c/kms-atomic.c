/* kms-atomic.c - show a gradient on the first connected output, without any
 * display server: dumb buffer + atomic mode setting + page-flip events.
 *
 *   cc -O2 -Wall -Wextra -o kms-atomic kms-atomic.c $(pkg-config --cflags --libs libdrm)
 *   ./kms-atomic /dev/dri/card0 [frames]
 *
 * It needs DRM master: run it from a text console (Ctrl+Alt+F3), not from a
 * terminal inside X11 or Wayland.
 */
#include <drm_fourcc.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

struct fb {
	uint32_t handle, pitch, id;
	uint64_t size;
	uint8_t *map;
};

static void die(const char *what)
{
	perror(what);
	exit(EXIT_FAILURE);
}

/* Properties are looked up by name: their ids differ between drivers and boots. */
static uint32_t prop(int fd, uint32_t obj, uint32_t type, const char *name, uint64_t *val)
{
	drmModeObjectProperties *ps = drmModeObjectGetProperties(fd, obj, type);
	uint32_t id = 0;

	for (uint32_t i = 0; ps && !id && i < ps->count_props; i++) {
		drmModePropertyRes *p = drmModeGetProperty(fd, ps->props[i]);

		if (p && !strcmp(p->name, name)) {
			id = p->prop_id;
			if (val)
				*val = ps->prop_values[i];
		}
		drmModeFreeProperty(p);
	}
	drmModeFreeObjectProperties(ps);
	return id;
}

static void add(int fd, drmModeAtomicReq *rq, uint32_t obj, uint32_t type, const char *name,
		uint64_t v)
{
	uint32_t id = prop(fd, obj, type, name, NULL);

	if (!id || drmModeAtomicAddProperty(rq, obj, id, v) < 0) {
		fprintf(stderr, "cannot set property %s\n", name);
		exit(EXIT_FAILURE);
	}
}

static void fb_create(int fd, struct fb *f, uint32_t w, uint32_t h)
{
	uint32_t handles[4] = { 0 }, pitches[4] = { 0 }, offsets[4] = { 0 };
	struct drm_mode_create_dumb cd = { .width = w, .height = h, .bpp = 32 };
	struct drm_mode_map_dumb md = { 0 };

	/* The driver chooses the pitch: never assume width * 4. */
	if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd))
		die("CREATE_DUMB");
	f->handle = cd.handle;
	f->pitch = cd.pitch;
	f->size = cd.size;
	handles[0] = f->handle;
	pitches[0] = f->pitch;
	if (drmModeAddFB2(fd, w, h, DRM_FORMAT_XRGB8888, handles, pitches, offsets, &f->id, 0))
		die("ADDFB2");
	md.handle = f->handle;
	if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md))
		die("MAP_DUMB");
	f->map = mmap(NULL, f->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, md.offset);
	if (f->map == MAP_FAILED)
		die("mmap");
}

static void draw(struct fb *f, uint32_t w, uint32_t h, unsigned int t)
{
	for (uint32_t y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)(f->map + (size_t)y * f->pitch);

		for (uint32_t x = 0; x < w; x++)
			row[x] = (x * 255 / w) << 16 | (y * 255 / h) << 8 | (t & 0xff);
	}
}

static void on_flip(int fd, unsigned int seq, unsigned int s, unsigned int us, void *data)
{
	(void)fd, (void)s, (void)us;
	*(unsigned int *)data = seq;
}

int main(int argc, char **argv)
{
	const char *node = argc > 1 ? argv[1] : "/dev/dri/card0";
	int frames = argc > 2 ? atoi(argv[2]) : 180;
	int fd = open(node, O_RDWR | O_CLOEXEC);

	if (fd < 0)
		die(node);
	if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1)) {
		fputs("this driver has no atomic support\n", stderr);
		return 1;
	}
	if (drmSetMaster(fd))
		die("SET_MASTER (is a display server running?)");

	/* 1. Connector, then a CRTC that one of its encoders can drive. */
	drmModeRes *res = drmModeGetResources(fd);
	drmModeConnector *con = NULL;
	uint32_t crtc = 0, plane = 0;
	int pipe = -1;

	if (!res)
		die("GETRESOURCES");
	for (int i = 0; i < res->count_connectors && !con; i++) {
		con = drmModeGetConnector(fd, res->connectors[i]);
		if (con && (con->connection != DRM_MODE_CONNECTED || !con->count_modes)) {
			drmModeFreeConnector(con);
			con = NULL;
		}
	}
	if (!con) {
		fputs("no connected output\n", stderr);
		return 1;
	}
	for (int e = 0; e < con->count_encoders && pipe < 0; e++) {
		drmModeEncoder *enc = drmModeGetEncoder(fd, con->encoders[e]);

		for (int i = 0; enc && i < res->count_crtcs && pipe < 0; i++)
			if (enc->possible_crtcs & (1u << i)) {
				pipe = i;
				crtc = res->crtcs[i];
			}
		drmModeFreeEncoder(enc);
	}
	if (pipe < 0) {
		fputs("no CRTC for this connector\n", stderr);
		return 1;
	}
	/* 2. The primary plane of that CRTC. */
	drmModePlaneRes *pr = drmModeGetPlaneResources(fd);

	for (uint32_t i = 0; pr && i < pr->count_planes && !plane; i++) {
		drmModePlane *p = drmModeGetPlane(fd, pr->planes[i]);
		uint64_t type = 0;

		if (p && p->possible_crtcs & (1u << pipe) &&
		    prop(fd, p->plane_id, DRM_MODE_OBJECT_PLANE, "type", &type) &&
		    type == DRM_PLANE_TYPE_PRIMARY)
			plane = p->plane_id;
		drmModeFreePlane(p);
	}
	if (!plane) {
		fputs("no primary plane\n", stderr);
		return 1;
	}
	drmModeModeInfo mode = con->modes[0];
	uint32_t w = mode.hdisplay, h = mode.vdisplay, blob;
	struct fb fb[2] = { 0 };

	printf("connector %u, CRTC %u, plane %u, mode %s\n", con->connector_id, crtc, plane, mode.name);
	for (int i = 0; i < 2; i++)
		fb_create(fd, &fb[i], w, h);
	draw(&fb[0], w, h, 0);
	if (drmModeCreatePropertyBlob(fd, &mode, sizeof(mode), &blob))
		die("CREATEPROPBLOB");

	/* 3. One commit describes the whole pipeline. TEST_ONLY checks it first. */
	drmModeAtomicReq *rq = drmModeAtomicAlloc();

	add(fd, rq, con->connector_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", crtc);
	add(fd, rq, crtc, DRM_MODE_OBJECT_CRTC, "MODE_ID", blob);
	add(fd, rq, crtc, DRM_MODE_OBJECT_CRTC, "ACTIVE", 1);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "FB_ID", fb[0].id);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_ID", crtc);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "SRC_X", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "SRC_Y", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "SRC_W", (uint64_t)w << 16);	/* 16.16 fixed point */
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "SRC_H", (uint64_t)h << 16);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_X", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_Y", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_W", w);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_H", h);
	if (drmModeAtomicCommit(fd, rq, DRM_MODE_ATOMIC_TEST_ONLY | DRM_MODE_ATOMIC_ALLOW_MODESET, NULL))
		die("atomic TEST_ONLY");
	if (drmModeAtomicCommit(fd, rq, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL))
		die("atomic modeset");
	drmModeAtomicFree(rq);

	/* 4. Double buffering: draw the back buffer, flip, wait for the event. */
	unsigned int seq = 0, first = 0;

	for (int n = 1; n <= frames; n++) {
		struct fb *back = &fb[n & 1];
		drmEventContext ev = { .version = 2, .page_flip_handler = on_flip };
		struct pollfd pfd = { .fd = fd, .events = POLLIN };

		draw(back, w, h, n);
		rq = drmModeAtomicAlloc();
		add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "FB_ID", back->id);
		if (drmModeAtomicCommit(fd, rq, DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT, &seq))
			die("atomic flip");
		drmModeAtomicFree(rq);
		if (poll(&pfd, 1, 1000) <= 0) {
			fputs("no page-flip event\n", stderr);
			return 1;
		}
		drmHandleEvent(fd, &ev);
		if (n == 1)
			first = seq;
	}
	printf("%d flips, vblank counter advanced by %u\n", frames, seq - first);

	/* 5. Switch the pipeline off and release everything. */
	rq = drmModeAtomicAlloc();
	add(fd, rq, con->connector_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", 0);
	add(fd, rq, crtc, DRM_MODE_OBJECT_CRTC, "MODE_ID", 0);
	add(fd, rq, crtc, DRM_MODE_OBJECT_CRTC, "ACTIVE", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "FB_ID", 0);
	add(fd, rq, plane, DRM_MODE_OBJECT_PLANE, "CRTC_ID", 0);
	drmModeAtomicCommit(fd, rq, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	drmModeAtomicFree(rq);
	for (int i = 0; i < 2; i++) {
		struct drm_mode_destroy_dumb dd = { .handle = fb[i].handle };

		munmap(fb[i].map, fb[i].size);
		drmModeRmFB(fd, fb[i].id);
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
	}
	drmModeDestroyPropertyBlob(fd, blob);
	drmModeFreePlaneResources(pr);
	drmModeFreeConnector(con);
	drmModeFreeResources(res);
	drmDropMaster(fd);
	close(fd);
	return 0;
}
