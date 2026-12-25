# Tool catalog {#tools}

Package names are those of Debian and Ubuntu.

## Display and KMS

| Tool | Package | Use |
|---|---|---|
| `modetest`, `vbltest`, `proptest` | libdrm-tests | Low-level KMS tests |
| `drm_info` | drm-info | Objects, properties, formats |
| `kmscube` | kmscube | GBM, EGL, KMS test |
| `edid-decode` | edid-decode | EDID and timings |
| `ddcutil` | ddcutil | Settings of the monitor |
| `cvt`, `gtf` | xcvt, xserver-xorg-core | Mode lines |
| `fbset`, `fbi`, `fim` | fbset, fbi, fim | Legacy framebuffer |
| `con2fbmap`, `chvt`, `deallocvt`, `openvt` | fbset, kbd | Consoles |
| `brightnessctl`, `light` | brightnessctl, light | Backlight |
| `igt-gpu-tools` | intel-gpu-tools | Test suite, `intel_gpu_top` |

## X11

| Tool | Package | Use |
|---|---|---|
| `xrandr`, `arandr`, `autorandr` | x11-xserver-utils, arandr, autorandr | Outputs |
| `xdpyinfo`, `xwininfo`, `xprop`, `xev` | x11-utils | Inspection |
| `xinput`, `setxkbmap`, `xmodmap` | xinput, x11-xkb-utils | Input |
| `xdotool`, `wmctrl` | same names | Automation |
| `xtrace` | xtrace | Protocol |
| `Xvfb`, `Xephyr`, `Xvnc` | xvfb, xserver-xephyr, tigervnc | Virtual servers |
| `picom` | picom | Compositing manager |

## Wayland

| Tool | Package | Use |
|---|---|---|
| `wayland-info` | wayland-utils | Globals |
| `weston` and clients | weston | Reference compositor, tests |
| `wlr-randr`, `kanshi`, `wdisplays` | same names | Outputs on wlroots |
| `wev` | wev | Input events |
| `grim`, `slurp`, `wf-recorder` | same names | Capture |
| `wl-copy`, `wl-paste` | wl-clipboard | Clipboard |
| `wtype`, `ydotool` | same names | Automation |
| `waypipe` | waypipe | Remote display |

## GPU

| Tool | Package | Use |
|---|---|---|
| `glxinfo`, `eglinfo`, `glxgears` | mesa-utils | OpenGL |
| `vulkaninfo`, `vkcube` | vulkan-tools | Vulkan |
| `vainfo`, `vdpauinfo` | same names | Video acceleration |
| `nvtop`, `radeontop`, `intel_gpu_top` | nvtop, radeontop, intel-gpu-tools | Load |
| `apitrace`, RenderDoc | apitrace, renderdoc | Capture of API calls |
| `mangohud`, `gamescope` | same names | Overlay, nested compositor |
| `glmark2`, `vkmark` | same names | Benchmarks |

## Cameras

| Tool | Package | Use |
|---|---|---|
| `v4l2-ctl`, `media-ctl`, `v4l2-compliance`, `v4l2-dbg` | v4l-utils | Reference tools |
| `qv4l2`, `qvidcap` | qv4l2 | Graphical |
| `guvcview`, `cheese`, `snapshot`, `webcamoid` | same names | Applications |
| `uvcdynctrl` | uvcdynctrl | UVC extension controls |
| `cameractrls` | cameractrls | Controls, presets |
| `v4l2loopback-ctl` | v4l2loopback-utils | Virtual cameras |
| `cam`, `qcam` | libcamera-tools | libcamera |
| `yavta` | yavta | Test of raw capture |
| `gphoto2`, `scrcpy` | same names | Cameras and phones as a source |
| `motion`, `fswebcam`, `ustreamer` | same names | Surveillance, one frame, MJPEG over HTTP |

## Multimedia

| Tool | Package | Use |
|---|---|---|
| `ffmpeg`, `ffprobe`, `ffplay` | ffmpeg | Conversion, analysis |
| `gst-launch-1.0`, `gst-inspect-1.0`, `gst-discoverer-1.0` | gstreamer1.0-tools and others | Pipelines |
| `mpv`, `vlc`, `cvlc` | mpv, vlc | Players |
| `mediainfo`, `mkvinfo`, `MP4Box` | mediainfo, mkvtoolnix, gpac | Containers |
| OBS Studio | obs-studio | Production, virtual camera |
| `pw-cli`, `pw-top`, `pw-dump`, `wpctl`, `qpwgraph` | pipewire-bin, wireplumber, qpwgraph | PipeWire |
| MediaMTX | upstream | RTSP, WebRTC and HLS server |

## Hardware

| Tool | Package | Use |
|---|---|---|
| `lspci`, `setpci` | pciutils | PCI |
| `lsusb`, `usb-devices` | usbutils | USB |
| `lshw`, `hwinfo`, `inxi` | same names | Summaries |
| `dmidecode`, `acpidump`, `iasl` | dmidecode, acpica-tools | Firmware |
| `i2cdetect`, `i2cget` | i2c-tools | I²C |
| `udevadm` | udev | Devices and events |
| `usbmon`, `tshark` | tshark | USB trace |
| `usbip` | usbip | USB over the network |
| `usbguard` | usbguard | USB policy |

## Kernel tracing

| Tool | Use |
|---|---|
| `trace-cmd`, `perf`, `bpftrace` | Events of DRM, V4L2, dma-fence |
| `gpuvis`, Perfetto | Time view of frames |
| `strace -e ioctl` | ioctls decoded for V4L2 and in part for DRM |
