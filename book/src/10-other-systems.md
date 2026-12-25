# DirectFB and other display systems {#other-systems}

## DirectFB

DirectFB (1.0 in 2007) offered a small API on fbdev: surfaces, layers, windows, input and 2D
acceleration, without a server. Set-top boxes and industrial devices used it.

| Concept | Meaning | KMS equivalent |
|---|---|---|
| `IDirectFB` | Entry point | DRM device |
| `IDirectFBDisplayLayer` | Hardware layer | Plane |
| `IDirectFBSurface` | Pixels, blit, flip | Framebuffer |
| `IDirectFBWindow` | Window in a layer | Compositor surface |
| `IDirectFBEventBuffer` | Input | libinput |
| Fusion | Multi-application mode with a kernel module | A compositor |
| Cooperative level | Shared or exclusive use | DRM master |

```c
IDirectFB *dfb; IDirectFBSurface *s;
DFBSurfaceDescription d = { .flags = DSDESC_CAPS, .caps = DSCAPS_PRIMARY | DSCAPS_FLIPPING };
DirectFBInit(&argc, &argv);
DirectFBCreate(&dfb);
dfb->SetCooperativeLevel(dfb, DFSCL_FULLSCREEN);
dfb->CreateSurface(dfb, &d, &s);
s->SetColor(s, 0x20, 0x60, 0xc0, 0xff);
s->FillRectangle(s, 0, 0, 200, 100);
s->Flip(s, NULL, DSFLIP_WAITFORSYNC);
```

This fragment shows the API; we did not run it. The last release of the original project is
1.7.7 (2015), and GTK, Qt 6 and SDL 3 removed or never had its backends. **DirectFB2** is a fork
that adds a DRM/KMS backend. For a new product, use KMS directly, a toolkit on KMS, or a kiosk
compositor.

## Full screen without a desktop

| Solution | How | When |
|---|---|---|
| SDL on KMS | `SDL_VIDEO_DRIVER=kmsdrm` | Games, media boxes |
| Qt on KMS | `QT_QPA_PLATFORM=eglfs` (GPU) or `linuxfb` | One Qt process |
| GStreamer | `kmssink` | One video |
| mpv | `mpv --vo=drm` or `--gpu-context=drm` | Player on a console |
| LVGL | DRM or fbdev driver | Small devices |
| Slint | `linuxkms` backend | Rust, C++, embedded |
| cage, Ubuntu Frame, Weston kiosk shell | Compositor for one application | The application can be any Wayland client |
| kmscon | Terminal on KMS with fonts and Unicode | Console |

A kiosk compositor costs a few megabytes and gives input, hotplug, screen capture and
isolation. Prefer it if more than one process draws.

## Android

**SurfaceFlinger** is the compositor, and the **Hardware Composer** HAL assigns layers to hardware
planes, as atomic KMS does. *Gralloc* allocates the buffers, and `BufferQueue` with fences
transports them. Devices with an upstream kernel use `drm_hwcomposer`. *Waydroid* runs Android
in a container on a Wayland compositor.

## Remote display

| Tool | Principle |
|---|---|
| X11 forwarding (`ssh -X`) | X protocol over the network |
| Xvfb, Xvnc, Xephyr | X servers in memory, over VNC, or in a window |
| xpra | "screen for X11" |
| waypipe | Proxy of the Wayland protocol with video compression |
| VNC (RFB), RDP | Image protocols: `wayvnc`, `gnome-remote-desktop`, `krdp`, `xrdp`, FreeRDP |
| Sunshine and Moonlight | Low-latency video, hardware encoder |
| SPICE, virtio-gpu | Virtual machine display |

## History

| System | Role |
|---|---|
| SVGAlib | Console graphics with direct access to the VGA registers; root needed |
| GGI, KGI | A project for kernel graphics in the 1990s; many ideas came back in KMS |
| Nano-X (Microwindows), Qt/Embedded QWS | Small window systems |
| Y Windows, Fresco | Attempts to replace X11 |
| Mir (first version) | Display server of Canonical; now a Wayland library |
| NeWS | PostScript window system of Sun |
