# User-space rendering {#rendering}

## Map of the APIs

![Mesa and its neighbors](img/mesa-stack.svg)

| API | Role |
|---|---|
| OpenGL, OpenGL ES | State-machine rendering API; ES is the embedded subset |
| Vulkan | Explicit API: command buffers, memory, synchronization by the application |
| EGL | Connects OpenGL to a window system or to a device without display |
| GLX | The same for X11 only; legacy |
| GBM | Allocates buffers for rendering and scanout; the "window system" of a compositor |
| OpenCL, Vulkan compute | Computation (Mesa: Rusticl) |
| VA-API, VDPAU, Vulkan Video, V4L2 | Video decode and encode |

### The APIs in detail

**OpenGL** (Silicon Graphics, 1992, now Khronos) is a state machine in a *context*. Version 1 configured a fixed pipeline. Version 2 added
vertex and fragment shaders in GLSL, a C-like language that the driver compiles at run time. Later versions added geometry, tessellation and compute
shaders. The driver manages memory and synchronization. **OpenGL ES** is the version for embedded systems: 1.x is fixed, 2.0 and later need shaders.

**EGL** connects them to the window system. It replaces GLX, which is only for X11. The native types depend on the platform:

| Platform | Display | Window |
|---|---|---|
| GBM | `struct gbm_device` | `struct gbm_surface` |
| Wayland | `struct wl_display` | `struct wl_egl_window`, from `wl_egl_window_create()` |
| X11 | `Display` | `Window` |
| Surfaceless, device | None | None: render to a texture |

**Vulkan** (2016) gives the control to the application: memory, command buffers, synchronization and threads. Shaders arrive as SPIR-V, compiled in advance from GLSL or HLSL.
Window system integration (WSI) is in extensions: `vkCreateWaylandSurfaceKHR()`, `vkCreateXcbSurfaceKHR()`, `VK_KHR_display`.

For optional features, query the extensions; never guess from the version or the vendor.

## What a GPU driver does

The kernel driver manages memory, contexts, the scheduler and resets. The user-space driver
contains the difficult part: it compiles shaders and builds the command buffers.

1. The application compiles GLSL, or gives SPIR-V.
2. The compiler converts it to **NIR**, the common representation of Mesa, and then to machine
   code.
3. Draw calls become packets in a command buffer.
4. An ioctl submits the buffer to a queue of the render node.
5. The GPU runs the job, then signals a fence.

**Gallium** is the framework for OpenGL drivers in Mesa: a common state tracker and one *pipe
driver* for each GPU. **zink** implements OpenGL on Vulkan, and becomes the solution for new
hardware.

| Hardware | OpenGL | Vulkan |
|---|---|---|
| Intel | `iris`, `crocus` | ANV, HasVK |
| AMD | `radeonsi`, `r600` | RADV |
| NVIDIA (Mesa) | zink, `nouveau` | NVK |
| Qualcomm Adreno | `freedreno` | Turnip |
| Arm Mali | `panfrost`, `lima` | PanVK |
| Broadcom | `v3d`, `vc4` | V3DV |
| Imagination | zink | PowerVR driver |
| Apple | `asahi` | Honeykrisp |
| CPU | `llvmpipe` | lavapipe |
| Virtual machine | `virgl` | Venus |

`libglvnd` dispatches GL and EGL calls to the vendor library, so Mesa and the NVIDIA library
can be installed together. The Vulkan *loader* does the same with the JSON files in
`/usr/share/vulkan/icd.d/`.

### Inside Mesa

| Representation | Role |
|---|---|
| GLSL IR | Result of the GLSL parser |
| SPIR-V | Input of Vulkan and of OpenGL 4.6 |
| **NIR** | Common optimizer; SSA form |
| TGSI | Old Gallium representation; still used by some old drivers and by `virgl` |
| LLVM IR | `llvmpipe`, and optionally AMD |
| Backend IR | One for each hardware: ACO (AMD), BRW (Intel), IR3 (Adreno) |

A Gallium driver implements three groups of functions. `pipe_screen` has the capabilities, textures and fences. `pipe_context` has the drawing functions and the
state. The *winsys* has the kernel interface. The state tracker calls them, so it knows nothing about the hardware.

| Path in Mesa | Content |
|---|---|
| `src/compiler/glsl`, `nir`, `spirv` | Compilers |
| `src/mesa/state_tracker/` | OpenGL to Gallium |
| `src/gallium/drivers/`, `src/gallium/winsys/` | Gallium drivers and kernel interfaces |
| `src/gallium/frontends/` | VA-API, Rusticl (OpenCL) and others |
| `src/amd/vulkan`, `src/intel/vulkan`, `src/nouveau/vulkan` | Vulkan drivers |
| `src/egl/`, `src/gbm/`, `src/vulkan/wsi/` | Window system and buffers |

The *classic* drivers, before Gallium (`i965` and others), left the main branch in Mesa 22.0. Many drivers for SoCs started with reverse engineering: Freedreno, Etnaviv,
Lima, Panfrost, Nouveau. Vendors now contribute to several of them.

**Mesa or a proprietary driver?** A closed driver can be faster or support new hardware earlier. It also ties you to certain kernels and window systems, and stops when the
vendor stops. For a product with a long life, choose hardware with a Mesa driver. The status for each extension is on <https://mesamatrix.net>.

## Select a GPU

```sh
eglinfo -B                              # renderer for each EGL platform
glxinfo -B                              # renderer on X11
vulkaninfo --summary
DRI_PRIME=1 glxgears                    # second GPU with Mesa
DRI_PRIME=pci-0000_01_00_0 glxgears     # a precise GPU
__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia glxinfo -B
LIBGL_ALWAYS_SOFTWARE=1 glxinfo -B      # llvmpipe
```

If the renderer is `llvmpipe` on a machine with a GPU, the user probably has no access to
`/dev/dri/renderD128`, or the driver is missing.

## EGL, GBM and KMS together

This is the core of each compositor:

1. `gbm_create_device(fd)` on the DRM node.
2. `eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, ...)`.
3. `gbm_surface_create_with_modifiers()` with the modifiers of the plane's `IN_FORMATS`.
4. Render, `eglSwapBuffers()`, `gbm_surface_lock_front_buffer()`.
5. `gbm_bo_get_fd()` or the handle, `drmModeAddFB2WithModifiers()`, atomic commit.
6. After the flip event, `gbm_surface_release_buffer()` for the previous buffer.

<!-- include-code: c examples/c/gbm-egl.c -->

## Vulkan and presentation

A *swapchain* hides the window system. Its present modes are the buffering methods of
[Chapter 4](#display-hardware):

| Mode | Behavior |
|---|---|
| `FIFO` | Queue, vblank; always available |
| `FIFO_RELAXED` | Tears if the frame is late |
| `MAILBOX` | The newest frame wins |
| `IMMEDIATE` | No wait |

Vulkan can also use a display without a window system (`VK_KHR_display`), and import a
dma-buf (`VK_EXT_external_memory_dma_buf`, `VK_EXT_image_drm_format_modifier`).

## Video acceleration

| API | Drivers | Users |
|---|---|---|
| VA-API | `iHD` and `i965` (Intel), `radeonsi` (AMD), nvidia-vaapi-driver (decode only) | FFmpeg, GStreamer, browsers, VLC |
| VDPAU | NVIDIA | Old players; replaced by NVDEC |
| NVDEC, NVENC | NVIDIA proprietary | FFmpeg, OBS |
| Vulkan Video | RADV, ANV, NVIDIA | FFmpeg, GStreamer, new projects |
| V4L2 stateful | Raspberry Pi 4 H.264, Qualcomm Venus | FFmpeg `h264_v4l2m2m`, GStreamer `v4l2h264dec` |
| V4L2 stateless | Rockchip, Allwinner, MediaTek | GStreamer `v4l2slh264dec` |

```sh
vainfo                                             # profiles and entry points
ffmpeg -hwaccels
ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -f null -
gst-inspect-1.0 | grep -E 'va(h264|h265|av1)|v4l2'
sudo intel_gpu_top                                 # is the Video engine busy?
```
