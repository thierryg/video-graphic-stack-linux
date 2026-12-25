/* gbm-egl.c - render off-screen on a DRM render node: GBM -> EGL -> OpenGL ES,
 * without a display server, then export the buffer as a dma-buf.
 *
 *   cc -O2 -Wall -Wextra -o gbm-egl gbm-egl.c $(pkg-config --cflags --libs gbm egl glesv2)
 *   ./gbm-egl /dev/dri/renderD128 out.ppm
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <fcntl.h>
#include <gbm.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum { W = 320, H = 240 };

static void fail(const char *what)
{
	fprintf(stderr, "%s failed (EGL 0x%x)\n", what, eglGetError());
	exit(1);
}

static GLuint shader(GLenum type, const char *src)
{
	GLuint s = glCreateShader(type);
	GLint ok;

	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok)
		fail("glCompileShader");
	return s;
}

int main(int argc, char **argv)
{
	int fd = open(argc > 1 ? argv[1] : "/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
	struct gbm_device *gbm = fd < 0 ? NULL : gbm_create_device(fd);

	if (!gbm)
		fail("gbm_create_device");
	EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, NULL);
	EGLint major, minor, n;

	if (!eglInitialize(dpy, &major, &minor))
		fail("eglInitialize");
	eglBindAPI(EGL_OPENGL_ES_API);
	static const EGLint cfg_attr[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE,
		EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
	EGLConfig cfgs[64], cfg = NULL;

	eglChooseConfig(dpy, cfg_attr, cfgs, 64, &n);
	for (int i = 0; i < n && !cfg; i++) {
		EGLint id;

		/* The EGL config must match the format of the GBM surface. */
		if (eglGetConfigAttrib(dpy, cfgs[i], EGL_NATIVE_VISUAL_ID, &id) &&
		    id == GBM_FORMAT_XRGB8888)
			cfg = cfgs[i];
	}
	if (!cfg)
		fail("eglChooseConfig");
	struct gbm_surface *gs = gbm_surface_create(gbm, W, H, GBM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING);
	EGLSurface surf = eglCreatePlatformWindowSurface(dpy, cfg, gs, NULL);
	static const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);

	if (!eglMakeCurrent(dpy, surf, surf, ctx))
		fail("eglMakeCurrent");
	printf("EGL %d.%d (%s)\nGL renderer: %s\nGL version:  %s\n", major, minor,
	       eglQueryString(dpy, EGL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));

	GLuint prog = glCreateProgram();

	glAttachShader(prog, shader(GL_VERTEX_SHADER,
		"attribute vec2 pos; attribute vec3 col; varying vec3 v;"
		"void main() { v = col; gl_Position = vec4(pos, 0.0, 1.0); }"));
	glAttachShader(prog, shader(GL_FRAGMENT_SHADER,
		"precision mediump float; varying vec3 v;"
		"void main() { gl_FragColor = vec4(v, 1.0); }"));
	glBindAttribLocation(prog, 0, "pos");
	glBindAttribLocation(prog, 1, "col");
	glLinkProgram(prog);
	glUseProgram(prog);
	static const GLfloat v[] = {	/* x, y, r, g, b */
		0.0f, 0.8f, 1, 0, 0,  -0.8f, -0.8f, 0, 1, 0,  0.8f, -0.8f, 0, 0, 1 };

	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(*v), v);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(*v), v + 2);
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glViewport(0, 0, W, H);
	glClearColor(0.1f, 0.1f, 0.15f, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	static unsigned char rgba[W * H * 4];

	glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	eglSwapBuffers(dpy, surf);

	/* The rendered buffer can go to KMS, V4L2 or another process with no copy. */
	struct gbm_bo *bo = gbm_surface_lock_front_buffer(gs);

	if (bo) {
		int dmabuf = gbm_bo_get_fd(bo);

		printf("dma-buf fd %d, stride %u, modifier 0x%" PRIx64 "\n", dmabuf,
		       gbm_bo_get_stride(bo), gbm_bo_get_modifier(bo));
		if (dmabuf >= 0)
			close(dmabuf);
		gbm_surface_release_buffer(gs, bo);
	}
	if (argc > 2) {
		FILE *f = fopen(argv[2], "wb");

		if (!f)
			return 1;
		fprintf(f, "P6\n%d %d\n255\n", W, H);
		for (int y = H - 1; y >= 0; y--)	/* OpenGL's origin is bottom-left */
			for (int x = 0; x < W; x++)
				fwrite(rgba + (y * W + x) * 4, 1, 3, f);
		fclose(f);
	}
	eglDestroyContext(dpy, ctx);
	eglDestroySurface(dpy, surf);
	gbm_surface_destroy(gs);
	eglTerminate(dpy);
	gbm_device_destroy(gbm);
	close(fd);
	return 0;
}
