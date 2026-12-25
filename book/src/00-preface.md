# Preface {#preface .unnumbered}

This book explains how Linux moves pixels: from a camera or a GPU buffer, through the
kernel, to an application, a compositor and a monitor. It is written for system and
kernel engineers. Each part goes from the model, to the interfaces, to the commands that
show the state of a real machine, to code that runs.

## How to read it

| If you want to... | Read |
|---|---|
| Understand the whole stack | Chapters 1 to 9 |
| Write a display driver | Chapters 4, 5 and [6](#display-driver) |
| Write a camera driver | Chapters 13 and [14](#webcam-driver) |
| Feed a virtual camera, understand v4l2loopback | Chapters [18](#v4l2loopback) and [19](#pipelines) |
| Find out what a machine has | Chapters 20 to 22 and Annex C |
| Embed a player | Chapter [17](#libvlc) |
| Connect an LCD panel | Chapter [26](#external-lcd) |
| Program with OpenGL, WebGL, OpenCL, CUDA | Chapters [27](#opengl), [28](#acceleration) and [30](#gpu-computing) |
| Understand capture and rendering in depth | Chapter [29](#capture-rendering) |
| Choose a pixel format or a codec | Chapters 2 and [24](#formats-codecs) |

## What was tested, and how

The listings are the files of the repository, included when the book is built. Tests ran
in December 2026 in a Debian 13 container and in a virtual machine with kernel 6.12
(`lab/`). The files in `results/` are the unedited outputs of these runs.

| Area | Test |
|---|---|
| Kernel modules | Loaded in the virtual machine. `vcam_min` and `usbcam_min`: `v4l2-compliance` 57 of 57 tests passed. `vdisp_min`: atomic page flips and a Weston session |
| v4l2loopback 0.15.3 | 38 FFmpeg and GStreamer pipelines, producers in five languages, one test per internal rule of Chapter 18 |
| Browser | Chrome on an Ubuntu 22.04 host read the virtual camera at 1280×720 (29.7 frames per second measured) |
| GPU computing | One conversion with OpenGL, OpenCL, Vulkan and CUDA; on software drivers, and on an Intel and an NVIDIA GPU for some of them |
| LCD panel driver, device trees | Compiled only; no panel was connected |
| Enumeration tools | Run on a laptop with two GPUs, two external monitors and two USB webcams. Serial numbers are removed |

Not tested: the `rtsp` and `view` pipelines, capture from a *physical* webcam in the
pipelines (the lab uses the kernel `vivid` driver as the webcam), and the USB webcam
driver on real hardware (the camera is emulated with FunctionFS). The HIP, SYCL and
Python GPU fragments, the CUDA runtime fragment, and the commands that need a video codec
in hardware were not run either. The virtual machine has
no GPU, so its OpenGL results come from llvmpipe, a software renderer.

## Versions

| Component | Version in December 2026 |
|---|---|
| Linux | 7.4 mainline (2026-12-20), 7.3.11 stable, 6.18.71 LTS |
| Mesa | 26.3.3 |
| Wayland, wayland-protocols | 1.26.0, 1.50 |
| X.Org server, Xwayland | 26.1.0, 26.1.0 (2026-12-16) |
| Weston, wlroots, Sway | 15.0.2, 0.20.3, 1.12 |
| GNOME, KDE Plasma, Xfce, LXQt | 51, 6.8.4, 4.20, 2.5.0 |
| GTK, Qt | 4.24.2, 6.12 |
| PipeWire, libinput | 1.6.12, 1.33.1 |
| VLC and libVLC | 3.0.24 |
| v4l2loopback | 0.15.4 (2026-06-24). The tests used 0.15.3: see [its bug](#max-buffers-bug) |

## Sources and license {#license}

Chapters 2 to 9 adapt and extend the training material *Understanding the Linux Graphics
Stack*, © 2004–2026 [Bootlin](https://bootlin.com/training/graphics/), published under
[CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). Its sources are at
<https://github.com/bootlin/training-materials/>. The text was rewritten and reorganized,
and errors in the adaptation are ours. The text of this book is therefore under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

| Bootlin slides | Topic | Where in this book |
|---|---|---|
| 12–32 | Light, sampling, color, YUV, formats, access | Chapter 2 |
| 33–59 | Rasterization, blit, blending, filters, dithering | Chapter 3 |
| 60–117 | Hardware, displays, interfaces, GPU, performance | Chapter 4 |
| 119–166 | TTY, fbdev, DRM/KMS, memory, synchronization, debug | Chapters 5 and 6 |
| 167–178 | X11 and X.Org | Chapter 8 |
| 179–190 | Wayland | Chapter 9 |
| 191–209 | OpenGL, EGL, Vulkan, Mesa, GBM | Chapter 7 |
| 2–11 | Presentation of the company and of the course | Not included |
| 210–216 | References, license, benchmarks | Chapter 25, Annex B |

The figure of video standards in Chapter 2 is under the GNU Free Documentation License.
The kernel modules in `examples/kernel/` are under GPL-2.0.
