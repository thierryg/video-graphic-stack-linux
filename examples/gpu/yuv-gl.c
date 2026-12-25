/* yuv-gl.c - OpenGL ES 3.1 without a window: fragment shader, then compute shader.
 *   cc -O2 -Wall -Wextra -o yuv-gl yuv-gl.c -lEGL -lGLESv2
 *   ./yuv-gl [out.ppm]        environment: LIBGL_ALWAYS_SOFTWARE=1, DRI_PRIME=1
 */
#include "bench.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

static void fail(const char *what)
{
	fprintf(stderr, "%s failed (EGL 0x%x, GL 0x%x)\n", what, eglGetError(), glGetError());
	exit(1);
}

static GLuint compile(GLenum type, const char *src)
{
	GLuint s = glCreateShader(type);
	GLint ok;
	char log[2048];

	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(s, sizeof(log), NULL, log);
		fputs(log, stderr);
		fail("glCompileShader");
	}
	return s;
}

static GLuint program(const char *a, GLenum ta, const char *b, GLenum tb)
{
	GLuint p = glCreateProgram();
	GLint ok;

	glAttachShader(p, compile(ta, a));
	if (b)
		glAttachShader(p, compile(tb, b));
	glLinkProgram(p);
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok)
		fail("glLinkProgram");
	return p;
}

/* One triangle that covers the screen: no vertex buffer, no diagonal seam. */
static const char vertex[] =
	"#version 310 es\n"
	"void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0;\n"
	"              gl_Position = vec4(p, 0.0, 1.0); }\n";

#define PIXEL "ivec3 rgb(int y, int u, int v) {\n" \
	"  int c = 298 * (y - 16) + 128, d = u - 128, e = v - 128;\n" \
	"  return clamp(ivec3(c + 409 * e, c - 100 * d - 208 * e, c + 516 * d) >> 8, 0, 255); }\n"

/* The YUYV frame is an integer RGBA texture of half width: one texel = Y0 U Y1 V. */
static const char fragment[] =
	"#version 310 es\n"
	"precision highp float; precision highp int; precision highp usampler2D;\n"
	"uniform usampler2D frame; out vec4 color;\n" PIXEL
	"void main() { ivec2 p = ivec2(gl_FragCoord.xy);\n"
	"  ivec4 t = ivec4(texelFetch(frame, ivec2(p.x / 2, p.y), 0));\n"
	"  color = vec4(vec3(rgb((p.x & 1) == 0 ? t.x : t.z, t.y, t.w)) / 255.0, 1.0); }\n";

static const char compute[] =
	"#version 310 es\n"
	"precision highp int; precision highp usampler2D; precision highp image2D;\n"
	"layout(local_size_x = 8, local_size_y = 8) in;\n"
	"uniform usampler2D frame; layout(rgba8, binding = 0) writeonly uniform image2D dst;\n" PIXEL
	"void main() { ivec2 p = ivec2(gl_GlobalInvocationID.xy); ivec4 t = ivec4(texelFetch(frame, p, 0));\n"
	"  imageStore(dst, ivec2(2 * p.x, p.y), vec4(vec3(rgb(t.x, t.y, t.w)) / 255.0, 1.0));\n"
	"  imageStore(dst, ivec2(2 * p.x + 1, p.y), vec4(vec3(rgb(t.z, t.y, t.w)) / 255.0, 1.0)); }\n";

int main(int argc, char **argv)
{
	uint8_t *in = make_frame(), *out = malloc(OUT_SIZE);
	EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	static const EGLint ctx_attr[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE };

	if (!eglInitialize(dpy, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API))
		fail("eglInitialize");
	EGLContext ctx = eglCreateContext(dpy, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctx_attr);

	if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx))
		fail("eglCreateContext");

	GLuint tex[2], fbo, vao, prog[2] = { program(vertex, GL_VERTEX_SHADER, fragment, GL_FRAGMENT_SHADER),
					     program(compute, GL_COMPUTE_SHADER, NULL, 0) };

	glGenTextures(2, tex);
	glBindTexture(GL_TEXTURE_2D, tex[1]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[1], 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		fail("framebuffer");
	glBindTexture(GL_TEXTURE_2D, tex[0]);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8UI, W / 2, H);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);	/* integers cannot be filtered */
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glBindImageTexture(0, tex[1], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
	glViewport(0, 0, W, H);

	int bad = 0;

	for (int m = 0; m < 2; m++) {
		double t = 0, run_ms = 0;
		char label[256];

		glUseProgram(prog[m]);
		memset(out, 0, OUT_SIZE);
		for (int i = -1; i < RUNS; i++) {
			if (i == 0)
				t = now_ms(), run_ms = 0;
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W / 2, H, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, in);
			glFinish();		/* only to measure: glFinish() destroys the parallelism */
			double k = now_ms();

			if (m == 0) {
				glClear(GL_COLOR_BUFFER_BIT);
				glDrawArrays(GL_TRIANGLES, 0, 3);
			} else {
				glDispatchCompute(W / 2 / 8, (H + 7) / 8, 1);
				glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT);
			}
			glFinish();
			run_ms += now_ms() - k;
			glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out);
		}
		t = (now_ms() - t) / RUNS;
		snprintf(label, sizeof(label), "OpenGL ES %s, %s", m ? "compute" : "fragment", (const char *)glGetString(GL_RENDERER));
		bad |= report(label, in, out, t, run_ms / RUNS);
	}
	if (glGetError())
		fail("OpenGL");
	if (argc > 1) {
		FILE *f = fopen(argv[1], "wb");

		if (!f)
			return perror(argv[1]), 1;
		fprintf(f, "P6\n%d %d\n255\n", W, H);
		for (int i = 0; i < W * H; i++)
			fwrite(out + i * 4, 1, 3, f);
		fclose(f);
	}
	eglDestroyContext(dpy, ctx);
	eglTerminate(dpy);
	return bad;
}
