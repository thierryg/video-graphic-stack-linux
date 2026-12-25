/* yuv-cl.c - OpenCL host program: run yuyv.cl on every device of every platform.
 *   cc -O2 -Wall -Wextra -o yuv-cl yuv-cl.c -lOpenCL      (packages ocl-icd-opencl-dev, opencl-c-headers)
 *   ./yuv-cl [yuyv.cl]
 */
#define CL_TARGET_OPENCL_VERSION 120
#include "bench.h"
#include <CL/cl.h>

static void check(cl_int e, const char *what)
{
	if (e != CL_SUCCESS) {
		fprintf(stderr, "%s: OpenCL error %d\n", what, e);
		exit(1);
	}
}

static char *load(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *s = calloc(1, 65536);

	if (!f || !s || !fread(s, 1, 65535, f)) {
		perror(path);
		exit(1);
	}
	fclose(f);
	return s;
}

static int run(cl_device_id dev, const char *source, const uint8_t *in, uint8_t *out)
{
	char name[128], label[160], log[4096] = "";
	cl_int e;

	clGetDeviceInfo(dev, CL_DEVICE_NAME, sizeof(name), name, NULL);
	cl_context ctx = clCreateContext(NULL, 1, &dev, NULL, NULL, &e);

	check(e, "clCreateContext");
	cl_command_queue q = clCreateCommandQueue(ctx, dev, CL_QUEUE_PROFILING_ENABLE, &e);

	check(e, "clCreateCommandQueue");
	cl_program prog = clCreateProgramWithSource(ctx, 1, &source, NULL, &e);

	check(e, "clCreateProgramWithSource");
	e = clBuildProgram(prog, 1, &dev, "", NULL, NULL);	/* the driver compiles here */
	if (e != CL_SUCCESS) {
		clGetProgramBuildInfo(prog, dev, CL_PROGRAM_BUILD_LOG, sizeof(log), log, NULL);
		fputs(log, stderr);
	}
	check(e, "clBuildProgram");
	cl_kernel k = clCreateKernel(prog, "yuyv_to_rgba", &e);

	check(e, "clCreateKernel");
	cl_mem a = clCreateBuffer(ctx, CL_MEM_READ_ONLY, IN_SIZE, NULL, &e);

	check(e, "clCreateBuffer");
	cl_mem b = clCreateBuffer(ctx, CL_MEM_WRITE_ONLY, OUT_SIZE, NULL, &e);

	check(e, "clCreateBuffer");
	check(clSetKernelArg(k, 0, sizeof(a), &a), "clSetKernelArg");
	check(clSetKernelArg(k, 1, sizeof(b), &b), "clSetKernelArg");

	size_t items = W * H / 2;
	double kernel_ms = 0, t = 0;

	for (int i = -1; i < RUNS; i++) {		/* run -1 warms up */
		cl_event ev;
		cl_ulong start, end;

		if (i == 0)
			t = now_ms();
		check(clEnqueueWriteBuffer(q, a, CL_FALSE, 0, IN_SIZE, in, 0, NULL, NULL), "write");
		check(clEnqueueNDRangeKernel(q, k, 1, NULL, &items, NULL, 0, NULL, &ev), "kernel");
		check(clEnqueueReadBuffer(q, b, CL_TRUE, 0, OUT_SIZE, out, 0, NULL, NULL), "read");
		clGetEventProfilingInfo(ev, CL_PROFILING_COMMAND_START, sizeof(start), &start, NULL);
		clGetEventProfilingInfo(ev, CL_PROFILING_COMMAND_END, sizeof(end), &end, NULL);
		if (i >= 0)
			kernel_ms += (end - start) / 1e6;
		clReleaseEvent(ev);
	}
	t = (now_ms() - t) / RUNS;
	snprintf(label, sizeof(label), "OpenCL, %s", name);
	int bad = report(label, in, out, t, kernel_ms / RUNS);

	clReleaseMemObject(a), clReleaseMemObject(b), clReleaseKernel(k), clReleaseProgram(prog);
	clReleaseCommandQueue(q), clReleaseContext(ctx);
	return bad;
}

int main(int argc, char **argv)
{
	cl_platform_id platforms[8];
	cl_uint np = 0;
	int bad = 0;
	char *source = load(argc > 1 ? argv[1] : "yuyv.cl");
	uint8_t *in = make_frame(), *out = malloc(OUT_SIZE);

	if (clGetPlatformIDs(8, platforms, &np) != CL_SUCCESS || !np)
		return fputs("no OpenCL platform: see /etc/OpenCL/vendors\n", stderr), 1;
	for (cl_uint p = 0; p < np && p < 8; p++) {
		cl_device_id devs[8];
		cl_uint nd = 0;

		if (clGetDeviceIDs(platforms[p], CL_DEVICE_TYPE_ALL, 8, devs, &nd) != CL_SUCCESS)
			continue;
		for (cl_uint d = 0; d < nd && d < 8; d++)
			bad |= run(devs[d], source, in, out);
	}
	return bad;
}
