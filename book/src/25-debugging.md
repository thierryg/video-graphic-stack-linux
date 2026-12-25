# Debugging, performance and security {#debugging}

## Method

1. **Locate the layer.** Test from the bottom: kernel, then library, then application.
2. **Replace one side.** `vivid` instead of the camera, `videotestsrc` instead of the source, `weston --backend=headless` instead of the screen.
3. **Measure before you change.**

| Symptom | First test |
|---|---|
| Black screen at boot | `nomodeset` to start, then the kernel log |
| Monitor not detected | `cat /sys/class/drm/*/status`, other cable, `dmesg` with `drm.debug=0x1ff` |
| Mode is missing | `edid-decode`, link bandwidth, `mode_valid` messages in the debug log |
| Slow desktop | `glxinfo -B`: is it llvmpipe? |
| Tearing | X11: compositing manager or `TearFree`. Wayland: full-screen window with tearing control |
| Camera absent | `lsusb`, then `dmesg`, then `v4l2-ctl --list-devices` |
| Camera present, application refuses | Permissions, other user (`fuser`), format list |
| Low camera rate | YUYV over USB 2.0, or automatic exposure in the dark |
| Flash or shifted lines | FIFO underrun in the log; memory frequency, too many planes |

## Logs and traces

```sh
sudo dmesg -w
echo 0x1ff | sudo tee /sys/module/drm/parameters/debug
echo 0x3f | sudo tee /sys/class/video4linux/video0/dev_debug        # all the V4L2 ioctls
strace -f -e trace=ioctl,openat,mmap ./program
sudo trace-cmd record -e v4l2 -e vb2 -e drm -e dma_fence sleep 5 && trace-cmd report | head -50
sudo bpftrace -e 'tracepoint:drm:drm_vblank_event { @[args->crtc] = count(); } interval:s:1 { print(@); clear(@); }'
```

| Program | Variable |
|---|---|
| Mesa | `MESA_DEBUG=1`, `LIBGL_DEBUG=verbose`, `EGL_LOG_LEVEL=debug`, `VK_LOADER_DEBUG=all` |
| Vulkan | `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` |
| Wayland client | `WAYLAND_DEBUG=1` |
| GStreamer | `GST_DEBUG=3,v4l2*:6` |
| PipeWire | `PIPEWIRE_DEBUG=3` |
| libcamera | `LIBCAMERA_LOG_LEVELS=*:DEBUG` |
| VLC | `-vvv` |

A GPU hang leaves a dump in `/sys/class/drm/card0/error` (Intel) or `/sys/class/devcoredump/`. Attach it to the bug report before the next reboot.

## Latency from camera to screen

| Stage | Typical delay at 30 fps |
|---|---|
| Exposure and readout | 10–33 ms |
| Processing and MJPEG in the camera | 5–30 ms |
| USB transfer | Up to one frame |
| V4L2 queue | 0 to N frames: always take the newest |
| Decoding, conversion | 2–10 ms |
| v4l2loopback | Less than 1 ms, plus the wait of the reader |
| Compositor and scanout | 8–33 ms |
| Monitor | 5–20 ms |

Measure it: film a millisecond clock and its image on the screen with a phone, then subtract. This is the only method that includes the monitor.

Rules: few buffers, no wait on a clock (`sync=false`), drop late frames, no B pictures, one copy at most.

## Benchmarks

| Tool | Measures |
|---|---|
| IGT GPU Tools | Correctness of KMS and drivers |
| dEQP, VK-GL-CTS | Conformance of OpenGL and Vulkan |
| Piglit | Regressions of OpenGL |
| `glmark2`, `vkmark` | Rough rendering speed |
| Phoronix Test Suite | Complete runs |
| EzBench | Comparison of commits |
| `v4l2-compliance`, `v4l2-ctl --stream-mmap` | Correctness and rate of cameras |

`glxgears` is not a benchmark: vblank limits it.

## Security

**Isolation.** On X11, each client can read the screen and the keyboard. On Wayland, access goes through portals with the consent of the user. An XTEST or
screen-capture tool that needs X11 will not see Wayland windows.

**Camera access.** A member of the group `video` can open the camera at any time, also from SSH or a service. Prefer the logind ACL, which follows the active
session. In a container, pass only the necessary node: `--device /dev/video0`, not `--privileged`.

**Camera LED.** On most webcams, the firmware controls the LED; do not take it for a proof. A physical cover is. To disable a camera:

```sh
echo 0 | sudo tee /sys/bus/usb/devices/3-6/authorized                 # until the next connection
echo 'install uvcvideo /bin/false' | sudo tee /etc/modprobe.d/no-webcam.conf
```

**Virtual cameras.** A virtual camera shows any picture as if it was live. A service that verifies identity must not trust the name of a device, and must
expect injected video. For the user of the machine: `/dev/v4l2loopback` must stay for root, and a producer can insert content in a call.

**Untrusted data.** An EDID, a USB descriptor and a video file come from outside. Decoders have a long list of vulnerabilities: update them, and run them in a
sandbox. A malicious USB device can claim to be a keyboard: `usbguard`.

**Privileged tools.** Do not run graphical programs as root. For KMS access without a desktop, use `seatd` or logind.

**Privacy of reports.** EDID, `lsusb -v`, `lshw` and `/dev/v4l/by-id` contain serial numbers. A frame has the picture of a person. Check before you publish.
