/* yuv-cuda.c - CUDA with the driver API: it loads PTX at run time.
 *   cc -O2 -Wall -Wextra -o yuv-cuda yuv-cuda.c -l:libcuda.so.1
 *   ./yuv-cuda yuyv.ptx
 * libcuda comes with the NVIDIA driver, so the CUDA Toolkit is not needed at run time.
 * With the Toolkit, include <cuda.h> instead of the prototypes below.
 */
#include "bench.h"

typedef int CUdevice;
typedef unsigned long long CUdeviceptr;
typedef struct CUctx_st *CUcontext;
typedef struct CUmod_st *CUmodule;
typedef struct CUfunc_st *CUfunction;
typedef struct CUstream_st *CUstream;
int cuInit(unsigned int), cuDriverGetVersion(int *), cuDeviceGet(CUdevice *, int);
int cuDeviceGetName(char *, int, CUdevice), cuCtxCreate_v2(CUcontext *, unsigned int, CUdevice);
int cuCtxDestroy_v2(CUcontext), cuCtxSynchronize(void);
int cuModuleLoadData(CUmodule *, const void *), cuModuleGetFunction(CUfunction *, CUmodule, const char *);
int cuMemAlloc_v2(CUdeviceptr *, size_t), cuMemHostRegister_v2(void *, size_t, unsigned int);
int cuMemcpyHtoD_v2(CUdeviceptr, const void *, size_t), cuMemcpyDtoH_v2(void *, CUdeviceptr, size_t);
int cuLaunchKernel(CUfunction, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, CUstream,
		   void **, void **);
int cuGetErrorName(int, const char **);

#define CU(call) do { int e_ = (call); const char *n_ = "?"; \
	if (e_) { cuGetErrorName(e_, &n_); fprintf(stderr, "%s: %s\n", #call, n_); exit(1); } } while (0)

int main(int argc, char **argv)
{
	uint8_t *in = make_frame(), *out = malloc(OUT_SIZE);
	static char ptx[262144];
	FILE *f = fopen(argc > 1 ? argv[1] : "yuyv.ptx", "rb");
	int version, groups = W * H / 2, block = 256;
	char name[96], label[128];
	CUdevice dev;
	CUcontext ctx;
	CUmodule mod;
	CUfunction fn;
	CUdeviceptr a, b;

	if (!f || !fread(ptx, 1, sizeof(ptx) - 1, f))
		return perror("PTX file"), 1;
	fclose(f);
	CU(cuInit(0));
	CU(cuDriverGetVersion(&version));
	CU(cuDeviceGet(&dev, 0));
	CU(cuDeviceGetName(name, sizeof(name), dev));
	CU(cuCtxCreate_v2(&ctx, 0, dev));
	CU(cuModuleLoadData(&mod, ptx));		/* PTX to machine code, in the driver */
	CU(cuModuleGetFunction(&fn, mod, "yuyv_to_rgba"));
	CU(cuMemAlloc_v2(&a, IN_SIZE));
	CU(cuMemAlloc_v2(&b, OUT_SIZE));
	CU(cuMemHostRegister_v2(in, IN_SIZE, 0));	/* locked pages: DMA without a copy */
	CU(cuMemHostRegister_v2(out, OUT_SIZE, 0));

	void *args[] = { &a, &b, &groups };
	double t = 0, kernel_ms = 0;

	for (int i = -1; i < RUNS; i++) {
		if (i == 0)
			t = now_ms(), kernel_ms = 0;
		CU(cuMemcpyHtoD_v2(a, in, IN_SIZE));
		CU(cuCtxSynchronize());
		double k = now_ms();

		CU(cuLaunchKernel(fn, (groups + block - 1) / block, 1, 1, block, 1, 1, 0, NULL, args, NULL));
		CU(cuCtxSynchronize());
		kernel_ms += now_ms() - k;
		CU(cuMemcpyDtoH_v2(out, b, OUT_SIZE));
	}
	t = (now_ms() - t) / RUNS;
	snprintf(label, sizeof(label), "CUDA %d.%d, %s", version / 1000, version % 1000 / 10, name);
	int bad = report(label, in, out, t, kernel_ms / RUNS);

	cuCtxDestroy_v2(ctx);				/* frees the module and the memory */
	return bad;
}
