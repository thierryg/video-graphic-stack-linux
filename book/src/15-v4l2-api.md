# The V4L2 user API {#v4l2-api}

## Principles

All is done with `ioctl()` on `/dev/videoN`. Clear each structure with zeros before you use it.
Repeat an ioctl that fails with `EINTR`. The driver can *change* the values that you ask for:
read the result.

| Step | ioctl |
|---|---|
| Identify | `QUERYCAP`: read `device_caps`, not `capabilities` |
| Enumerate | `ENUM_FMT`, `ENUM_FRAMESIZES`, `ENUM_FRAMEINTERVALS` |
| Select the input | `ENUMINPUT`, `S_INPUT`; `S_DV_TIMINGS` for HDMI capture |
| Format | `G_FMT`, `TRY_FMT`, `S_FMT` |
| Frame rate | `S_PARM` |
| Controls | `QUERY_EXT_CTRL`, `QUERYMENU`, `G_EXT_CTRLS`, `S_EXT_CTRLS` |
| Crop, compose | `G_SELECTION`, `S_SELECTION` |
| Buffers | `REQBUFS`, `CREATE_BUFS`, `QUERYBUF`, `EXPBUF` |
| Stream | `QBUF`, `DQBUF`, `STREAMON`, `STREAMOFF` |
| Events | `SUBSCRIBE_EVENT`, `DQEVENT` |

`capabilities` describes the complete physical device; `device_caps` describes this node. A test
of the wrong field makes an application take the metadata node of a webcam for a camera.

## Input and output methods

| Method | Memory allocated by | Copies in user space |
|---|---|---|
| `read()`, `write()` | Driver | One per frame |
| `V4L2_MEMORY_MMAP` | Driver, mapped by the application | None |
| `V4L2_MEMORY_USERPTR` | Application | None; not recommended for new code |
| `V4L2_MEMORY_DMABUF` | Another device or a heap | None |

## The streaming loop

![Streaming with mapped buffers](img/v4l2-stream.svg)

- Ask for at least three or four buffers. With two, one late frame is one lost frame.
- `DQBUF` gives `sequence` (find lost frames), `timestamp` (normally `CLOCK_MONOTONIC`),
  `bytesused` (real size for MJPEG), and `flags` (`V4L2_BUF_FLAG_ERROR`: damaged frame).
- To change the format: `STREAMOFF`, unmap, `REQBUFS` with 0, then `S_FMT`.

<!-- include-code: c examples/c/v4l2-capture.c -->

## Zero copy to the GPU or to the display

```c
struct v4l2_exportbuffer e = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .index = i,
                               .flags = O_RDONLY | O_CLOEXEC };
ioctl(cam, VIDIOC_EXPBUF, &e);            /* e.fd is a dma-buf */
/* then: eglCreateImage(EGL_LINUX_DMA_BUF_EXT), vkAllocateMemory, or
 * drmPrimeFDToHandle + drmModeAddFB2 for a hardware plane */
```

A USB webcam uses vmalloc memory. The export works, but a GPU import can fail because the
memory is not physically contiguous or not coherent.

## Multi-planar API and codecs

Drivers whose planes are in separate memory areas use `V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE`. A
*memory-to-memory* device has two queues in one node: `OUTPUT` is the input of the codec, and
`CAPTURE` is its result. *Stateless* codecs also use the **Request API**: controls that belong
to one buffer.

## Controls

```sh
v4l2-ctl -d /dev/video0 -L                                  # list with menus
v4l2-ctl -d /dev/video0 -c auto_exposure=1 -c exposure_time_absolute=200
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100 --stream-to=/dev/null
v4l2-ctl -d /dev/video0 --set-fmt-video=width=1280,height=720,pixelformat=MJPG \
         --set-parm=30 --stream-mmap --stream-count=1 --stream-to=shot.jpg
```

A low frame rate in a dark room is normal: automatic exposure uses a longer exposure time.
Disable `exposure_dynamic_framerate` to keep the rate.

## Enumeration in C

<!-- include-code: c examples/c/v4l2-enum.c -->

## The same in C++23

<!-- include-code: cpp examples/cpp/v4l2.hpp -->
<!-- include-code: cpp examples/cpp/v4l2-luma.cpp -->
