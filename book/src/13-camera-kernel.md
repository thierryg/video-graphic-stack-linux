# Cameras and Video4Linux in the kernel {#camera-kernel}

## Camera hardware

**Sensor.** Each photosite measures one color behind a *Bayer* filter (RGGB, for example). The
raw data has 8 to 14 bits. The driver controls exposure time, analog gain, blanking and
binning, usually over I²C. Most sensors have a *rolling shutter*: lines are exposed one after
the other, so fast motion is skewed.

**ISP** (image signal processor). It converts raw data to a picture: black level, defect
correction, lens shading, demosaicing, white balance, color matrix, gamma, noise reduction,
sharpening, scaling, conversion to YUV. Three control loops use its statistics: auto exposure
(AE), auto white balance (AWB) and autofocus (AF).

| | USB webcam | Camera module (MIPI CSI-2) |
|---|---|---|
| ISP | In the camera | In the SoC, or in software on the GPU or CPU |
| Kernel driver | `uvcvideo`, one for all | Sensor + receiver + ISP drivers |
| Output | YUYV, NV12, MJPEG, H.264 | Raw Bayer |
| User space | Any V4L2 application | libcamera |
| Description | USB descriptors | Device tree or ACPI |

Many recent laptops have a CSI-2 camera (Intel IPU6, IPU7). For them `/dev/video0` to
`/dev/video31` can exist and give no usable picture: use libcamera and PipeWire.

### USB bandwidth

| Stream | Data rate | USB 2.0 (about 24 MB/s for isochronous) | USB 3 |
|---|---|---|---|
| 640×480 YUYV, 30 fps | 18.4 MB/s | Yes | Yes |
| 1280×720 YUYV, 30 fps | 55 MB/s | No: 10 fps | Yes |
| 1920×1080 YUYV, 30 fps | 124 MB/s | No: 5 fps | Yes |
| 1920×1080 MJPEG, 30 fps | About 5 to 15 MB/s | Yes | Yes |

One of the test webcams offers YUYV 1080p at only 5 fps, and MJPEG at 30 fps, for this reason.
Two webcams on one USB 2.0 controller often fail with `ENOSPC` at `STREAMON`: the isochronous
bandwidth is reserved, even for MJPEG. Put them on two controllers (`lsusb -t`).

## Structure of the subsystem

![Objects of a V4L2 driver](img/v4l2-objects.svg)

| Structure | Role |
|---|---|
| `v4l2_device` | Root object of a driver instance |
| `video_device` | A `/dev/videoN` node: capture, output, metadata, memory to memory |
| `v4l2_subdev` | A block without a data node: sensor, CSI-2 receiver, scaler; can have `/dev/v4l-subdevN` |
| `media_device` | The graph; `/dev/mediaN` |
| `v4l2_fh` | State of one open file: events, priority |
| `v4l2_ctrl_handler` | Controls: validation, storage, events |
| `vb2_queue` | videobuf2: allocation, mmap, dma-buf, state machine |
| `v4l2_async_notifier` | Waits for the sensors that probe later |

## The media controller

![Media graph of a CSI-2 camera with a hardware ISP](img/media-graph.svg)

*Entities* have *pads*, and *links* connect the pads. User space sets a format on each pad;
the two ends of a link must match, or `STREAMON` fails with `EPIPE`.

```sh
media-ctl -d /dev/media0 -p                          # text
media-ctl -d /dev/media0 --print-dot | dot -Tsvg > graph.svg
media-ctl -d /dev/media0 -V '"imx219 10-0010":0 [fmt:SRGGB10_1X10/1640x1232]'
media-ctl -d /dev/media0 -l '"csi2":4 -> "rp1-cfe-csi2_ch0":0 [1]'
```

The names in the last two commands are examples; copy the names from `-p`. Output of the
`vivid` test driver in the lab:

<!-- include-code: text results/media-ctl-vivid.txt 1-40 -->

## videobuf2

![States of a videobuf2 buffer](img/vb2-states.svg)

videobuf2 implements the buffer ioctls; the driver gives callbacks:

| Callback | When | Duty |
|---|---|---|
| `queue_setup` | `REQBUFS`, `CREATE_BUFS` | Number and size of the planes |
| `buf_prepare` | Each `QBUF` | Check the size |
| `buf_queue` | Stream active | Give the buffer to the hardware |
| `start_streaming` | `STREAMON`, with enough buffers | Start; on error, return all buffers as `QUEUED` |
| `stop_streaming` | `STREAMOFF`, close | Stop; return all buffers as `ERROR` |

| Memory operations | Memory | For |
|---|---|---|
| `vb2_vmalloc_memops` | Virtually contiguous | USB, virtual devices (CPU copies) |
| `vb2_dma_contig_memops` | Physically contiguous or IOMMU | Simple DMA engines |
| `vb2_dma_sg_memops` | Scatter-gather | DMA engines with a list |

A wrong return of buffers in an error path is the most frequent bug; `v4l2-compliance` and the
warnings of videobuf2 find it.

## A minimal driver: `vcam_min`

The module creates `/dev/videoN` with a moving pattern. A kernel thread plays the role of the
hardware. It passes all 57 tests of `v4l2-compliance -s`.

Two lessons from its development:

- `v4l2_device_register()` with a device that has no driver reads `dev->driver->name` and
  crashes. Set `v4l2_dev.name` before the call.
- A loop with a *relative* sleep of 33 ms gave 24.85 frames per second. An *absolute* deadline
  with `schedule_hrtimeout()` gave 30.00.

<!-- include-code: text results/vcam_min-compliance.txt -->
<!-- include-code: c examples/kernel/vcam_min.c -->

## Drivers in the kernel

| Driver | Hardware |
|---|---|
| `uvcvideo` | USB Video Class: almost all webcams, many HDMI capture sticks |
| `gspca_*` | USB cameras from before UVC |
| `ipu6`, `ipu7`, `ipu3-cio2` | Intel laptops |
| `rkisp1`, `rp1-cfe`, `bcm2835-unicam`, `sun6i-csi`, `qcom-camss`, `imx-media` | SoCs |
| `imx219`, `ov5640`, `imx477`-class sensor drivers | I²C sensors |
| `tc358743`, `adv7604`, `lt6911` family | HDMI to CSI-2 |
| `bttv`, `cx88`, `saa7134`, `em28xx` | Analog capture |
| `hantro`, `rkvdec`, `cedrus`, `venus` | Codecs (memory to memory) |
| `vivid`, `vimc`, `vicodec`, `visl`, `vim2m` | Tests without hardware |

`vivid` is the best friend of an application developer: many formats, controls, HDMI and TV
inputs, error injection.

```sh
sudo modprobe vivid n_devs=1 node_types=0x1      # one capture node
v4l2-ctl -d /dev/video0 --list-formats-ext
```
