# The Linux Video and Graphics Stack

An engineer-level book on how Linux captures, processes and displays pixels: from the
camera sensor and the USB bus to the compositor, the display controller and the monitor.
The Markdown files are the source; every example is a real file of this repository.

## Outline

Read the PDF: [`book/linux-video-graphics-stack.pdf`](book/linux-video-graphics-stack.pdf). The chapters are in `book/src/`.

| # | Chapter | Main topics | Examples |
|---|---|---|---|
| 00 | Preface | Sources, licenses, versions, map from the Bootlin slides to the chapters |  |
| 01 | The big picture | Layers from application to panel, device nodes, history |  |
| 02 | Pixels, color and resolutions | Sampling, YUV, FourCC, strides, resolutions and aspect ratios | Python |
| 03 | Drawing and pixel operations | Rasterization, blit, alpha, scaling, convolution, dithering | C |
| 04 | Display hardware | Panels, VGA, DVI, HDMI, DisplayPort, DSI, timings, EDID, VRR | C |
| 05 | Kernel graphics | TTY and VT, fbdev, DRM/KMS, atomic commits, dma-buf, explicit sync | C |
| 06 | **Writing a display driver** | A new output type: plane, CRTC, encoder, connector, damage, hotplug | Kernel module `vdisp_min` |
| 07 | User-space rendering | Mesa, OpenGL, EGL, Vulkan, GBM, video acceleration | C |
| 08 | X11 | Protocol, X.Org server, extensions, DRI3 and Present, Xwayland | C |
| 09 | Wayland | Protocol, compositors, portals, screen capture | C |
| 10 | DirectFB and other systems | DirectFB, kiosks, Android, remote display, history | Fragment, not run |
| 11 | Toolkits | GTK, Qt, SDL, EFL, FLTK and others | C, C++ |
| 12 | Desktops | GNOME, KDE Plasma, Xfce, LXDE, LXQt, MATE, Cinnamon, COSMIC, window and display managers |  |
| 13 | Cameras in the kernel | Sensors, V4L2 core, media controller, videobuf2 | Kernel module `vcam_min` |
| 14 | **Writing a webcam driver** | USB driver: probe, URBs, frame assembly, controls, unplug; comparison with `uvcvideo` | Kernel module `usbcam_min`, emulated camera |
| 15 | The V4L2 user API | Formats, buffers, streaming, controls, dma-buf | C, C++ |
| 16 | Frameworks | libcamera, PipeWire, GStreamer, FFmpeg | Commands |
| 17 | **libVLC** | Architecture, API, threads, memory rendering, libVLC to a virtual camera | C, Python |
| 18 | **v4l2loopback: internals** | Tokens, ring of buffers, timers, controls, client event, `loopctl` in place of `v4l2loopback-ctl` | C, C++, Go, Rust, Python, Node.js |
| 19 | Virtual cameras: pipelines and browsers | 38 FFmpeg and GStreamer pipelines, producers, Chrome and Firefox | C, Python, Node.js, web |
| 20 | List cameras | Resolution, format, rate, USB topology | Seven languages |
| 21 | List displays and outputs | Connector types, modes, EDID, hotplug | Shell, C++, Go, Rust, Node.js |
| 22 | Deep hardware enumeration | PCI, USB, DRM, media, firmware, ACPI, device tree | Shell, Python |
| 23 | Tool catalog | The tools of the book, by task |  |
| 24 | **Video formats, sampling and codecs** | Sampling frequencies, chroma, precision, pixel formats, codecs, profiles, levels, benchmark | Python, shell |
| 25 | Debugging, performance, security | Method, traces, latency, benchmarks, isolation | Commands |
| 26 | **Integrate an external LCD** | HDMI, SPI, DPI, LVDS, DSI, USB; device tree, panel driver, backlight, touch | Kernel module `panel_min`, device trees, Python |
| 27 | **OpenGL and WebGL** | Pipeline, shaders, video textures, zero-copy, WebGL 2, WebGPU | C, JavaScript |
| 28 | **Graphics acceleration** | Units, zero-copy chains, hybrid GPUs, virtual machines, measurements | C |
| 29 | **From capture to rendering** | Sensor, ISP, HDMI and screen capture, clocks, frame pacing, HDR | C |
| 30 | **GPU types and computing** | OpenCL, CUDA, HIP, SYCL, Vulkan compute, libraries | OpenCL C, CUDA, GLSL, C |
| A–D | Annexes | Glossary, bibliography, cheat sheet, index of the examples |  |
|  | Index | 183 entries with page numbers |  |

## Build the book

```sh
make pdf          # needs pandoc, WeasyPrint, Graphviz
make html         # build/book.html
make check        # links, images and included files
make book-image book-docker      # the same in a container
```

## Repository layout

| Path | Content |
|---|---|
| `book/src/` | Chapters (Markdown), diagrams and images |
| `examples/` | Programs in C, C++23, Go, Node.js, Rust, Python 3 and shell, kernel modules, a browser test page |
| `lab/` | Container and virtual machine that build and test the examples |
| `results/` | Output of the test runs, quoted in the book |
| `scripts/` | Book build: diagrams, HTML, PDF and index |
| `docker/` | Image that contains the tools for the book build |

`book/other/` holds third-party source documents. Git ignores it.

## Testing the examples

```sh
lab/run.sh build              # build the lab image (Docker)
lab/run.sh lab/tests/v4l2.sh  # run one part
lab/tests/run-all.sh          # run every part in parallel
```

Kernel modules are loaded only in the virtual machine, never on the host.

## Sources and licenses

- The book adapts parts of *Understanding the Linux Graphics Stack* by
  [Bootlin](https://github.com/bootlin/training-materials/), CC BY-SA 3.0.
- `book/src/img/video-standards.svg` is *Vector Video Standards8* by Jedi787plus
  (Wikimedia Commons), under the GNU Free Documentation License.
- The kernel modules in `examples/kernel/` are GPL-2.0.
- The rest of the text is CC BY-SA 4.0. See [LICENSE](LICENSE).
