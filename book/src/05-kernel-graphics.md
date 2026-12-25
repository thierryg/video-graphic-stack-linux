# Kernel graphics: TTY, fbdev and DRM/KMS {#kernel-graphics}

## Terminals and virtual consoles

A TTY is a character device with a line discipline. A *virtual terminal* (VT) is a TTY on the
local screen and keyboard. `fbcon` draws its text on a framebuffer. A graphical session owns
one VT and must cooperate with the kernel:

| ioctl on `/dev/ttyN` | Role |
|---|---|
| `KDSETMODE` with `KD_GRAPHICS` | The kernel stops drawing text |
| `KDSKBMODE` with `K_OFF` | Keys no longer go to the TTY |
| `VT_SETMODE` with `VT_PROCESS` | A signal asks for permission before a VT switch |
| `VT_RELDISP` | Answer to this signal |
| `VT_ACTIVATE`, `VT_WAITACTIVE` | Switch to a VT (`chvt`) |

If a compositor crashes in `KD_GRAPHICS`, the screen is frozen: use SysRq+R and then Ctrl+Alt+F3,
or `kbd_mode -u` and `chvt` over SSH. Today `systemd-logind` or `seatd` do most of this work.

### Take and release the terminal

This is what a display server does without logind (from the manual page `ioctl_console(2)`; a fragment):

```c
struct vt_mode vt = { .mode = VT_PROCESS, .relsig = SIGUSR1, .acqsig = SIGUSR2 };
int old_kb;

ioctl(tty, KDGKBMODE, &old_kb);           /* save, to restore at exit */
ioctl(tty, KDSETMODE, KD_GRAPHICS);       /* no more text */
ioctl(tty, KDSKBMODE, K_OFF);             /* Ctrl+C has no effect now */
ioctl(tty, VT_SETMODE, &vt);              /* ask me before a switch */

/* SIGUSR1: the user wants to leave */
ioctl(card, DRM_IOCTL_DROP_MASTER, 0);
ioctl(tty, VT_RELDISP, 1);                /* 1 = permission */

/* SIGUSR2: we are back */
ioctl(tty, VT_RELDISP, VT_ACKACQ);
ioctl(card, DRM_IOCTL_SET_MASTER, 0);     /* then set the complete mode again */
```

Do the work in the main loop, not in the signal handler. A program that does not answer blocks the VT switch. *Pseudo-terminals* (`/dev/pts/N`), used by
terminal emulators and SSH, have no relation with the screen.

## fbdev: the legacy framebuffer

`/dev/fb0` is one linear framebuffer: `FBIOGET_VSCREENINFO` (size, depth, virtual size),
`FBIOGET_FSCREENINFO` (stride, physical address), `mmap()`, `FBIOPAN_DISPLAY`. It has no
hotplug, no planes, no buffer sharing and no fences. New fbdev drivers are not accepted.
DRM drivers offer an *fbdev emulation* for `fbcon` and for old programs.

```sh
cat /sys/class/graphics/fb0/{name,virtual_size,bits_per_pixel,stride}
dd if=/dev/urandom of=/dev/fb0 bs=1M count=4      # noise on the text console
```

| ioctl | Role |
|---|---|
| `FBIOGET_FSCREENINFO` | Fixed data: driver name, memory size, `line_length` |
| `FBIOGET_VSCREENINFO`, `FBIOPUT_VSCREENINFO` | Resolution, depth, position of each color, timings |
| `FBIOPAN_DISPLAY` | Show another part of a taller buffer: double buffering with `yoffset` |
| `FBIO_WAITFORVSYNC` | Wait for vblank, if the driver supports it |
| `FBIOBLANK` | Power down the display |

## DRM: two functions, one subsystem

The Direct Rendering Manager has two parts. **GEM** and the driver-specific ioctls allocate
memory and submit jobs. **KMS** (kernel mode setting) controls the displays.

![KMS objects and their relations](img/kms-objects.svg)

| Object | Represents | Important properties |
|---|---|---|
| Framebuffer | Buffers with a size, a format and a modifier | |
| Plane | A source of pixels with a rectangle | `type`, `FB_ID`, `CRTC_ID`, `SRC_*`, `CRTC_*`, `IN_FORMATS`, `zpos`, `alpha`, `rotation`, `COLOR_ENCODING` |
| CRTC | Timing generator and blender of one pipeline | `ACTIVE`, `MODE_ID`, `GAMMA_LUT`, `CTM`, `VRR_ENABLED`, `OUT_FENCE_PTR` |
| Encoder | Conversion to a link; almost historical in the API | |
| Connector | A physical port and its monitor | `EDID`, `CRTC_ID`, `max bpc`, `Colorspace`, `HDR_OUTPUT_METADATA`, `link-status` |

### Connector names

A name is the type and an index for each card: `card1-HDMI-A-1`.

| Type | Meaning | Type | Meaning |
|---|---|---|---|
| `VGA` | Analog | `eDP` | Internal DisplayPort panel |
| `DVI-I`, `DVI-D`, `DVI-A` | DVI variants | `LVDS` | Internal LVDS panel |
| `HDMI-A`, `HDMI-B` | HDMI (B is dual link, unused) | `DSI` | MIPI panel |
| `DP` | DisplayPort, USB-C, Thunderbolt | `DPI` | Parallel panel |
| `Virtual` | Virtual machine, `vkms` | `Writeback` | Composition to memory |
| `SPI`, `USB` | Small panels, USB displays | `Composite`, `SVIDEO`, `TV` | Analog television |

## The legacy and the atomic API

The legacy API has one ioctl for each action: `SETCRTC`, `PAGE_FLIP`, `CURSOR`, `SETPLANE`.
Several changes cannot be applied in the same frame, and there is no way to test a
configuration.

With the **atomic** API, all the state is in *properties*. A commit is a list of
(object, property, value). The kernel applies all of it or nothing.

| Flag | Effect |
|---|---|
| `DRM_MODE_ATOMIC_TEST_ONLY` | Check only; the answer is yes or no |
| `DRM_MODE_ATOMIC_NONBLOCK` | Return before the commit is done |
| `DRM_MODE_ATOMIC_ALLOW_MODESET` | Accept a change that can blank the screen |
| `DRM_MODE_PAGE_FLIP_EVENT` | Send an event at completion |
| `DRM_MODE_PAGE_FLIP_ASYNC` | Do not wait for vblank (tearing) |

![An atomic commit with explicit synchronization](img/atomic-commit.svg)

A compositor uses `TEST_ONLY` to try plane layouts: video on an overlay plane, cursor on the
cursor plane, everything else on the primary plane. If the driver refuses, it composes with
the GPU.

### Minimal sequence for a client

1. Open `/dev/dri/cardN`; the first opener becomes DRM master.
2. Enable `DRM_CLIENT_CAP_UNIVERSAL_PLANES` and `DRM_CLIENT_CAP_ATOMIC`.
3. Read the resources; choose a connected connector, a mode, a CRTC and a primary plane.
4. Create two buffers (dumb or GBM), and a framebuffer for each: `ADDFB2`.
5. Create a mode blob, then commit with `ALLOW_MODESET`.
6. For each frame: draw in the back buffer, commit `FB_ID`, wait for the event.

<!-- include-code: c examples/c/kms-atomic.c -->

### The legacy sequence, ioctl by ioctl {#legacy-kms}

libdrm is a thin wrapper around these calls: it allocates the arrays and restarts interrupted ioctls. Old programs still use them, and they show the object
model well.

| Step | ioctl (`DRM_IOCTL_…`) | Result |
|---|---|---|
| Identify | `VERSION`, `GET_CAP` | Driver name; `DUMB_BUFFER`, `PRIME`, `ADDFB2_MODIFIERS`, `ASYNC_PAGE_FLIP` |
| Announce | `SET_CLIENT_CAP` | See all the planes, use atomic |
| Own the display | `SET_MASTER`, `DROP_MASTER` | Only one master at a time |
| List | `MODE_GETRESOURCES`, `MODE_GETPLANERESOURCES` | Object numbers |
| Find a screen | `MODE_GETCONNECTOR` | State, modes, encoders. With `count_modes = 0`, it reads the EDID: slow |
| Find a CRTC | `MODE_GETENCODER` | Bit mask `possible_crtcs` |
| Allocate | `MODE_CREATE_DUMB`, `MODE_MAP_DUMB` | Handle, pitch, size; offset for `mmap()` |
| Describe | `MODE_ADDFB2` | Framebuffer number, up to 4 planes, with modifiers |
| Set the mode | `MODE_SETCRTC` | Picture on the screen |
| Next frame | `MODE_PAGE_FLIP` | Primary plane only; optional event |
| Overlay, cursor | `MODE_SETPLANE`, `MODE_CURSOR`, `MODE_CURSOR2` | Not synchronized with the flip. `CURSOR2` adds the hotspot, for virtual machines |
| Properties | `MODE_OBJ_GETPROPERTIES`, `MODE_GETPROPERTY`, `MODE_OBJ_SETPROPERTY` | Ranges, enumerations, blobs |
| Time | `WAIT_VBLANK` | Block, or request an event |

Most list calls run **twice**: once for the counts, once with arrays of this size. Events arrive with `read()` on the same file descriptor, which `poll()` can watch.
Each event starts with a `struct drm_event` (type, length).

The following program does the complete sequence without libdrm. On virtio-gpu it did 60 flips; this driver has no vblank, so the flips are not limited to
60 Hz and `WAIT_VBLANK` returns `EOPNOTSUPP`.

<!-- include-code: c examples/c/kms-legacy.c -->

### Nodes, master and authentication

DRM uses major number 226. Primary nodes (`cardN`) have minors from 0 and render nodes (`renderDN`) from 128. The master can configure the display; a
privileged process, or logind on its behalf, gives this role.

Before render nodes (2013), a client of the X server needed the *magic* protocol to use the GPU: `GET_MAGIC` returned a number, the client sent it to the
server, and the server, as master, approved it with `AUTH_MAGIC`. Buffers were shared with *flink* names, global integers that any
authenticated client could guess. File descriptors replaced both.

## Memory: GEM, dumb buffers, dma-buf

| Allocator | For | Note |
|---|---|---|
| Dumb buffer (`CREATE_DUMB`) | CPU drawing | Portable; not for GPU rendering |
| GBM (Mesa) | GPU rendering and scanout | Chooses tiling and modifiers |
| Driver ioctls | Mesa drivers | Not portable |
| dma-heap (`/dev/dma_heap`) | Buffers without a DRM device | Cameras, codecs |
| udmabuf | A memfd seen as a dma-buf | Virtual machines, tests |

A GEM *handle* is an integer local to one open file. To share a buffer, convert it to a
file descriptor (PRIME) and send the descriptor over a Unix socket (`SCM_RIGHTS`):

```c
int fd;
drmPrimeHandleToFD(card, handle, DRM_CLOEXEC | DRM_RDWR, &fd);   /* export */
drmPrimeFDToHandle(other, fd, &handle2);                          /* import */
```

CPU access to a dma-buf must be between two `DMA_BUF_IOCTL_SYNC` calls (start and end), or
the caches can hold old data on non-coherent machines.

## Synchronization

**Implicit** synchronization attaches fences to the buffer (`dma_resv`): the kernel makes
each user wait for the previous writer. It is simple, but the driver must guess, and Vulkan
does not work this way.

**Explicit** synchronization passes the fences between programs:

| Object | Content |
|---|---|
| `dma_fence` | Kernel object: one job, signaled once, in finite time |
| `sync_file` | File descriptor for a fence; `IN_FENCE_FD`, `OUT_FENCE_PTR` |
| `drm_syncobj` | Container for a fence; a *timeline* has a 64-bit counter |

Wayland has `linux-drm-syncobj-v1`, and X11 has DRI3 1.4, for timeline objects. Both arrived in
2024 and fixed the flicker of the NVIDIA driver on Wayland.

Without fences, the CPU must wait for one device before it starts the next. With fences, the program submits all the jobs in advance, and the kernel or the hardware starts
each one at the right time.

| ioctl | Role |
|---|---|
| `SYNCOBJ_CREATE`, `SYNCOBJ_DESTROY` | Handle of a container |
| `SYNCOBJ_HANDLE_TO_FD`, `SYNCOBJ_FD_TO_HANDLE` | Share the container, or export and import a `sync_file` with the flag for it |
| `SYNCOBJ_WAIT`, `SYNCOBJ_TIMELINE_WAIT` | Wait on the CPU |

## Vblank

The driver counts vertical blanking intervals. Page flips complete at this time.
`drmWaitVBlank()` and flip events give the sequence and a `CLOCK_MONOTONIC` timestamp.
Virtual drivers can lack a real counter: in our tests on virtio-gpu and on `vdisp_min`, the
counter does not advance, although the flips complete.

## Drivers

| Driver | Hardware |
|---|---|
| `i915`, `xe` | Intel; `xe` for recent generations |
| `amdgpu`, `radeon` | AMD; `radeon` for old chips |
| `nouveau`, `nova` | NVIDIA; `nova` is a new driver in Rust, in development |
| `nvidia-drm` | NVIDIA out-of-tree driver; KMS with `modeset=1` |
| `msm`, `panfrost`, `panthor`, `lima`, `etnaviv`, `v3d`, `vc4`, `asahi` | GPUs of SoCs |
| `rockchip`, `sun4i-drm`, `imx`, `mediatek`, `tidss`, `stm` | Display controllers of SoCs |
| `simpledrm` | Framebuffer of the firmware, before the real driver loads |
| `virtio-gpu`, `vmwgfx`, `qxl`, `bochs`, `hyperv_drm` | Virtual machines |
| `vkms` | Software KMS for tests |
| `udl`, `gud`, `ssd130x`, `mipi-dbi` family | USB adapters and small panels |

### Render drivers

KMS has one API for all the hardware. Rendering does not: each driver has its own ioctls, and the abstraction is in user space (Mesa). All of them do the same things:
create and map buffer objects, submit command lists, wait for the end, report counters. The kernel checks that a job cannot access the memory of
others, by its page tables or by validation of the commands. `drivers/gpu/drm/scheduler/` is the common job scheduler.

### Read the source

| Path in the kernel | Good for |
|---|---|
| `drivers/gpu/drm/vkms/` | The smallest complete KMS driver |
| `drivers/gpu/drm/tiny/` | Drivers in one file |
| `drivers/gpu/drm/vc4/` | Atomic KMS on real hardware (Raspberry Pi) |
| `drivers/gpu/drm/v3d/` | A compact render driver: `v3d_drv.c`, `v3d_gem.c`, `v3d_sched.c` |
| `drivers/gpu/drm/drm_atomic_helper.c` | What the helpers do with a commit |
| `include/uapi/drm/` | The API of user space |

Manual pages: `drm(7)`, `drm-kms(7)`, `drm-memory(7)`. Discussion: the list `dri-devel@lists.freedesktop.org`, and `#dri-devel` on OFTC.

## Observe

```sh
cat /sys/class/drm/card*-*/status                 # connectors
sudo cat /sys/kernel/debug/dri/0/state            # complete atomic state
sudo cat /sys/kernel/debug/dri/0/clients          # who uses the device
echo 0x1ff | sudo tee /sys/module/drm/parameters/debug   # very verbose; 0 to stop
drm_info                                          # objects and properties, readable
sudo cat /sys/kernel/debug/dma_buf/bufinfo        # shared buffers
```

<!-- include-code: c examples/c/drm-enum.c -->
