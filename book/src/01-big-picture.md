# The big picture {#big-picture}

![The layers of the stack, from applications to hardware](img/stack-overview.svg)

## Four questions that explain the design

**Who owns the screen?** One process at a time: the *DRM master* of a display device. It is
a display server (X.Org), a Wayland compositor, or a full-screen program such as `kmscube`.
Everybody else gives it buffers.

**Who draws?** Applications. A client renders into its own buffer, with the CPU or with the
GPU through a *render node*. The display server only assembles the buffers.

**How do pixels move?** As references, not as copies. A *dma-buf* is a file descriptor for
a memory buffer. The camera, the video decoder, the GPU and the display controller import
the same buffer. A copy of 4K XRGB8888 at 60 Hz costs 2 GB/s, so each avoided copy counts.

**When are pixels ready?** *Fences* answer this: small kernel objects that are signaled when
the hardware completes a job.

## Two directions, one symmetry

| | Input: camera | Output: display |
|---|---|---|
| Kernel subsystem | Media (V4L2) | DRM/KMS |
| Device node | `/dev/videoN`, `/dev/mediaN` | `/dev/dri/cardN`, `/dev/dri/renderDN` |
| Topology | Entities, pads, links | Planes, CRTCs, encoders, connectors |
| Buffer queue | videobuf2 | Atomic commits, GEM |
| Monitor or camera description | USB descriptors, device tree | EDID, device tree |
| Description of pixels | FourCC (V4L2 codes) | FourCC and modifiers (DRM codes) |
| User-space library | libv4l, libcamera | libdrm, Mesa, GBM |
| Sharing between applications | PipeWire | Compositor |
| Test driver in the kernel | `vivid`, `vimc` | `vkms` |
| Driver of this book | [`usbcam_min`](#webcam-driver) | [`vdisp_min`](#display-driver) |

## Device nodes

| Node | Subsystem | Typical access |
|---|---|---|
| `/dev/dri/card0` | DRM primary node: modeset and render | `video` group, or logind for the active session |
| `/dev/dri/renderD128` | DRM render node: GPU jobs only, no modeset | `render` group, or logind |
| `/dev/fb0` | Legacy framebuffer | `video` group |
| `/dev/video0` | V4L2 capture, output, codec or metadata | `video` group, or logind |
| `/dev/media0` | Media controller graph | `video` group |
| `/dev/v4l-subdev0` | Direct access to a sensor or an ISP block | `video` group |
| `/dev/v4l2loopback` | Creation of virtual cameras | root |
| `/dev/input/event*` | evdev input | `input` group, or logind |
| `/dev/tty1` | Virtual terminal | Owner of the session |
| `/dev/dma_heap/*` | Allocation of dma-bufs without a GPU | root, or udev rules |

`systemd-logind` gives the active user access in two ways: it adds an ACL to the nodes that
have the udev tag `uaccess`, and it opens DRM and input devices for the compositor with the
D-Bus call `TakeDevice`. It revokes them at a VT switch.

## History

![Forty years of graphics and video on Unix and Linux](img/timeline.svg)

Three movements explain the present:

1. **From user space to the kernel.** XFree86 drivers accessed the hardware directly from a
   root process. Kernel mode setting (2009) moved display control to the kernel, and the X
   server could run without privileges.
2. **From server-side drawing to client-side buffers.** X11 clients sent drawing commands.
   Modern toolkits send finished images. Wayland keeps only this second model.
3. **From one framework per device to shared buffers.** dma-buf (2012) and explicit fences
   let independent drivers cooperate.

In 2026 this transition reached the desktops: GNOME 50 (March 2026) and KDE Plasma 6.8
(October 2026) no longer have an X11 session. X11 applications continue to run through
Xwayland, which now has its own releases.
