# GPU types and computing libraries {#gpu-computing}

## Types of GPU

| Type | Memory | Transfer | Examples | Good for |
|---|---|---|---|---|
| Integrated (PC) | Shared with the CPU | None: zero-copy | Intel Iris Xe, Arc in Core Ultra; AMD Radeon in Ryzen | Desktop, video, calls |
| Discrete | Dedicated GDDR | PCI Express | NVIDIA RTX, AMD Radeon RX, Intel Arc | 3D, compute on large data |
| Data center | HBM, error correction | PCIe, NVLink, Infinity Fabric | NVIDIA H and B series, AMD Instinct | Training, HPC; often without a display |
| Embedded | Shared, low bandwidth | None | Arm Mali and Immortalis, Qualcomm Adreno, Imagination PowerVR, Broadcom VideoCore, NVIDIA Tegra | Phones, vehicles, boards |
| Virtual | Host | Commands to the host | virtio-gpu, vGPU | Virtual machines |
| Software | CPU | None | llvmpipe, lavapipe, SwiftShader, PoCL | Tests, servers without a GPU |

| Architecture | Principle |
|---|---|
| Immediate mode | Triangles go to memory in order: NVIDIA, AMD, Intel (with internal tiles in recent ones) |
| Tile-based | The picture is divided in tiles in on-chip memory: Mali, Adreno, PowerVR, Apple. Read back in the middle of a frame is very expensive |

| Vendor | Execution unit | Lanes together | Generation names |
|---|---|---|---|
| NVIDIA | SM, "CUDA cores" | Warp of 32 | Turing, Ampere, Ada, Blackwell |
| AMD | Compute unit | Wavefront of 32 or 64 | GCN, RDNA (graphics), CDNA (compute) |
| Intel | Xe core | Subgroup of 8, 16 or 32 | Gen9, Gen12 (Xe-LP), Xe-HPG, Xe2 |

An **NPU** is not a GPU: it runs neural networks only. In Linux, it has its own subsystem, `accel` (`/dev/accel/accel0`).

```sh
lspci -nnk -d ::03xx                                      # which GPU, which kernel driver
ls -l /dev/dri/by-path/ /dev/accel /dev/kfd /dev/nvidia* 2>/dev/null
clinfo -l; vulkaninfo --summary; nvidia-smi; rocminfo; sycl-ls
```

## The programming model

A **kernel** is a function that the GPU runs for each element. The names change, but the idea is the same:

| Concept | OpenCL, SYCL | CUDA, HIP | Vulkan, OpenGL |
|---|---|---|---|
| One instance | Work-item | Thread | Invocation |
| Group with shared memory and barriers | Work-group | Block | Workgroup |
| Lanes that run together | Subgroup | Warp | Subgroup |
| Global memory | `global` | Device memory | Storage buffer |
| Fast memory of the group | `local` | `__shared__` | `shared` |
| Queue | Command queue | Stream | Queue |

Rules for good performance:

1. **Transfer little.** Keep the data on the device between kernels. [Section "Is the GPU faster?"](#gpu-benchmark) shows why.
2. **Give enough work**: thousands of elements at least.
3. **Avoid divergence**: lanes with different branches wait for each other.
4. **Read memory in order**, so that the lanes of a subgroup share cache lines.
5. **Do not wait after each kernel**: queue them, and wait once.
6. **Measure with profiling events**, not only with the clock of the CPU.

![APIs, runtimes and drivers for GPU computing](img/gpu-apis.svg)

## Which library?

| API | Hardware | Language | State in December 2026 | Choose it when |
|---|---|---|---|---|
| **OpenCL** | All, CPU, some FPGA | OpenCL C, SPIR-V | 3.1 since May 2026 | One program for several vendors |
| **CUDA** | NVIDIA | C++ | 13.x | NVIDIA only; best tools and libraries |
| **HIP** (ROCm) | AMD, NVIDIA | C++ like CUDA | ROCm 10.x documentation | AMD; port of CUDA code |
| **SYCL** | Intel, NVIDIA, AMD, CPU | Standard C++ | DPC++ (oneAPI), AdaptiveCpp | Modern C++, one source |
| **Level Zero** | Intel | C, SPIR-V | Base of oneAPI | Runtimes and tools |
| **Vulkan compute** | All, also phones | GLSL, HLSL, Slang | 1.4 | With graphics; no other runtime to install |
| **OpenGL compute** | All | GLSL | Stable | An OpenGL program already exists |
| **WebGPU** | Browser | WGSL | Recent on Linux | Web |
| **OpenMP offload, OpenACC** | NVIDIA, AMD, Intel | Pragmas in C and Fortran | GCC, LLVM, NVIDIA HPC | Existing scientific code |
| **Metal** | Apple only | MSL | Not on Linux | |

| Higher level | Language | On top of |
|---|---|---|
| OpenCV (`UMat`, `cuda::`) | C++, Python | OpenCL, CUDA |
| NVIDIA NPP, CV-CUDA, VPF | C, C++, Python | CUDA |
| Kokkos, RAJA, Thrust, oneDPL | C++ | Several |
| CuPy, PyTorch, JAX, Numba | Python | CUDA, ROCm |
| PyOpenCL, `wgpu-py`, Taichi | Python | OpenCL, WebGPU, several |
| `ocl`, `cust`, `ash`, `wgpu`, CubeCL | Rust | OpenCL, CUDA, Vulkan, several |
| `go-opencl`, `gorgonia/cu` | Go | OpenCL, CUDA; little maintenance |
| WebGPU, `node-webgpu` | JavaScript | Dawn |

## OpenCL {#opencl}

A small library, the *ICD loader* (`libOpenCL.so.1`), reads `/etc/OpenCL/vendors/*.icd` and loads the implementations.

| Implementation | Package (Debian) | Hardware |
|---|---|---|
| Intel Compute Runtime (NEO) | `intel-opencl-icd` | Intel GPU |
| NVIDIA | `nvidia-opencl-icd` | NVIDIA |
| ROCm OpenCL | AMD repository | AMD |
| **Rusticl** (Mesa) | `mesa-opencl-icd`; `RUSTICL_ENABLE=iris,radeonsi` | Intel, AMD, others |
| **PoCL** | `pocl-opencl-icd` | CPU, others |

Rusticl replaced the old *Clover* in Mesa. Mesa 26.2 added OpenCL 3.1 to it for several drivers. If `clinfo` shows no device, the loader is usually present and the ICD package is missing, or the user cannot open the render node.

The kernel converts two pixels per work-item. `convert_uchar4_sat()` clamps without a branch.

<!-- include-code: c examples/gpu/yuyv.cl -->
<!-- include-code: c examples/gpu/yuv-cl.c -->

The driver compiles the source at run time: always print the build log. For a product, keep the binary in a cache, or give SPIR-V: OpenCL 3.1 requires that all implementations accept it. `cl_khr_external_memory_dma_buf` imports camera and display buffers.

## CUDA {#cuda}

| Part | Role |
|---|---|
| `nvidia.ko`, `nvidia-uvm.ko` | Kernel drivers; UVM is for the unified memory |
| `libcuda.so.1` | *Driver API* (`cu…`); comes with the driver |
| `libcudart` | *Runtime API* (`cuda…`); comes with the Toolkit |
| `nvcc` | Splits the source: C++ for the CPU, PTX for the GPU |
| **PTX** | Virtual assembly. The driver compiles it for the installed GPU |
| NVRTC | Compiler as a library, for run time |

The version in `nvidia-smi` is the highest version that the *driver* supports, not the installed Toolkit. Drivers 580 and later support the CUDA 13 family; some new features need a newer one.

The example uses the driver API, so it runs without the Toolkit. **clang** can compile the kernel to PTX without it also:

<!-- include-code: cpp examples/gpu/yuyv.cu -->
<!-- include-code: c examples/gpu/yuv-cuda.c -->

With the Toolkit, the runtime API is shorter (a fragment, not compiled here):

```cpp
#include <cuda_runtime.h>
unsigned *in, *out;
cudaMalloc(&in, IN_SIZE);  cudaMalloc(&out, OUT_SIZE);
cudaMemcpy(in, frame, IN_SIZE, cudaMemcpyHostToDevice);
yuyv_to_rgba<<<blocks, 256>>>(in, out, groups);            // the special syntax of CUDA C++
cudaMemcpy(result, out, OUT_SIZE, cudaMemcpyDeviceToHost); // waits for the kernel
```

`cuMemHostRegister()` (or `cudaMallocHost()`) locks pages for direct DMA. For graphics, `cudaGraphicsEGLRegisterImage()` and `cudaImportExternalMemory()` share buffers with EGL and Vulkan. NVDEC delivers decoded frames in device memory.

## HIP and ROCm {#hip}

HIP has the same functions with another prefix: `hipMalloc`, `hipMemcpy`, `hipLaunchKernel`. `hipify-perl` converts CUDA sources, and `hipcc` compiles for AMD, or for NVIDIA through CUDA.

```sh
hipify-perl program.cu > program.hip.cpp && hipcc --offload-arch=gfx1100 -O3 -o program program.hip.cpp
rocminfo | grep gfx; rocm-smi
```

ROCm uses `/dev/kfd` and the render node: the user must be in the groups `render` and `video`. AMD supports officially only a list of GPUs, so read the compatibility matrix before you buy one. For others, RADV and Rusticl are the alternatives.

## SYCL {#sycl}

SYCL is standard C++ with one source for host and device. Memory moves automatically with *buffers*, or by hand with *USM* pointers (a fragment, not compiled here):

```cpp
#include <sycl/sycl.hpp>
sycl::queue q{sycl::gpu_selector_v};
auto *in = sycl::malloc_device<sycl::uchar4>(groups, q);
auto *out = sycl::malloc_device<sycl::uint2>(groups, q);
q.memcpy(in, frame, IN_SIZE).wait();
q.parallel_for(sycl::range{groups}, [=](sycl::id<1> i) {
    auto p = in[i];
    out[i] = {pixel(p.x(), p.y(), p.w()), pixel(p.z(), p.y(), p.w())};
}).wait();
q.memcpy(result, out, OUT_SIZE).wait();
```

`icpx -fsycl` (Intel) and `acpp` (AdaptiveCpp) compile it. `sycl-ls` lists the devices.

## Vulkan compute {#vulkan-compute}

Every current graphics driver includes it, so there is nothing to install for the user. The price is the length of the program: you describe the memory, the bindings, the pipeline and the synchronization.

<!-- include-code: glsl examples/gpu/yuyv.comp -->
<!-- include-code: c examples/gpu/yuv-vk.c -->

`VK_EXT_external_memory_dma_buf` imports camera frames. *Kompute*, *VkFFT* and *libplacebo* hide most of the code.

## Python in five lines

These fragments need the packages and a GPU; we did not run them:

```python
import pyopencl as cl, numpy as np                      # OpenCL, all vendors
ctx = cl.create_some_context(); q = cl.CommandQueue(ctx)
prg = cl.Program(ctx, open("examples/gpu/yuyv.cl").read()).build()

import cupy as cp                                       # CUDA or ROCm, the NumPy interface
y = cp.asarray(frame).reshape(1080, 1920, 2)[..., 0]

import cv2                                              # OpenCV with OpenCL: only the type changes
rgb = cv2.cvtColor(cv2.UMat(frame), cv2.COLOR_YUV2RGB_YUY2).get()
```

## Results

The software implementations ran in the lab container, and the GPUs on the host ([Chapter 28](#gpu-benchmark)). In the container:

| Method | Complete, ms | Conversion only, ms | Identical |
|---|--:|--:|---|
| CPU, scalar | 4.39 | 4.39 | yes |
| CPU, vector | 0.88 | 0.88 | yes |
| CPU, vector, 4 threads | 0.89 | 0.89 | yes |
| OpenGL ES fragment, llvmpipe (LLVM 19.1.7, 256 bits) | 3.53 | 1.94 | yes |
| OpenGL ES compute, llvmpipe (LLVM 19.1.7, 256 bits) | 3.84 | 2.34 | yes |
| OpenCL, cpu-haswell-13th Gen Intel(R) Core(TM) i7-1360P | 2.93 | 0.77 | yes |
| Vulkan compute, llvmpipe (LLVM 19.1.7, 256 bits) | 1.94 | 0.73 | yes |

All these rows use the CPU, and still OpenCL and Vulkan are close to the hand-written loop: PoCL and llvmpipe compile the kernel to vector instructions and use all the cores.

```sh
make -C examples/gpu bench          # builds and runs what the machine supports
lab/run.sh lab/tests/gpu.sh         # in the container, without a GPU
```

<!-- include-code: make examples/gpu/Makefile -->

## Problems

| Symptom | Cause |
|---|---|
| `CL_PLATFORM_NOT_FOUND` (−1001) | No ICD in `/etc/OpenCL/vendors` |
| `CUDA_ERROR_NO_DEVICE`, `CUDA_ERROR_UNKNOWN` | Module `nvidia-uvm` not loaded; after suspend, reload it |
| `CUDA_ERROR_UNSUPPORTED_PTX_VERSION` | PTX newer than the driver: update the driver, or compile for an older target |
| Driver and library version mismatch | The package was updated, but the old module is still loaded: reboot |
| ROCm sees no GPU | Groups `render` and `video`; GPU not in the list |
| Screen freezes during a kernel | A long kernel blocks the display: split it. The kernel driver resets the GPU after some seconds |
| First run is slow | Compilation: use the shader cache, `CUDA_CACHE_PATH`, `CL` binaries |
