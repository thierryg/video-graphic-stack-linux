| Method | Complete, ms | Conversion only, ms | Identical |
|---|--:|--:|---|
| CPU, scalar | 4.39 | 4.39 | yes |
| CPU, vector | 0.88 | 0.88 | yes |
| CPU, vector, 4 threads | 0.89 | 0.89 | yes |
| OpenGL ES fragment, llvmpipe (LLVM 19.1.7, 256 bits) | 3.53 | 1.94 | yes |
| OpenGL ES compute, llvmpipe (LLVM 19.1.7, 256 bits) | 3.84 | 2.34 | yes |
| OpenCL, cpu-haswell-13th Gen Intel(R) Core(TM) i7-1360P | 2.93 | 0.77 | yes |
| Vulkan compute, llvmpipe (LLVM 19.1.7, 256 bits) | 1.94 | 0.73 | yes |
