| Method | Complete, ms | Conversion only, ms | Identical |
|---|--:|--:|---|
| CPU, scalar | 4.20 | 4.20 | yes |
| CPU, vector | 0.82 | 0.82 | yes |
| CPU, vector, 4 threads | 0.69 | 0.69 | yes |
| OpenGL ES fragment, NVIDIA RTX A500 Laptop GPU | 3.09 | 0.15 | yes |
| OpenGL ES compute, NVIDIA RTX A500 Laptop GPU | 2.91 | 0.15 | yes |
| OpenCL, NVIDIA RTX A500 Laptop GPU | 2.34 | 0.14 | yes |
| CUDA 13.0, NVIDIA RTX A500 Laptop GPU | 2.11 | 0.14 | yes |
| Vulkan compute, Intel(R) Graphics (RPL-P) | 1.93 | 1.02 | yes |
| Vulkan compute, NVIDIA RTX A500 Laptop GPU | 3.05 | 1.65 | yes |
| Vulkan compute, llvmpipe (LLVM 15.0.7, 256 bits) | 2.47 | 1.55 | yes |
