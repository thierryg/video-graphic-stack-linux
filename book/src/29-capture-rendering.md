# From capture to rendering, in depth {#capture-rendering}

This chapter follows one frame from the light to the screen, and gives the details that the API chapters left out.

![Path of a frame from the scene to the monitor](img/camera-render.svg)

## The sensor

A photosite converts photons to electrons, then to a number. Three settings change the brightness, and each has a price:

| Setting | Price | Control |
|---|---|---|
| Exposure time | Motion blur; the frame rate limits it | `V4L2_CID_EXPOSURE` (lines), `EXPOSURE_ABSOLUTE` (100 µs) |
| Analog gain | Noise | `V4L2_CID_ANALOGUE_GAIN` |
| Aperture | Depth of field | Fixed on small cameras |

`frame period = (height + VBLANK) × (width + HBLANK) / pixel rate`. A sensor driver exposes these terms, so a program sets the frame rate with `VBLANK`. The longest exposure is a little less than one frame.

| Property | Consequence |
|---|---|
| Rolling shutter | Lines are exposed one after the other: moving objects lean, and flash or LED light makes bands |
| Global shutter | All the lines together: machine vision |
| 50 or 60 Hz light | Exposure must be a multiple of 10 ms or 8.33 ms: `V4L2_CID_POWER_LINE_FREQUENCY` |
| HDR sensor | Two or three exposures, merged; or staggered output |
| Binning, skipping | Lower resolution with better light, or with aliasing |

## The ISP: from raw data to a picture {#isp}

| Order | Stage | Purpose |
|--:|---|---|
| 1 | Black level | A sensor does not return 0 in the dark |
| 2 | Defect correction | Replace dead and hot pixels |
| 3 | Lens shading | Corners are darker and tinted |
| 4 | White balance | Gains for red and blue |
| 5 | Demosaicing | Two missing colors at each photosite |
| 6 | Noise reduction | Spatial, temporal |
| 7 | Color matrix | From the filters of the sensor to sRGB primaries |
| 8 | Tone curve, gamma | From linear light to codes |
| 9 | Sharpening | Edges |
| 10 | Scaling, conversion to YUV | Output |

The **3A** loop reads the statistics of the ISP and changes the sensor: *auto exposure*, *auto white balance*, *auto focus*. A change of exposure is visible two or three frames later. The algorithm must know this delay, or the
brightness oscillates. In a USB webcam, all this is in the firmware. With a CSI camera, it is in libcamera.

This program has the essential stages:

<!-- include-code: c examples/c/isp.c -->

![Camera output in YUYV, our ISP from the raw frame, and the raw frame itself (vivid)](img/isp.png)

On a synthetic scene with a color cast, the result has a PSNR of 51.4 dB against the original. The second picture is brighter than the first one, because the raw frames of `vivid` already have a gamma curve and the program
applies a second one. With a real sensor, raw data is linear.

`rawpy`, `dcraw`, `darktable` and the *software ISP* of libcamera are complete implementations.

## Other sources of video

### HDMI capture

| Hardware | Driver | Note |
|---|---|---|
| USB "HDMI grabber" | `uvcvideo` | Appears as a webcam; often MJPEG only at 1080p |
| PCIe card | `cobalt`, `hws`, vendor modules | High rates |
| HDMI to CSI-2 bridge | `tc358743`, `adv7604` | On SoC boards |

A receiver plays the role of a monitor. It must publish an EDID, then follow the signal:

```sh
v4l2-ctl -d /dev/v4l-subdev2 --set-edid=type=hdmi            # what the source will see
v4l2-ctl -d /dev/v4l-subdev2 --query-dv-timings              # what it sends
v4l2-ctl -d /dev/v4l-subdev2 --set-dv-bt-timings query       # accept it
```

Listen to `V4L2_EVENT_SOURCE_CHANGE`: after a change of resolution, stop, read the timings and allocate again. HDCP content cannot be captured.

### Screen capture

| Method | Where | Copy |
|---|---|---|
| Portal ScreenCast and PipeWire | Wayland, all desktops | dma-buf |
| `ext-image-copy-capture-v1` | Compositors that support it | dma-buf or memory |
| XShm `GetImage`, XComposite with DRI3 | X11 | Memory; GPU buffer |
| KMS framebuffer export (`kmsgrab`) | Any, needs privileges | dma-buf |
| Writeback connector | Hardware that has it | dma-buf |

```sh
sudo ffmpeg -device /dev/dri/card0 -f kmsgrab -i - -vf hwmap=derive_device=vaapi,scale_vaapi=format=nv12 -c:v h264_vaapi out.mp4
ffmpeg -f x11grab -framerate 30 -video_size 1920x1080 -i :0.0 -c:v libx264 -preset ultrafast out.mkv
```

### Analog video, TV and network

`bttv`, `cx88` and `em28xx` capture PAL, NTSC and SECAM: select the standard with `VIDIOC_S_STD`, and expect interlaced fields. Digital TV is another API, DVB (`/dev/dvb`): it gives a transport stream, not pictures. IP cameras send
RTP with their own clock: the receiver estimates the drift.

## Time

| Clock | Use |
|---|---|
| `CLOCK_MONOTONIC` | V4L2 and DRM timestamps; the common reference |
| `CLOCK_REALTIME` | Never for intervals: NTP can move it |
| Clock of the audio card | Master for playback with sound |
| Clock of the camera | Its 30 fps are not your 30 fps: up to 100 ppm of difference |

The V4L2 timestamp is taken at the end of the frame, or at the start of exposure: read `V4L2_BUF_FLAG_TSTAMP_SRC_MASK`. The camera and the monitor drift: at 30.00 and 29.99 fps, one frame is repeated every 100 seconds. This is normal. Do not accumulate
frames to avoid it.

**Several cameras**: for a common instant, use a hardware trigger, or sensors with a master and a slave mode. Software can only select the frames with the nearest timestamps.

**Audio and video**: viewers notice sound that is early by 45 ms or late by 125 ms (ITU-R BT.1359). Delay the faster one; correct the drift by resampling the audio.

## Render at the right time

A loop without a plan either tears or has too much delay. The good order is:

1. Wait for the *frame callback* (Wayland), the flip event (KMS) or `requestAnimationFrame()` (web).
2. **Then** take the newest camera frame. Release the others.
3. Draw only what changed, and commit with the damage and the fence.
4. Read the real presentation time (`wp_presentation`, `VK_KHR_present_wait`, Present events), and adjust.

| Policy | Delay | Smoothness | Use |
|---|---|---|---|
| Show at once, drop late frames | Minimum | Irregular | Calls, control of machines |
| Queue of one to three frames | 33–100 ms | Regular | Local video |
| Schedule by timestamp | Fixed | Best | Playback |
| VRR | Minimum | Regular | One full-screen application |

A 24 fps film on a 60 Hz screen needs the 3:2 cadence: frames stay for 3 and 2 refresh cycles, which makes *judder*. Use 48, 72 or 120 Hz.

## Process a frame

| Operation | CPU | GPU | Fixed hardware |
|---|---|---|---|
| YUV and RGB conversion | libyuv, swscale | Shader, external sampler | Display plane, ISP, `v4l2convert` |
| Scaling | swscale, zimg | Linear or Lanczos shader | Plane scaler, VPP |
| Deinterlacing | `bwdif` | `deinterlace_vaapi`, `bwdif_cuda` | Decoder |
| Noise reduction | `hqdn3d`, `nlmeans` | `nlmeans_opencl` | ISP |
| Tone mapping HDR to SDR | zimg, `tonemap` | libplacebo | Color pipeline of the plane |
| Detection, segmentation | ONNX Runtime | CUDA, Vulkan | NPU |

**HDR to SDR**: decode PQ to linear light, compress the luminance (BT.2390 curve, Reinhard, Hable), convert BT.2020 to BT.709 with gamut mapping, and encode with sRGB. If you skip a step, the picture is gray and pale: this is the classic sign of HDR
video in an SDR player.

**Order**: denoise before you sharpen; scale in linear light; convert only once; put text on the picture last.

## Common faults

| Symptom | Cause |
|---|---|
| Green or pink picture | Zero chroma, or wrong plane offset |
| Diagonal lines | Wrong stride |
| Blue faces | R and B, or U and V, are exchanged |
| Pale or too much contrast | Limited and full range are confused |
| Slightly wrong greens and reds | BT.601 matrix for BT.709 video |
| Colored fringes on edges | Chroma position |
| Comb on moving edges | Interlaced video without deinterlacing |
| Old frames appear again | The buffer returned to the camera before the GPU finished |
| Delay that grows | A queue without a limit |
| Bands that move | Exposure is not a multiple of the mains period |

## End-to-end recipes

```sh
# lowest delay on the screen, from a webcam
gst-launch-1.0 v4l2src ! image/jpeg,width=1280,height=720,framerate=30/1 ! jpegdec ! videoconvert ! \
  queue max-size-buffers=1 leaky=downstream ! waylandsink sync=false
ffplay -f v4l2 -input_format mjpeg -video_size 1280x720 -fflags nobuffer -flags low_delay -framedrop /dev/video0
# measure: timestamps of each frame
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100 --verbose | head -20
```
