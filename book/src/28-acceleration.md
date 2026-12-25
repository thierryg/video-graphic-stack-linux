# Graphics acceleration {#acceleration}

*Acceleration* means: another unit does the work, faster or with less energy. There are several units, and each has its own API and its own test. "Acceleration does not work" is not a precise statement until you know which one.

## The units

| Unit | Work | API | Proof that it works |
|---|---|---|---|
| Vector unit of the CPU | Pixel loops | Compiler, intrinsics; pixman, libyuv, ORC | `perf top` |
| Display controller | Composition of planes, scaling, cursor, color curves | KMS planes | `drm_info`; debugfs `state` |
| 2D engine | Copy, fill, rotation | Driver ioctls; V4L2 mem2mem on SoCs | `v4l2-ctl --list-devices` |
| 3D pipeline | Triangles, shaders | OpenGL, Vulkan | `glxinfo -B`, `eglinfo -B`: the renderer is not llvmpipe |
| Compute | Any parallel loop | Vulkan, OpenCL, CUDA, HIP | `clinfo`, `vulkaninfo` |
| Video decoder, encoder | H.264, HEVC, VP9, AV1 | VA-API, NVDEC, NVENC, Vulkan Video, V4L2 | `vainfo`; `intel_gpu_top`, `nvtop` |
| ISP | Raw camera pictures | V4L2, libcamera | `cam -l` |

## A short history

| Period | Hardware | Linux |
|---|---|---|
| 1980s | 2D: lines, fills, copies in hardware | X servers with a driver for each card |
| 1990s | Video overlays, first 3D cards | XAA, Xv, Mesa, Glide |
| 2000s | Programmable shaders | DRI, EXA, XvMC, VDPAU; compositing with OpenGL |
| 2010s | Unified shaders replace the 2D engines | glamor, VA-API, KMS planes, Wayland |
| 2020s | Mesh shaders, ray tracing, AV1, matrix units | Vulkan, Vulkan Video, zink |

## Is the GPU faster? A measurement {#gpu-benchmark}

The same work, the conversion of one 1920×1080 YUYV frame to RGBA, with each API. All the results are identical to the reference, byte for byte. Host: Core i7-1360P with its integrated GPU, and an NVIDIA RTX A500 Laptop. "Complete" includes the transfer to the device and back.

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

How to read this table:

- The discrete GPU converts a frame in **0.14 ms**, six times faster than one vectorized core. The API makes no difference.
- With the transfers, it needs 2 to 3 ms, and the **vectorized CPU wins**. Offload one small operation only if the data is already on the GPU, or stays there.
- The compiler gives a factor of 5 on the CPU, only with a loop that it can vectorize.
- The Vulkan program keeps its buffers in system memory. On the discrete GPU, the shader then reads through PCI Express: 1.65 ms and not 0.15.
- Four threads bring almost nothing: the memory and the thread creation are the limit.
- The numbers are for this laptop, one run, at variable frequencies. The order of magnitude is the message.

The usual errors in such benchmarks: no warm-up (shader compilation, low clocks), no wait for the GPU (only the submission is measured), and a comparison with unoptimized CPU code.

## Zero-copy chains

The gain comes from chains where a frame never returns to the CPU:

```sh
# decode, scale and encode on an Intel or AMD GPU
ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720 -c:v h264_vaapi -b:v 3M out.mp4
# the same on NVIDIA
ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v h264_nvenc -b:v 3M out.mp4
# camera, GPU, display with dma-buf
gst-launch-1.0 v4l2src io-mode=dmabuf ! video/x-raw,format=YUY2 ! glupload ! glcolorconvert ! glimagesink
# decoder to a display plane, without composition
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! v4l2h264dec capture-io-mode=dmabuf ! kmssink
```

Without `-hwaccel_output_format`, FFmpeg copies each decoded frame to system memory. These commands need the hardware; we did not run them.

A chain breaks when two devices have no common format or modifier, or when one filter exists only for the CPU. Look for `hwdownload`, `videoconvert` and `glReadPixels()`.

## Acceleration in the desktop

| Component | How to verify |
|---|---|
| X.Org | `grep -iE 'glamor\|DRI3' /var/log/Xorg.0.log` |
| Compositor | GNOME: Settings, About. Sway and wlroots: `WLR_RENDERER=vulkan`, debug log |
| Video in the browser | `chrome://gpu` "Video Decode"; `chrome://media-internals`; Firefox `about:support`, "HARDWARE_VIDEO_DECODING" |
| mpv | `mpv --hwdec=auto-safe -v`, then "Using hardware decoding" |
| VLC | `vlc -vv`, look for `vaapi` or `vdpau` |

If the renderer is `llvmpipe`: is the user permitted to open `/dev/dri/renderD*`? Is the Mesa driver installed? Does the kernel driver load (firmware, `nomodeset` left on the command line)? In a container, pass `--device /dev/dri`.

## Hybrid laptops

One GPU drives the panel, the other computes. The picture of the second GPU goes to the first one through a dma-buf (PRIME).

```sh
DRI_PRIME=1 glxinfo -B                                                   # Mesa
__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia glxinfo -B    # NVIDIA driver
cat /sys/bus/pci/devices/*/power/runtime_status                          # is the second GPU asleep?
```

An external connector is often wired to the discrete GPU: then this GPU cannot sleep while the monitor is connected.

## Virtual machines and containers

| Method | Performance | Isolation | Note |
|---|---|---|---|
| virtio-gpu 2D | Software | Good | Default |
| virgl, Venus | Medium, good | Medium | OpenGL, Vulkan commands go to the host |
| DRM native context | Near native | Medium | The guest runs the real Mesa driver |
| SR-IOV, vGPU | Near native | Good | Some GPUs, sometimes with a license |
| VFIO passthrough | Native | Good, with an IOMMU | The host loses the GPU |
| Container with `/dev/dri` or the NVIDIA toolkit | Native | Weak: shares the kernel driver | |

## Monitor and profile

```sh
sudo intel_gpu_top; radeontop; amdgpu_top; nvidia-smi dmon; nvtop       # load for each engine
sudo cat /sys/kernel/debug/dri/0/i915_frequency_info                      # clocks
cat /proc/$(pidof mpv)/fdinfo/* 2>/dev/null | grep drm-engine              # time per engine, one process
MANGOHUD=1 vkcube                                                        # overlay
perf stat -e power/energy-pkg/ -a sleep 10                               # energy: often the real gain
```

<!-- include-code: c examples/gpu/bench.h -->
<!-- include-code: c examples/gpu/yuv-cpu.c -->
<!-- include-code: c examples/gpu/yuv-gl.c -->
