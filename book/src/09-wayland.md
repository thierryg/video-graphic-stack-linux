# Wayland {#wayland}

## Model

Wayland is a protocol between a client and a **compositor**. The compositor is at the same time
the display server, the window manager and the compositing manager. There is no drawing
request: the client gives finished buffers.

![Wayland architecture with Xwayland and PipeWire](img/wayland-arch.svg)

The connection is the Unix socket `$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY`. Messages are calls on
*objects*: *requests* from the client, *events* from the compositor. File descriptors (shared
memory, dma-bufs, keymaps, fences) go through the same socket. Protocols are XML files, and
`wayland-scanner` generates C code from them.

| Object | Role |
|---|---|
| `wl_display`, `wl_registry` | Root object; list of the global interfaces |
| `wl_compositor`, `wl_surface` | A rectangle of pixels |
| `wl_shm`, `wl_buffer` | Buffer in shared memory |
| `xdg_wm_base`, `xdg_surface`, `xdg_toplevel` | A window: title, size, maximize, close |
| `wl_seat`, `wl_pointer`, `wl_keyboard`, `wl_touch` | Input |
| `wl_output`, `xdg_output` | A monitor |
| `wl_subsurface` | A child surface; can go to a hardware plane |
| `wl_data_device` | Clipboard, drag and drop |

## Double-buffered state

`attach`, `damage`, `set_buffer_scale` and others change a *pending* state. `wl_surface.commit`
applies it in one step. The user never sees a half-finished change.

![Life of one frame](img/wayland-frame.svg)

The frame callback gives the rhythm: a hidden window receives none, and stops drawing.

### Order of the first messages of a window

1. Create `wl_surface`, `xdg_surface`, `xdg_toplevel`; commit **without** a buffer.
2. Wait for `xdg_surface.configure`; answer with `ack_configure`.
3. Attach a buffer, add damage, commit. The window appears.

A buffer attached before the first `configure` is a protocol error, and the connection is closed.

## Protocols

| Protocol | Role |
|---|---|
| `linux-dmabuf-v1` | GPU buffers, with format and modifier feedback for each surface |
| `linux-drm-syncobj-v1` | Explicit synchronization |
| `presentation-time` | Real presentation time of a frame |
| `viewporter`, `fractional-scale-v1` | Crop, scale, fractional densities |
| `tearing-control-v1`, `fifo-v1`, `commit-timing-v1` | Low latency, pacing |
| `color-management-v1`, `color-representation-v1` | HDR, ICC profiles, YUV matrices |
| `content-type-hint-v1` | Video, photo or game |
| `idle-inhibit`, `ext-idle-notify-v1` | Screen saver |
| `ext-session-lock-v1` | Screen lock |
| `ext-image-copy-capture-v1` | Screen capture (successor of `wlr-screencopy`) |
| `wlr-layer-shell` | Panels, wallpapers |
| `wlr-output-management` | Output configuration (`wlr-randr`, `kanshi`) |
| `pointer-constraints`, `relative-pointer` | Games |

A compositor implements the protocols that it chooses. `wayland-info` lists them;
<https://wayland.app> documents them and shows a support table.

### Core objects

| Global | Gives |
|---|---|
| `wl_display`, `wl_registry` | Connection; list of globals; `wl_registry_bind()` |
| `wl_compositor` | `wl_surface` and `wl_region` (input area, opaque area) |
| `wl_subcompositor` | `wl_subsurface`: a surface placed in another, for example a video |
| `wl_shm` | `wl_shm_pool`, then `wl_buffer` in shared memory |
| `wl_seat` | `wl_pointer`, `wl_keyboard`, `wl_touch` |
| `wl_output` | Geometry, mode, scale |
| `wl_data_device_manager` | Clipboard, drag and drop |

A **request** goes to the compositor and an **event** comes from it. An error is an event that ends the connection. Messages have a compact binary form (*marshalling*); they wait in a buffer
until `wl_display_flush()` or a blocking `wl_display_dispatch()`. A *proxy* represents each object in the client. `libwayland` only transports messages; it draws nothing.

An opaque region lets the compositor skip the windows below. Shells other than the desktop have their own protocols: IVI-shell for vehicles, layer-shell for panels.

### From a click to the screen

1. The compositor reads the event with libinput.
2. It finds the surface with its own scene graph, including scale and rotation, and sends the event in local coordinates.
3. The client draws in a buffer, and commits it with the damage.
4. The compositor redraws the damaged area, or gives the buffer to a plane, and flips.

### OpenGL and Vulkan clients

`eglGetPlatformDisplay()` takes the `wl_display`. `wl_egl_window_create()` wraps a `wl_surface`, and `eglCreatePlatformWindowSurface()` makes it a target for OpenGL. Then
`eglSwapBuffers()` attaches and commits a buffer. Mesa first used a private protocol, `wl_drm`, with the DRM magic; `linux-dmabuf` and render nodes replaced it.

## Compositors

| Compositor | Base | Use |
|---|---|---|
| Mutter | Own (Clutter lineage) | GNOME |
| KWin | Own (Qt) | KDE Plasma |
| Weston | libweston | Reference, embedded, kiosk |
| Sway, labwc, river, Wayfire, dwl, cage | wlroots | Tiling, stacking, kiosk |
| Hyprland | Aquamarine (own) | Tiling with animations |
| niri, cosmic-comp, xfwl4 | Smithay (Rust) | Scrollable tiling, COSMIC, Xfce preview |
| gamescope | Own, Vulkan | Games, Steam Deck |
| Mir (Miriway, Ubuntu Frame) | Mir | Embedded, kiosk |

## Capture and permissions

A client cannot read the screen or the global input. The `xdg-desktop-portal` D-Bus service asks
the user, then gives a PipeWire stream:

| Portal | Result |
|---|---|
| `ScreenCast` | PipeWire stream of a monitor or a window |
| `RemoteDesktop`, `InputCapture` | Input with libei |
| `Screenshot`, `Camera` | A file; access to cameras through PipeWire |

If screen sharing fails in a browser, check that PipeWire runs, and that the portal *backend*
of your compositor is installed (`xdg-desktop-portal-gnome`, `-kde`, `-wlr`, `-hyprland`).

## Xwayland

Xwayland is an X server whose screen is a Wayland client. Most compositors start it on demand. It has
no access to the hardware. X11 applications under Xwayland can see each other, but not the
Wayland windows. Find them with `xlsclients` or `xwininfo -root -tree`.

## Debug

`weston --debug` enables its debug protocol, and `weston --logger-scopes=log,drm-backend` selects the messages. The Weston *timeline* records the time of each repaint; `wesgr` draws it.

```sh
echo $XDG_SESSION_TYPE $WAYLAND_DISPLAY
wayland-info                         # globals, outputs, formats
WAYLAND_DEBUG=1 foot 2>&1 | less     # every message
weston --backend=headless --socket=test &        # compositor without a screen
WAYLAND_DISPLAY=test weston-simple-shm
```

<!-- include-code: c examples/c/wl-shm-window.c -->
