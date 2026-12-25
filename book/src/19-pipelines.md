# Virtual cameras: pipelines and browsers {#pipelines}

![Producers and consumers around v4l2loopback](img/lb-pipelines.svg)

The script `examples/shell/vcam-pipelines.sh` contains each pipeline in an FFmpeg and a GStreamer
version. With `-n`, it prints the command. The lab ran 38 of them: 19 with FFmpeg and 19 with
GStreamer, and a reader checked the frames.

```sh
sudo examples/shell/vcam.sh up                       # load the module, create /dev/video10
examples/shell/vcam-pipelines.sh ffmpeg mirror       # run
examples/shell/vcam-pipelines.sh -n gst pip          # print only
SRC=/dev/video2 W=1920 H=1080 examples/shell/vcam-pipelines.sh gst mjpeg
```

## Rules for all the pipelines

1. Finish with a format that browsers accept: `-pix_fmt yuv420p`, or `video/x-raw,format=I420`.
2. Give the size and the rate of the camera explicitly.
3. For a high resolution, take MJPEG from the camera. YUYV is limited by USB 2.0.
4. The physical webcam has one user: close other programs. The application then uses the *virtual* one.
5. A live pipeline must drop late frames, not accumulate them.

## Webcam to V4L2

### Uncompressed

```sh
ffmpeg -f v4l2 -input_format yuyv422 -video_size 640x480 -framerate 30 -i /dev/video0 \
       -pix_fmt yuv420p -f v4l2 /dev/video10

gst-launch-1.0 v4l2src device=/dev/video0 ! \
    video/x-raw,format=YUY2,width=640,height=480,framerate=30/1 ! \
    videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false
```

### Motion-JPEG

```sh
ffmpeg -f v4l2 -input_format mjpeg -video_size 1280x720 -framerate 30 -i /dev/video0 \
       -pix_fmt yuv420p -f v4l2 /dev/video10

# no decoding at all: the browser decodes
ffmpeg -f v4l2 -input_format mjpeg -video_size 1280x720 -framerate 30 -i /dev/video0 \
       -c:v copy -f v4l2 /dev/video10

gst-launch-1.0 v4l2src device=/dev/video0 ! image/jpeg,width=1280,height=720,framerate=30/1 ! \
    jpegdec ! videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false
```

The `copy` variant is not one of the 38 tested pipelines.

### H.264 camera

```sh
ffmpeg -f v4l2 -input_format h264 -video_size 1280x720 -i /dev/video0 -pix_fmt yuv420p -f v4l2 /dev/video10

gst-launch-1.0 v4l2src device=/dev/video0 ! video/x-h264,width=1280,height=720,framerate=30/1 ! \
    h264parse ! avdec_h264 ! videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false
```

## Effects

### Mirror and text

```sh
ffmpeg -f v4l2 -video_size 1280x720 -i /dev/video0 \
  -vf "hflip,drawtext=text='%{localtime\:%X}':x=20:y=20:fontsize=36:fontcolor=white:box=1:boxcolor=black@0.5" \
  -pix_fmt yuv420p -f v4l2 /dev/video10

gst-launch-1.0 v4l2src device=/dev/video0 ! video/x-raw,width=1280,height=720 ! videoconvert ! \
  videoflip video-direction=horiz ! clockoverlay halignment=left valignment=top font-desc="Sans 24" ! \
  videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false
```

### Green screen

```sh
ffmpeg -f v4l2 -framerate 30 -video_size 1280x720 -i /dev/video0 -loop 1 -framerate 30 -i background.png \
  -filter_complex "[0:v]chromakey=0x00ff00:0.15:0.08[fg];[1:v]scale=1280:720[bg];[bg][fg]overlay=shortest=1" \
  -pix_fmt yuv420p -f v4l2 /dev/video10

gst-launch-1.0 compositor name=c background=black ! video/x-raw,width=1280,height=720,framerate=30/1 ! \
    videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false \
  filesrc location=background.png ! decodebin ! videoconvert ! videoscale ! \
    video/x-raw,width=1280,height=720 ! imagefreeze is-live=true ! c.sink_0 \
  v4l2src device=/dev/video0 ! video/x-raw,width=1280,height=720,framerate=30/1 ! \
    videoconvert ! alpha method=green ! c.sink_1
```

In FFmpeg, `chromakey` works in YUV: the first number is the tolerance, the second is the softness of the
edge. A background without a green screen needs a segmentation model: OBS with a plug-in, or a
Python program with an ONNX or MediaPipe model between the two devices.

## Composition

### Screen with the webcam in a corner

```sh
ffmpeg -thread_queue_size 64 -f x11grab -framerate 30 -i "$DISPLAY" \
       -thread_queue_size 64 -f v4l2 -framerate 30 -video_size 1280x720 -i /dev/video0 \
       -filter_complex "[0:v]scale=1280:720[a];[1:v]scale=320:-2[b];[a][b]overlay=W-w-20:H-h-20" \
       -pix_fmt yuv420p -f v4l2 /dev/video10
```

On Wayland `x11grab` sees only Xwayland windows. Use OBS, or the portal: `pipewiresrc` with the node given
by the ScreenCast portal, or `wf-recorder -o DP-1 -c rawvideo -m v4l2 -f /dev/video10 -x yuv420p` on wlroots
compositors.

### Two cameras side by side

```sh
gst-launch-1.0 compositor name=c sink_1::xpos=640 ! video/x-raw,width=1280,height=480,framerate=30/1 ! \
    videoconvert ! video/x-raw,format=I420 ! v4l2sink device=/dev/video10 sync=false \
  v4l2src device=/dev/video0 ! video/x-raw,width=640,height=480 ! videoconvert ! queue ! c.sink_0 \
  v4l2src device=/dev/video2 ! video/x-raw,width=640,height=480 ! videoconvert ! queue ! c.sink_1
```

## Files, pictures and network

```sh
# endless file; -re keeps the native speed
ffmpeg -re -stream_loop -1 -i input.mp4 -an -vf scale=1280:720 -pix_fmt yuv420p -f v4l2 /dev/video10

# still picture at 30 fps
ffmpeg -re -loop 1 -framerate 30 -i slide.png -vf scale=1280:720 -pix_fmt yuv420p -f v4l2 /dev/video10

# RTSP network camera
ffmpeg -rtsp_transport tcp -fflags nobuffer -flags low_delay -i rtsp://camera.local/stream \
       -an -vf scale=1280:720 -pix_fmt yuv420p -f v4l2 /dev/video10
gst-launch-1.0 rtspsrc location=rtsp://camera.local/stream latency=100 protocols=tcp ! rtph264depay ! \
    h264parse ! avdec_h264 ! videoconvert ! videoscale ! video/x-raw,format=I420,width=1280,height=720 ! \
    v4l2sink device=/dev/video10 sync=false

# RTP: machine A has the webcam, machine B has the virtual camera
A$ gst-launch-1.0 v4l2src ! video/x-raw,width=1280,height=720 ! videoconvert ! \
     x264enc tune=zerolatency speed-preset=veryfast key-int-max=30 ! rtph264pay config-interval=1 pt=96 ! \
     udpsink host=B port=5004
B$ gst-launch-1.0 udpsrc port=5004 caps="application/x-rtp,media=video,encoding-name=H264,payload=96" ! \
     rtpjitterbuffer latency=50 ! rtph264depay ! avdec_h264 ! videoconvert ! video/x-raw,format=I420 ! \
     v4l2sink device=/dev/video10 sync=false
```

RTP has no encryption: use it only in a trusted network, or inside a VPN.

## Fan-out and recording

```sh
# one webcam, two virtual cameras
gst-launch-1.0 v4l2src device=/dev/video0 ! video/x-raw,width=1280,height=720 ! videoconvert ! \
    video/x-raw,format=I420 ! tee name=t \
  t. ! queue leaky=downstream ! v4l2sink device=/dev/video10 sync=false \
  t. ! queue leaky=downstream ! v4l2sink device=/dev/video11 sync=false

# virtual camera and a recording
ffmpeg -f v4l2 -video_size 1280x720 -i /dev/video0 -filter_complex "split=2[a][b]" \
  -map "[a]" -pix_fmt yuv420p -f v4l2 /dev/video10 \
  -map "[b]" -c:v libx264 -preset veryfast -pix_fmt yuv420p out.mkv
```

Prefer Matroska to MP4 for a recording: a crash does not destroy the file.

## GPU

```sh
ffmpeg -hwaccel vaapi -i input.mp4 -vf scale=1280:720 -pix_fmt yuv420p -f v4l2 /dev/video10
gst-launch-1.0 v4l2src ! image/jpeg ! vajpegdec ! vapostproc ! video/x-raw,format=I420,width=1280,height=720 ! \
    v4l2sink device=/dev/video10 sync=false
```

These two commands need a VA-API driver and were not tested. v4l2loopback uses CPU memory, so the decoded frame
is always copied back from the GPU.

## GStreamer details

- **`identity drop-allocation=true`** before `v4l2sink` was a common workaround. With GStreamer 1.26 and
  v4l2loopback 0.15.3, the lab received all the frames with it and without it.
- **`io-mode=rw`** on `v4l2sink` delivered 0 of 20 frames in the lab. Keep the default or `mmap`.
- The error log "buffer was not queued" can appear; no frame was lost.
- `sync=false` does not wait for the clock. Remove it for files.

<!-- include-code: text results/gst-sink-modes.txt -->

## OBS Studio

"Start Virtual Camera" loads the module if necessary (with a privilege request) and writes to the first loopback
device that it finds. Recent versions can also create a PipeWire camera. If OBS does not show the button, install
`v4l2loopback-dkms`.

## Producers in code

| File | Method | Result in the lab |
|---|---|---|
| `examples/c/vcam-feed.c` | mmap | 30.00 fps |
| `examples/c/vcam-ondemand.c` | `write()`, client usage event | See Chapter 18 |
| `examples/c/vlc-to-vcam.c` | libVLC, `write()` | 25.00 fps (25 fps clip) |
| `examples/go/cmd/vcamfeed/main.go` | `write()` | 30.03 fps |
| `examples/rust/src/bin/vcam-feed.rs` | mmap | 30.05 fps |
| `examples/python/v4l2.py` | `write()` | 30.00 fps |
| `examples/nodejs/vcam-feed.mjs` | `write()` | 29.99 fps |
| `examples/python/vcam-filter.py` | FFmpeg, NumPy, FFmpeg | 40 of 40 frames |

<!-- include-code: c examples/c/vcam-feed.c -->
<!-- include-code: python examples/python/vcam-filter.py -->

## Browsers {#browsers}

![A page opens the virtual camera](img/browser-gum.svg)

### Conditions

| Condition | Why |
|---|---|
| Page on `https://` or `http://localhost` | `getUserMedia` needs a secure context |
| `exclusive_caps=1` and an active producer | The node must be a capture device only |
| Format I420, YUYV, NV12, MJPEG or RGB24 | List of Chromium |
| Permission of the site, and `video` group or logind ACL | Access |
| No other reader | One consumer at a time |

### Chrome and Chromium

The V4L2 backend is the default. `chrome://flags/#enable-webrtc-pipewire-camera` selects PipeWire;
`chrome://media-internals` shows the devices and their formats. Test: `chrome://settings/content/camera`.

### Firefox

`about:config`, preference `media.webrtc.camera.allow-pipewire`: `false` in the sources of Mozilla, but Fedora
enables it. With PipeWire, some v4l2loopback devices are not found (Mozilla bug 2007675, Red Hat bug 2412269).
If a virtual camera is missing in Firefox, set the preference to `false` and restart.

### Sandboxed browsers

A Snap or Flatpak browser needs a permission: `snap connect firefox:camera`, or for Flatpak
`flatpak override --user --device=all org.mozilla.firefox`, which opens *all* devices. A Snap can refuse a device
that has no udev tag; restart it after the creation of the virtual camera.

### Test page

Serve this page with `python3 -m http.server --bind 127.0.0.1 -d examples/web` and open
<http://localhost:8000/camera.html>.

<!-- include-code: html examples/web/camera.html -->

The next program does the test automatically: it starts Chrome without a window and reads the real size and rate of the
virtual camera. On the test host, Chrome read 1280×720 at 30 fps.

<!-- include-code: javascript examples/nodejs/browser-camera-test.mjs -->
