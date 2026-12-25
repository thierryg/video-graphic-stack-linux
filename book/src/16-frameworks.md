# libcamera, PipeWire, GStreamer and FFmpeg {#frameworks}

| Need | Choose |
|---|---|
| Raw sensor with an ISP | libcamera |
| Several applications on one camera, sandbox, screen capture | PipeWire |
| Pipeline in a product, dynamic changes, hardware elements | GStreamer |
| Command-line conversion, codec library | FFmpeg |
| A complete player in an application | [libVLC](#libvlc) or libmpv |
| One frame, nothing else | V4L2 directly |

## libcamera

libcamera is "Mesa for cameras": a common API and one *pipeline handler* for each platform. It
configures the media graph, and runs the control loops in *IPA* modules (closed modules run in
an isolated process). Its *software ISP* supports machines without a usable hardware ISP.

```sh
cam -l                                  # list
cam -c 1 -I                             # formats and sizes
cam -c 1 -C10 -s width=1280,height=720 --file=frame-#.bin
qcam                                    # graphical viewer
gst-launch-1.0 libcamerasrc ! video/x-raw,width=1280,height=720 ! videoconvert ! autovideosink
libcamerify ffplay /dev/video0          # V4L2 compatibility layer
```

## PipeWire

PipeWire is a graph of audio and video nodes. The daemon passes buffers (memfd or dma-buf)
between processes; the session manager **WirePlumber** decides the links and the permissions.

![Cameras and screens in the PipeWire graph](img/pipewire-graph.svg)

A V4L2 driver normally accepts one streaming application. PipeWire opens the device once and
distributes the frames. It also resolves the choice between V4L2 and libcamera nodes for the
same camera.

```sh
wpctl status                            # video devices and sources
pw-cli ls Node | grep -B3 -A8 Video/Source
pw-dump | jq '.[] | select(.info.props."media.class"=="Video/Source") | .info.props'
gst-launch-1.0 pipewiresrc ! videoconvert ! autovideosink
pw-top                                  # rate and errors of each node
```

## GStreamer

A pipeline connects *elements* through *pads*. **Caps** describe the formats, and negotiation
chooses one that both ends accept.

```sh
gst-device-monitor-1.0 Video/Source                         # cameras and their caps
gst-launch-1.0 v4l2src device=/dev/video0 ! image/jpeg,width=1280,height=720,framerate=30/1 ! \
    jpegdec ! videoconvert ! autovideosink
gst-inspect-1.0 v4l2sink
GST_DEBUG=2,v4l2*:5 gst-launch-1.0 ...                      # logs
GST_DEBUG_DUMP_DOT_DIR=/tmp gst-launch-1.0 ...              # graph of the pipeline
```

- `queue` starts a new thread. Put one after each `tee` branch, or the pipeline can stop.
- `queue leaky=downstream max-size-buffers=1` keeps the latency low: old frames are dropped.
- `videoconvert` and `videoscale` do nothing if the formats already match.

## FFmpeg

```sh
ffmpeg -f v4l2 -list_formats all -i /dev/video0
ffplay -f v4l2 -input_format mjpeg -video_size 1280x720 -framerate 30 /dev/video0
ffmpeg -f v4l2 -input_format mjpeg -video_size 1920x1080 -i /dev/video0 \
       -c:v libx264 -preset veryfast -tune zerolatency out.mkv
ffmpeg -f x11grab -framerate 30 -i :0.0 screen.mkv           # X11
sudo ffmpeg -device /dev/dri/card0 -f kmsgrab -i - -vf 'hwmap=derive_device=vaapi,scale_vaapi=format=nv12' \
       -c:v h264_vaapi screen.mp4                            # any session, needs privileges
```

| Option | Effect |
|---|---|
| `-re` | Read a file at its native rate; necessary to feed a virtual camera |
| `-fflags nobuffer -flags low_delay` | Lower latency |
| `-input_format mjpeg` | Compressed mode of the camera; without it, FFmpeg can choose YUYV at 5 fps |
