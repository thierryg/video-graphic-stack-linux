/* yuyv.cu - the CUDA kernel. Two ways to compile it to PTX:
 *   nvcc -ptx -o yuyv.ptx yuyv.cu
 *   clang -x cuda --cuda-device-only --cuda-gpu-arch=sm_75 -nocudainc -nocudalib -O3 -S -o yuyv.ptx yuyv.cu
 * The second one does not need the CUDA Toolkit. The driver compiles PTX for the GPU.
 */
#ifdef __clang__			/* no CUDA headers: define the few words that we use */
#define __global__ __attribute__((global))
#define __device__ __attribute__((device))
#define THREAD (__nvvm_read_ptx_sreg_ctaid_x() * __nvvm_read_ptx_sreg_ntid_x() + __nvvm_read_ptx_sreg_tid_x())
#else
#define THREAD (blockIdx.x * blockDim.x + threadIdx.x)
#endif

static __device__ unsigned clamp8(int v)
{
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

static __device__ unsigned pixel(int y, int u, int v)
{
	int c = 298 * (y - 16) + 128, d = u - 128, e = v - 128;

	return clamp8((c + 409 * e) >> 8) | clamp8((c - 100 * d - 208 * e) >> 8) << 8 |
	       clamp8((c + 516 * d) >> 8) << 16 | 0xff000000u;
}

extern "C" __global__ void yuyv_to_rgba(const unsigned *in, unsigned *out, int groups)
{
	int i = THREAD;

	if (i >= groups)		/* the last block can be larger than the frame */
		return;
	unsigned p = in[i];		/* Y0 U Y1 V, little-endian */
	int y0 = p & 255, u = p >> 8 & 255, y1 = p >> 16 & 255, v = p >> 24;

	out[2 * i] = pixel(y0, u, v);
	out[2 * i + 1] = pixel(y1, u, v);
}
