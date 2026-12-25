/* wl-shm-window.c - a complete Wayland client without a toolkit: list globals
 * and outputs, then show an animated xdg_toplevel rendered in shared memory.
 *
 * Build with the Makefile (wayland-scanner generates the xdg-shell glue).
 *   ./wl-shm-window [frames]      0 = until the window is closed
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"

enum { W = 480, H = 270, STRIDE = W * 4, NBUF = 2 };

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm_base;
static struct wl_surface *surface;
static struct wl_buffer *buffer[NBUF];
static int busy[NBUF];
static uint32_t *pixels[NBUF];
static int running = 1, configured, drawn, limit;

/* --- wl_output: one object per monitor --- */
static void out_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
			 int32_t sub, const char *make, const char *model, int32_t transform)
{
	(void)d, (void)o, (void)sub, (void)transform;
	printf("output: %s %s at %d,%d, %dx%d mm\n", make, model, x, y, pw, ph);
}
static void out_mode(void *d, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t mhz)
{
	(void)d, (void)o;
	printf("  mode %dx%d @ %.3f Hz%s\n", w, h, mhz / 1000.0,
	       flags & WL_OUTPUT_MODE_CURRENT ? " (current)" : "");
}
static void out_done(void *d, struct wl_output *o) { (void)d, (void)o; }
static void out_scale(void *d, struct wl_output *o, int32_t s)
{
	(void)d, (void)o;
	printf("  scale %d\n", s);
}
static const struct wl_output_listener output_listener = {
	.geometry = out_geometry, .mode = out_mode, .done = out_done, .scale = out_scale,
};

/* --- xdg_wm_base: a client that does not answer pings is "not responding" --- */
static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial)
{
	(void)d;
	xdg_wm_base_pong(b, serial);
}
static const struct xdg_wm_base_listener wm_listener = { .ping = wm_ping };

/* --- wl_registry: discover and bind the globals --- */
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	(void)d;
	printf("global %2u: %s v%u\n", name, iface, ver);
	if (!strcmp(iface, wl_compositor_interface.name)) {
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	} else if (!strcmp(iface, wl_shm_interface.name)) {
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	} else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		wm_base = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(wm_base, &wm_listener, NULL);
	} else if (!strcmp(iface, wl_output_interface.name)) {
		struct wl_output *o = wl_registry_bind(r, name, &wl_output_interface, ver < 2 ? ver : 2);

		wl_output_add_listener(o, &output_listener, NULL);
	}
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) { (void)d, (void)r, (void)name; }
static const struct wl_registry_listener registry_listener = { reg_global, reg_remove };

/* --- buffers --- */
static void buf_release(void *d, struct wl_buffer *b)
{
	(void)b;
	*(int *)d = 0;		/* the compositor has finished reading it */
}
static const struct wl_buffer_listener buffer_listener = { buf_release };

static void create_buffers(void)
{
	size_t size = (size_t)STRIDE * H * NBUF;
	int fd = memfd_create("wl-shm", MFD_CLOEXEC);

	if (fd < 0 || ftruncate(fd, size) < 0)
		exit(1);
	uint32_t *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

	if (map == MAP_FAILED)
		exit(1);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);	/* the fd crosses the socket */

	for (int i = 0; i < NBUF; i++) {
		pixels[i] = map + i * W * H;
		buffer[i] = wl_shm_pool_create_buffer(pool, i * STRIDE * H, W, H, STRIDE,
						      WL_SHM_FORMAT_XRGB8888);
		wl_buffer_add_listener(buffer[i], &buffer_listener, &busy[i]);
	}
	wl_shm_pool_destroy(pool);
	close(fd);
}

/* --- drawing, paced by frame callbacks --- */
static void draw(void);
static void frame_done(void *d, struct wl_callback *cb, uint32_t ms)
{
	(void)d, (void)ms;
	wl_callback_destroy(cb);
	draw();
}
static const struct wl_callback_listener frame_listener = { frame_done };

static void draw(void)
{
	int i = busy[0] ? 1 : 0;

	if (limit && drawn >= limit) {
		running = 0;
		return;
	}
	if (!busy[i]) {
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
				pixels[i][y * W + x] = (uint32_t)((x + drawn * 2) & 0xff) << 16 |
						       (uint32_t)(y & 0xff) << 8 | 0x60;
		wl_surface_attach(surface, buffer[i], 0, 0);
		wl_surface_damage_buffer(surface, 0, 0, W, H);
		busy[i] = 1;
		drawn++;
	}
	wl_callback_add_listener(wl_surface_frame(surface), &frame_listener, NULL);
	wl_surface_commit(surface);	/* everything above takes effect atomically here */
}

static void surf_configure(void *d, struct xdg_surface *s, uint32_t serial)
{
	(void)d;
	xdg_surface_ack_configure(s, serial);
	if (!configured) {
		configured = 1;
		draw();		/* the first buffer may be attached only after configure */
	}
}
static const struct xdg_surface_listener surf_listener = { surf_configure };

static void top_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st)
{
	(void)d, (void)t, (void)w, (void)h, (void)st;	/* this demo keeps a fixed size */
}
static void top_close(void *d, struct xdg_toplevel *t)
{
	(void)d, (void)t;
	running = 0;
}
static const struct xdg_toplevel_listener top_listener = {
	.configure = top_configure, .close = top_close,
};

int main(int argc, char **argv)
{
	struct wl_display *dpy = wl_display_connect(NULL);

	limit = argc > 1 ? atoi(argv[1]) : 0;
	if (!dpy) {
		fputs("cannot connect: check WAYLAND_DISPLAY and XDG_RUNTIME_DIR\n", stderr);
		return 1;
	}
	wl_registry_add_listener(wl_display_get_registry(dpy), &registry_listener, NULL);
	wl_display_roundtrip(dpy);	/* receive the globals */
	wl_display_roundtrip(dpy);	/* receive the wl_output events */
	if (!compositor || !shm || !wm_base) {
		fputs("a required global is missing\n", stderr);
		return 1;
	}
	create_buffers();
	surface = wl_compositor_create_surface(compositor);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm_base, surface);
	struct xdg_toplevel *top = xdg_surface_get_toplevel(xs);

	xdg_surface_add_listener(xs, &surf_listener, NULL);
	xdg_toplevel_add_listener(top, &top_listener, NULL);
	xdg_toplevel_set_title(top, "Hello from Wayland");
	xdg_toplevel_set_app_id(top, "org.example.wl-shm-window");
	wl_surface_commit(surface);	/* a commit without a buffer requests the configure */
	while (running && wl_display_dispatch(dpy) != -1)
		;
	printf("%d frames presented\n", drawn);
	wl_display_disconnect(dpy);
	return 0;
}
