# Display hardware {#display-hardware}

## From memory to light

1. **Scanout**: the display controller reads a framebuffer by DMA, line by line, all the
   time, at the refresh rate.
2. **Planes**: it blends several buffers (primary, overlay, cursor), with scaling and color
   conversion.
3. **Timing generator**: it adds blanking intervals and sync signals.
4. **Encoder**: it converts the pixel stream to TMDS, DisplayPort packets, LVDS or DSI.
5. **Connector and cable**, sometimes with a **bridge** chip between two standards.
6. **Panel**: a timing controller (TCON) drives the rows and columns.

A small FIFO absorbs memory latency. If memory is too slow, the FIFO is empty when a pixel
is due: an **underrun**, visible as a flash or a shifted image.

## GPU and display controller are two devices

On a PC, one PCI function often contains both. On a system on chip they are separate blocks
from different vendors, with two drivers: for example `panfrost` (GPU) and `rockchip`
(display). This is why DRM has separate render nodes, and why buffer sharing must be
explicit. GPU architectures differ:

| Architecture | Principle | Examples |
|---|---|---|
| Immediate mode | Each triangle goes through the whole pipeline; high memory bandwidth | AMD, NVIDIA, Intel |
| Tile-based | Sort triangles by tile, then render each tile in on-chip memory; saves power | Arm Mali, Imagination, Qualcomm Adreno, Apple |

Fixed-function blocks do other jobs with less energy: 2D blitter, video codec engine, ISP,
display planes. A DSP or an NPU can process images too, outside DRM/KMS.

### Kinds of graphics hardware

| | Fixed function | Programmable |
|---|---|---|
| Form | ASIC, block of an SoC, FPGA bitstream | DSP or GPU with firmware |
| Source | Hardware description language | C, assembly, shaders |
| Arithmetic | Mostly fixed point | Fixed and floating point |
| Pixel access | Streams through FIFOs | Memory |
| Control by the CPU | Registers: configuration, start, status | Mailbox, command stream |
| Power for one task | Low | Higher |
| Reuse for another task | Low | High |
| Examples | Display controller, scaler, video codec | GPU, ISP firmware, TI DSPs |

A **DSP** works in *fixed point* (often 16.16: 16 bits for the integer, 16 for the fraction) or in floating point. It runs a small firmware or a
real-time system, so it can guarantee a deadline. A general-purpose system only makes its best effort.

Blocks form a **pipeline**. A *source* only produces (camera, decoder); a *sink* only consumes (display, encoder input); a converter does both.
At each connection, both sides need a common pixel format, memory that both can access, and no access at the same time. Latency is the longest
path through the blocks. The frame rate can still be high if the blocks work in parallel.

To debug a pipeline: test each block alone, save the intermediate buffers to files, and use the pattern generators in the hardware. The usual faults
are a wrong format description, missing synchronization, and an input that is replaced too early.

### Inside a GPU

| Stage | Work | Programmable |
|---|---|---|
| Command processor | Reads the command stream, configures the pipeline | Firmware |
| Vertex shader | Position and attributes of each vertex | Yes |
| Tessellation, geometry shader | Subdivide or create primitives | Yes, optional |
| Clipping and culling | Remove what is outside the view, back faces, hidden tiles | No |
| Rasterizer | Triangles to fragments; interpolates the attributes | No |
| Fragment shader | Color of each fragment; reads textures through the *texture unit* | Yes |
| Depth test and blending | Keep the nearest fragment (z-buffer), mix colors | Configurable |

Shader cores execute one instruction on many elements (SIMD), so a branch that differs between neighbors is expensive. Modern GPUs
have *unified* cores that run all the shader types and compute.

| Technique | Purpose |
|---|---|
| Mipmaps, trilinear filter | Reduced copies of a texture; no aliasing at a distance |
| Anisotropic filter | Sharp textures on surfaces seen at an angle |
| MSAA | Several coverage samples for each pixel, one shader execution |
| Texture compression (S3TC/BC, ETC2, ASTC) | Fixed ratio with random access: less memory traffic |
| Normal mapping | Detail in the lighting without more triangles |
| Early z, culling | Avoid work on hidden surfaces |

### Memory for graphics

| Memory | Who can access | Linux |
|---|---|---|
| Dedicated (VRAM) | GPU fast; CPU through a PCIe window (BAR), slow to read | TTM |
| Reserved contiguous system memory | Devices without address translation | CMA |
| Ordinary pages | Devices behind an IOMMU, or with their own page table (GTT, GART) | GEM shmem |

The CPU cache can be out of date after a device wrote, or can hold data that the device does not see. The driver cleans and invalidates it, or maps
the memory as *write-combined*: fast to write in order, very slow to read. Never read back a scanout buffer pixel by pixel.

Hardware often requires an alignment of the start address and of the line: `stride = ALIGN(width × bpp / 8, 2ⁿ)`. A tiled buffer has its own size formula.

## Panel technologies

| Technology | Principle | Consequences for software |
|---|---|---|
| CRT | Electron beam on phosphor | Origin of blanking intervals and interlacing |
| Plasma | Gas cells, pulses for gray levels | Obsolete |
| LCD | Liquid crystal modulates a backlight | Backlight control (`/sys/class/backlight`); response time |
| OLED | Each pixel emits light | Black costs nothing; burn-in; PWM dimming |
| E-paper (EPD) | Particles move in microcapsules | Refresh in 100 ms or more; partial updates; image persists without power |
| Micro-LED | Inorganic LED for each pixel | Very high luminance |

## Video timings

A mode is more than a resolution. The signal contains blanking intervals, inherited from
the return time of the CRT beam. HDMI now uses them for audio and metadata.

![A video mode in the DRM structure `drm_display_mode`. The CEA order is active, front porch, sync, back porch](img/mode-timings.svg)

```text
refresh rate = pixel clock ÷ (htotal × vtotal)
line rate    = pixel clock ÷ htotal
```

| Mode | hdisplay, hsync_start, hsync_end, htotal | vdisplay … vtotal | Pixel clock |
|---|---|---|---|
| 640×480 at 59.94 Hz | 640 656 752 800 | 480 490 492 525 | 25.175 MHz |
| 800×480 panel AT070TN94 | 800, htotal 1056 | 480, vtotal 525 | 33.264 MHz (60 Hz) |
| 1920×1080 at 60 Hz (CTA) | 1920 2008 2052 2200 | 1080 1084 1089 1125 | 148.5 MHz |
| 1920×1080 at 60 Hz (CVT-RB) | 1920 1968 2000 2080 | 1080 1083 1088 1111 | 138.5 MHz |
| 3840×2160 at 60 Hz (CTA) | 3840 4016 4104 4400 | 2160 2168 2178 2250 | 594 MHz |

Standards define the timings: DMT (a table), GTF and CVT (formulas), CTA-861 (television).
`cvt 1920 1080 60 -r` or `edid-decode --cvt w=1920,h=1080,fps=60,rb=1` compute them.

A panel cannot keep its picture: the controller sends the whole frame again at each period, also when nothing changed. Exceptions are e-paper, and
panels with their own memory (DSI command mode, eDP *Panel Self Refresh*).

| Technology | Response time | Contrast | Typical defects |
|---|---|---|---|
| CRT | 1–10 µs | High | Burn-in, magnetic fields, weight |
| Plasma | About 1 µs | High | Burn-in |
| LCD, TN | 1–5 ms | Low | Poor viewing angles |
| LCD, IPS | 5–10 ms | Medium | Light leaks in black areas |
| OLED | 1–10 µs | Very high | Burn-in, unequal aging of the colors |
| E-paper | 100 ms and more | Low | Ghosting |

A bare **panel** has a fixed mode, a short flat cable and no identification: the driver or the device tree must know its timings, and it is always
"connected". A **monitor** adds a controller, standard connectors, EDID, hotplug detection and a scaler for several modes.

## Interfaces

| Interface | Signal | Maximum (video data) | Audio | Hotplug, EDID | Status |
|---|---|---|---|---|---|
| VGA (DE-15) | Analog RGB, H and V sync | About 2048×1536 at 85 Hz | No | Weak detection, DDC | Legacy |
| DVI-D | TMDS | 3.96 or 7.92 Gbit/s (dual link) | No | Yes | Legacy |
| DVI-I, DVI-A | TMDS and analog, or analog only | | No | Yes | Legacy |
| HDMI 1.4, 2.0 | TMDS, 3 channels | 8.16, 14.4 Gbit/s | Yes | Yes | Common |
| HDMI 2.1, 2.2 | FRL, 4 lanes | 42.7, 85.3 Gbit/s | Yes | Yes | Televisions, recent GPUs |
| DisplayPort 1.4 | Packets, 1 to 4 lanes, HBR3 | 25.9 Gbit/s | Yes | Yes, AUX channel | Common |
| DisplayPort 2.1 | UHBR10, 13.5, 20 | 38.7 to 77.4 Gbit/s | Yes | Yes | Recent |
| USB-C DP Alt Mode, Thunderbolt | DisplayPort | As DisplayPort | Yes | Yes | Laptops |
| eDP | DisplayPort for internal panels | As DisplayPort | No | EDID; PSR | Laptops |
| LVDS (FPD-Link) | 3 to 4 pairs per link, 7 bits per clock | About 1 Gbit/s per pair | No | No | Industrial |
| MIPI DSI | D-PHY or C-PHY lanes, video or command mode | 2.5 Gbit/s per D-PHY 1.2 lane | No | No | Phones, embedded |
| DPI (parallel RGB) | One wire per bit, sync, clock | About 150 MHz | No | No | Small panels |
| SDI | Coaxial cable | 1.5 to 12 Gbit/s | Yes | No | Broadcast |

![Capacity of links compared with uncompressed modes](img/link-bandwidth.svg)

When a mode does not fit, the driver reduces the depth, uses 4:2:0, or enables **DSC**
(Display Stream Compression, about 3:1). A mode that disappears after a cable change is
often a DisplayPort link trained at a lower rate.

### Signals on the connectors

An **analog** link has one voltage for each color: it needs converters, and adds noise. A **parallel digital** link has one wire for each bit, and one clock
cycle for each pixel. A **serial digital** link has few pairs and a clock many times faster.

| Pins | VGA (DE-15) | DVI | HDMI type A | DisplayPort |
|---|---|---|---|---|
| Video | 1, 2, 3 (0.7 V) | TMDS: 1–2, 9–10, 17–18; second link: 4–5, 12–13, 20–21 | TMDS: 1–3, 4–6, 7–9 | Lanes: 1–3, 4–6, 7–9, 10–12 |
| Clock or sync | 13 (H), 14 (V) | 23, 24 | 10, 12 | In the data |
| Analog on DVI-I | | C1–C4, 8 | | |
| DDC | 12 (SDA), 15 (SCL) | 7 (SDA), 6 (SCL) | 16 (SDA), 15 (SCL) | AUX: 15, 17 |
| Hotplug detect | None; load detection | 16 | 19 | 18 |
| CEC | | | 13 | Through AUX |
| Power | 9 (+5 V) | 14 (+5 V) | 18 (+5 V) | 20 (+3.3 V) |

- **DVI-A** is analog only, **DVI-D** digital only, **DVI-I** both. *Dual link* doubles the data pairs above 165 MHz.
- **HDMI** adds *InfoFrames* in the blanking: AVI (format, color space), audio, HDR.
- **DisplayPort** sends packets. *Multi-Stream Transport* (MST) carries several monitors on one cable, by daisy chain or hub. In Linux, each monitor becomes a
  connector with a `PATH` property.
- **LVDS** panels send 3 or 4 data pairs and a clock, without packets or DDC. Two bit orders exist, *JEIDA* and *VESA* (SPWG): the wrong one gives false colors.
- **DSI** sends packets on 1 to 4 lanes. Its *command set* (DCS) configures the panel: exit sleep, display on, brightness. Vendors add private commands.
- **DPI** has 16, 18 or 24 data wires, a clock, HSYNC, VSYNC and *data enable*. Each signal can be active high or low, and data changes on one edge of the
  clock: check the polarities in the panel datasheet. With 16 or 18 bits, enable dithering.

### HDMI on Linux in 2026

HDMI 2.1 FRL needs support in each driver, and the HDMI Forum restricted open-source
implementations for years. Check the state of your driver before you promise 4K 120 Hz over
HDMI; DisplayPort has no such restriction.

## DDC, EDID, HPD and more {#edid}

| Mechanism | Role |
|---|---|
| **HPD** | Hotplug detect: a pin (or an AUX event) that says "a monitor is present" |
| **DDC** | I²C bus in the cable, or its emulation on DisplayPort AUX |
| **EDID** | 128-byte blocks at I²C address 0x50: identity, size, gamma, modes, capabilities |
| **DisplayID** | Modern replacement, often inside an EDID extension |
| **DDC/CI** | Commands to the monitor at address 0x37: brightness, input source (`ddcutil`) |
| **CEC** | Remote control bus of HDMI (`/dev/cecN`, `cec-ctl`) |
| **HDCP** | Encryption of the link; KMS property `Content Protection` |
| **VRR** | Variable refresh: Adaptive-Sync, HDMI VRR; KMS property `VRR_ENABLED` |
| **PSR, Panel Replay** | The panel refreshes itself while the image does not change |

Structure of the EDID base block:

| Bytes | Content |
|---|---|
| 0–7 | Header `00 FF FF FF FF FF FF 00` |
| 8–17 | Manufacturer (three letters in 15 bits), product, serial number, week, year |
| 18–19 | EDID version |
| 20–24 | Input type, size in centimeters, gamma, features |
| 25–34 | Chromaticity of the primaries |
| 35–53 | Established and standard timings |
| 54–125 | Four 18-byte descriptors: detailed timings, name, range limits |
| 126 | Number of extension blocks (CTA-861: audio, video codes, HDR, VRR) |
| 127 | Checksum: the sum of the 128 bytes is 0 modulo 256 |

`examples/c/edid-dump.c` decodes this block. Its test on a monitor of the test host printed
the manufacturer, the size, the preferred timing and the extensions.

<!-- include-code: c examples/c/edid-dump.c -->

## Bridges

A *bridge* converts one link to another: DSI to HDMI, DP to VGA, HDMI to CSI-2 (capture).
Linux models a chain of `drm_bridge` objects. An active DisplayPort to HDMI adapter is a
bridge with its own limits; a passive one asks the GPU to emit TMDS (DP++).

## Tearing and buffering

![Tearing, and the page flip that avoids it](img/tearing.svg)

| Method | Tearing | Latency | Note |
|---|---|---|---|
| Single buffer | Yes | Minimum | Consoles, simple tools |
| Double buffer, flip at vblank (FIFO) | No | Up to one frame, plus the queue | Default |
| Triple buffer, newest wins (mailbox) | No | Lower | Some frames are never shown |
| Immediate flip | Yes | Lowest | `DRM_MODE_PAGE_FLIP_ASYNC` |
| VRR | No | Low | The panel waits for the frame |

With several buffers, each one has a different age. A program that redraws only the damaged area must add the damage of all the frames since that buffer was
last drawn (`EGL_EXT_buffer_age`).

## When to use the hardware

Offload helps for video conversion and scaling, 3D, and composition at the refresh rate. It has a fixed cost: set up the job, start it, wait for an interrupt. For a
small rectangle, the CPU is faster. A 2D block or a display plane needs less energy than the GPU.

Rules, in order of importance: do not copy buffers; use few devices; let the camera or the display convert and scale; clip to the damaged area.

## Performance orders of magnitude

| Stream | Bandwidth |
|---|---|
| 1920×1080 XRGB8888 at 60 Hz, scanout | 498 MB/s |
| 3840×2160 XRGB8888 at 60 Hz, scanout | 1.99 GB/s |
| 3840×2160 NV12 at 60 Hz, scanout | 746 MB/s |
| 1920×1080 YUYV at 30 Hz from a camera | 124 MB/s |

Each full-screen composition reads all the source buffers and writes one more. *Direct
scanout* of a video on a hardware plane removes both, so the GPU can sleep.
