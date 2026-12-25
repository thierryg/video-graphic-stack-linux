/* gl-camera.c - camera to OpenGL ES, off-screen or in a Wayland window.
 *
 *   ./gl-camera /dev/video0 640 480 60 copy   [out.ppm]     upload each frame
 *   ./gl-camera /dev/video0 640 480 60 dmabuf [out.ppm]     import the V4L2 buffers, no copy
 *   ./gl-camera /dev/video0 640 480 60 window               show it (Wayland)
 *
 * "copy" and "window" convert YUYV in the shader. In "dmabuf", the driver of the
 * GPU converts: the extension GL_OES_EGL_image_external returns RGB.
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <drm_fourcc.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include "xdg-shell-client-protocol.h"

enum { BUFFERS = 4 };

static void fail(const char *what)
{
	fprintf(stderr, "%s failed (errno %s, EGL 0x%x, GL 0x%x)\n", what, strerror(errno), eglGetError(), glGetError());
	exit(1);
}

/* ---- camera ------------------------------------------------------------ */
static int cam;
static void *map[BUFFERS];
static int dmabuf[BUFFERS];
static struct v4l2_format fmt = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE };

static void camera_start(const char *dev, int w, int h)
{
	struct v4l2_requestbuffers rb = { .count = BUFFERS, .type = fmt.type, .memory = V4L2_MEMORY_MMAP };

	cam = open(dev, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	fmt.fmt.pix = (struct v4l2_pix_format){ .width = w, .height = h, .pixelformat = V4L2_PIX_FMT_YUYV,
						.field = V4L2_FIELD_NONE };
	if (cam < 0 || ioctl(cam, VIDIOC_S_FMT, &fmt) < 0 || fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV)
		fail("camera format");
	struct v4l2_streamparm sp = { .type = fmt.type, .parm.capture.timeperframe = { 1, 30 } };

	ioctl(cam, VIDIOC_S_PARM, &sp);		/* ask for 30 fps; the driver may choose another rate */
	if (ioctl(cam, VIDIOC_REQBUFS, &rb) < 0 || rb.count != BUFFERS)
		fail("REQBUFS");
	for (int i = 0; i < BUFFERS; i++) {
		struct v4l2_buffer b = { .index = i, .type = fmt.type, .memory = V4L2_MEMORY_MMAP };
		struct v4l2_exportbuffer e = { .type = fmt.type, .index = i, .flags = O_RDONLY | O_CLOEXEC };

		if (ioctl(cam, VIDIOC_QUERYBUF, &b) < 0)
			fail("QUERYBUF");
		map[i] = mmap(NULL, b.length, PROT_READ, MAP_SHARED, cam, b.m.offset);
		dmabuf[i] = ioctl(cam, VIDIOC_EXPBUF, &e) < 0 ? -1 : e.fd;
		if (map[i] == MAP_FAILED || ioctl(cam, VIDIOC_QBUF, &b) < 0)
			fail("QBUF");
	}
	if (ioctl(cam, VIDIOC_STREAMON, &fmt.type) < 0)
		fail("STREAMON");
}

/* Return the NEWEST frame: give the older ones back. This keeps the latency low. */
static struct v4l2_buffer camera_newest(int *dropped)
{
	struct pollfd p = { .fd = cam, .events = POLLIN };
	struct v4l2_buffer newest, b;
	int have = 0;

	while (!have) {
		if (poll(&p, 1, 2000) != 1)
			fail("no frame");
		for (;;) {
			b = (struct v4l2_buffer){ .type = fmt.type, .memory = V4L2_MEMORY_MMAP };
			if (ioctl(cam, VIDIOC_DQBUF, &b) < 0)
				break;
			if (have) {
				ioctl(cam, VIDIOC_QBUF, &newest);
				(*dropped)++;
			}
			newest = b;
			have = 1;
		}
	}
	return newest;
}

/* ---- window ------------------------------------------------------------ */
static struct wl_compositor *compositor;
static struct xdg_wm_base *shell;
static int closed;

static void on_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version)
{
	(void)d, (void)version;
	if (!strcmp(iface, "wl_compositor"))
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "xdg_wm_base"))
		shell = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
}
static void on_remove(void *d, struct wl_registry *r, uint32_t name) { (void)d, (void)r, (void)name; }
static const struct wl_registry_listener registry_listener = { on_global, on_remove };
static void on_ping(void *d, struct xdg_wm_base *s, uint32_t serial) { (void)d; xdg_wm_base_pong(s, serial); }
static const struct xdg_wm_base_listener shell_listener = { on_ping };
static void on_configure(void *d, struct xdg_surface *s, uint32_t serial) { (void)d; xdg_surface_ack_configure(s, serial); }
static const struct xdg_surface_listener surface_listener = { on_configure };
static void on_size(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *a)
{
	(void)d, (void)t, (void)w, (void)h, (void)a;	/* a real program resizes here */
}
static void on_close(void *d, struct xdg_toplevel *t) { (void)d, (void)t; closed = 1; }
static const struct xdg_toplevel_listener top_listener = { .configure = on_size, .close = on_close };

static struct wl_egl_window *window_create(struct wl_display *wl, int w, int h)
{
	wl_registry_add_listener(wl_display_get_registry(wl), &registry_listener, NULL);
	wl_display_roundtrip(wl);
	if (!compositor || !shell)
		fail("Wayland globals");
	struct wl_surface *s = wl_compositor_create_surface(compositor);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(shell, s);
	struct xdg_toplevel *top = xdg_surface_get_toplevel(xs);

	xdg_wm_base_add_listener(shell, &shell_listener, NULL);
	xdg_surface_add_listener(xs, &surface_listener, NULL);
	xdg_toplevel_add_listener(top, &top_listener, NULL);
	xdg_toplevel_set_title(top, "gl-camera");
	wl_surface_commit(s);
	wl_display_roundtrip(wl);
	return wl_egl_window_create(s, w, h);
}

/* ---- OpenGL ------------------------------------------------------------ */
static GLuint shader(GLenum type, const char *src)
{
	GLuint s = glCreateShader(type);
	GLint ok;
	char log[1024];

	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(s, sizeof(log), NULL, log);
		fputs(log, stderr);
		fail("shader");
	}
	return s;
}

static const char vs[] = "#version 300 es\n"
	"out vec2 uv; uniform float flip;\n"
	"void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0;\n"
	"  uv = vec2(p.x, flip > 0.0 ? 1.0 - p.y : p.y); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";

static const char fs_yuyv[] = "#version 300 es\n"
	"precision highp float; uniform sampler2D frame; in vec2 uv; out vec4 color;\n"
	"void main() { ivec2 s = textureSize(frame, 0); ivec2 p = ivec2(uv * vec2(s.x * 2, s.y));\n"
	"  vec4 t = texelFetch(frame, ivec2(p.x / 2, p.y), 0);\n"
	"  float y = 1.164 * (((p.x & 1) == 0 ? t.r : t.b) - 0.0627); vec2 c = t.ga - 0.502;\n"
	"  color = vec4(y + 1.596 * c.y, y - 0.392 * c.x - 0.813 * c.y, y + 2.017 * c.x, 1.0); }\n";

static const char fs_external[] = "#version 300 es\n"
	"#extension GL_OES_EGL_image_external_essl3 : require\n"
	"precision highp float; uniform samplerExternalOES frame; in vec2 uv; out vec4 color;\n"
	"void main() { color = vec4(texture(frame, uv).rgb, 1.0); }\n";

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
	if (argc < 6) {
		fputs("usage: gl-camera DEVICE WIDTH HEIGHT FRAMES copy|dmabuf|window [out.ppm]\n", stderr);
		return 2;
	}
	int frames = atoi(argv[4]), import = !strcmp(argv[5], "dmabuf"), window = !strcmp(argv[5], "window");

	camera_start(argv[1], atoi(argv[2]), atoi(argv[3]));
	int w = fmt.fmt.pix.width, h = fmt.fmt.pix.height, stride = fmt.fmt.pix.bytesperline;
	struct wl_display *wl = window ? wl_display_connect(NULL) : NULL;

	if (window && !wl)
		fail("wl_display_connect");
	EGLDisplay dpy = window ? eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, wl, NULL)
				: eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
	static const EGLint cfga[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
				       EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
	EGLConfig cfg = EGL_NO_CONFIG_KHR;
	EGLSurface surf = EGL_NO_SURFACE;
	EGLint n = 0;

	if (!eglInitialize(dpy, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API))
		fail("eglInitialize");
	if (window) {
		if (!eglChooseConfig(dpy, cfga, &cfg, 1, &n) || !n)
			fail("eglChooseConfig");
		surf = eglCreatePlatformWindowSurface(dpy, cfg, window_create(wl, w, h), NULL);
	}
	EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ca);

	if (!eglMakeCurrent(dpy, surf, surf, ctx))
		fail("eglMakeCurrent");

	/* Buffers: import each V4L2 buffer once, not once per frame. */
	GLuint tex[BUFFERS], target = import ? GL_TEXTURE_EXTERNAL_OES : GL_TEXTURE_2D;

	glGenTextures(BUFFERS, tex);
	for (int i = 0; i < BUFFERS; i++) {
		glBindTexture(target, tex[i]);
		glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		if (!import) {
			glTexStorage2D(target, 1, GL_RGBA8, w / 2, h);
			continue;
		}
		PFNEGLCREATEIMAGEKHRPROC create = (void *)eglGetProcAddress("eglCreateImageKHR");
		void (*bind)(GLenum, GLeglImageOES) = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
		const EGLint a[] = { EGL_WIDTH, w, EGL_HEIGHT, h, EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_YUYV,
				     EGL_DMA_BUF_PLANE0_FD_EXT, dmabuf[i], EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
				     EGL_DMA_BUF_PLANE0_PITCH_EXT, stride,
				     EGL_YUV_COLOR_SPACE_HINT_EXT, EGL_ITU_REC601_EXT,
				     EGL_SAMPLE_RANGE_HINT_EXT, EGL_YUV_NARROW_RANGE_EXT, EGL_NONE };
		EGLImageKHR img = create ? create(dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a) : EGL_NO_IMAGE_KHR;

		if (img == EGL_NO_IMAGE_KHR)
			fail("dma-buf import (does this driver support it?)");
		bind(target, img);
	}

	GLuint prog = glCreateProgram(), vao, fbo = 0, rb;

	glAttachShader(prog, shader(GL_VERTEX_SHADER, vs));
	glAttachShader(prog, shader(GL_FRAGMENT_SHADER, import ? fs_external : fs_yuyv));
	glLinkProgram(prog);
	glUseProgram(prog);
	glUniform1f(glGetUniformLocation(prog, "flip"), window);	/* the origin of a window is at the bottom */
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	if (!window) {
		glGenFramebuffers(1, &fbo);
		glGenRenderbuffers(1, &rb);
		glBindRenderbuffer(GL_RENDERBUFFER, rb);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
	}
	glViewport(0, 0, w, h);

	double start = 0, busy = 0, age = 0;
	int dropped = 0, done = 0;

	for (; done < frames && !closed; done++) {
		struct v4l2_buffer b = camera_newest(&dropped);
		double t = now();

		if (!done)
			start = t;
		age += t - (b.timestamp.tv_sec + b.timestamp.tv_usec / 1e6);
		glBindTexture(target, tex[b.index]);
		if (!import) {
			glPixelStorei(GL_UNPACK_ROW_LENGTH, stride / 4);
			glTexSubImage2D(target, 0, 0, 0, w / 2, h, GL_RGBA, GL_UNSIGNED_BYTE, map[b.index]);
		}
		glDrawArrays(GL_TRIANGLES, 0, 3);
		if (window) {
			eglSwapBuffers(dpy, surf);		/* waits for the compositor */
			wl_display_dispatch_pending(wl);
		} else {
			glFinish();
		}
		busy += now() - t;
		/* The GPU no longer reads the buffer: the camera can write to it again. */
		if (import && window)
			glFinish();
		ioctl(cam, VIDIOC_QBUF, &b);
	}
	if (glGetError() || !done)
		fail("OpenGL");
	printf("%s, %s: %d frames %dx%d, %.1f fps, %d dropped, %.2f ms per frame, frame age %.2f ms\n", argv[5],
	       (const char *)glGetString(GL_RENDERER), done, w, h, done > 1 ? (done - 1) / (now() - start) : 0, dropped,
	       busy * 1e3 / done, age * 1e3 / done);
	if (argc > 6 && !window) {
		uint8_t *px = malloc(w * h * 4);
		FILE *f = fopen(argv[6], "wb");

		if (!px || !f)
			fail(argv[6]);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
		fprintf(f, "P6\n%d %d\n255\n", w, h);
		for (int i = 0; i < w * h; i++)
			fwrite(px + i * 4, 1, 3, f);
		fclose(f);
	}
	return 0;
}
