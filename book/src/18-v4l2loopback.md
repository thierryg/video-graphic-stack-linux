# v4l2loopback: internals {#v4l2loopback}

v4l2loopback is a kernel module that creates **virtual video devices**. A program writes frames
to `/dev/video10`, and another program reads them from the same node as from a webcam. This
chapter explains how the module works, from its source code (version 0.15.3, 2025-11-24), and
shows the consequences by experiment. [Chapter 19](#pipelines) uses it.

It is out of tree: not in the Linux sources, but in a DKMS package of each distribution. The
kernel has similar drivers for tests only (`vivid` has a loop between its output and capture
nodes).

## The idea

| A real camera driver | v4l2loopback |
|---|---|
| Hardware produces frames | A process produces frames, with the V4L2 *output* API or `write()` |
| An interrupt completes a buffer | The `QBUF` of the producer completes it |
| Formats come from the hardware | The producer decides; the consumer must accept |
| videobuf2 manages buffers | Own implementation, one shared ring |
| Capture node | One node with two roles: `OUTPUT` and `CAPTURE` |

The module does **no** conversion, no scaling and no frame rate change. It does not look at the
pixels.

## Install

```sh
sudo apt install v4l2loopback-dkms v4l2loopback-utils        # Debian, Ubuntu
modinfo v4l2loopback | grep -E '^(version|parm|vermagic)'
```

DKMS compiles the module again for each new kernel. With Secure Boot, the module must be signed by
a key enrolled in the firmware (`mokutil --import /var/lib/dkms/mok.pub`, then reboot), or
`modprobe` fails with "Key was rejected by service".

The Ubuntu 22.04 package is version 0.12.7. It has no `v4l2loopback-ctl` verbs like `list`, no
client usage event, and different reader rules. Check the version before you apply this chapter.

## Two ways to create devices

**At load time**, module parameters. Arrays have one value for each device, separated by commas:

| Parameter | Default | Meaning |
|---|---|---|
| `devices` | 1, or deduced from `video_nr` | Number of devices, at most 8; 0 is possible |
| `video_nr` | -1 (automatic) | Number N of `/dev/videoN` |
| `card_label` | `Dummy video device (0x....)` | Name, 31 characters |
| `exclusive_caps` | 0 | Announce only one role at a time |
| `max_buffers` | 2 | Frames in the ring, at most 32 |
| `max_openers` | 10 | Open files for one device |
| `max_width`, `max_height` | 8192 | Limits |
| `debug` | 0 | 1: ioctls, 2: functions, 3: each frame |

```sh
sudo modprobe v4l2loopback video_nr=10,11 card_label="Virtual Camera,Preview" exclusive_caps=1,1
```

**At run time**, the control device `/dev/v4l2loopback` (a *misc* device). `v4l2loopback-ctl` uses it:

| ioctl | Number | Role |
|---|---|---|
| `V4L2LOOPBACK_CTL_VERSION` | `_IOR('~', 0, __u32)` | Version of the module |
| `V4L2LOOPBACK_CTL_ADD` | `_IOW('~', 1, struct v4l2_loopback_config)` | Create; returns the number |
| `V4L2LOOPBACK_CTL_REMOVE` | `'~'`, 2 | Remove; `EBUSY` if a file is open |
| `V4L2LOOPBACK_CTL_QUERY` | `'~'`, 3 | Read the configuration |

The old numbers `0x4C80` to `0x4C82` still work. A mutex serializes the operations, and an IDR (an
integer to pointer table) finds the device.

> **Warning.** In version 0.15.3, never ask for more than 32 buffers with this ioctl: the driver does not check the
> value and damages kernel memory. Use 0.15.4 or later, or the patch in ["A bug in 0.15.3"](#max-buffers-bug).

### v4l2loopback-ctl

| Command | Effect |
|---|---|
| `add [-n NAME] [-x 0\|1] [-b BUFFERS] [-o OPENERS] [-w W] [-h H] [/dev/videoN]` | Create |
| `delete /dev/videoN` | Remove |
| `list`, `query /dev/videoN` | Show |
| `set-fps DEV 30`, `get-fps DEV` | Nominal frame rate |
| `set-caps DEV YUYV:1280x720@30`, `get-caps DEV` | Fix a format before the producer starts |
| `set-caps DEV any` | Release it |
| `set-timeout-image -t 1000 DEV image.png` | Image for a missing producer |

Older documents show GStreamer caps (`video/x-raw,...`) for `set-caps`. The current version wants
the format `FOURCC:WxH@fps`.

<!-- include-code: text results/v4l2loopback-ctl.txt -->

## Replace v4l2loopback-ctl with your own code {#loopctl}

A product should not start an external command to create a camera. `loopctl` implements all the commands in **C, C++23, Go, Rust, Python and Node.js**,
with the same arguments and the same output. In the lab, the six programs ran the same scenario: 15 commands with three expected errors, a
timeout image checked on a stopped producer, and the removal. Their outputs are identical, and the devices agree with `v4l2loopback-ctl`.

| `v4l2loopback-ctl` | `loopctl` | Kernel interface |
|---|---|---|
| `--version` | `version` | ioctl `VERSION` |
| `list` | `list` | `/sys/devices/virtual/video4linux/` and ioctl `QUERY` |
| `add -n NAME -x 1 -b 4 /dev/video10` | `add /dev/video10 name=NAME exclusive_caps=1 max_buffers=4` | ioctl `ADD` |
| `delete /dev/video10` | `delete /dev/video10` | ioctl `REMOVE` |
| `query /dev/video10` | `query /dev/video10` | ioctl `QUERY` |
| `set-caps DEV YUYV:640x480@30` | The same | `VIDIOC_S_FMT`, control `keep_format`, sysfs `format` |
| `get-caps DEV` | The same | sysfs `format` |
| `set-fps DEV 30`, `get-fps DEV` | The same | sysfs `format`; `VIDIOC_G_PARM` |
| `set-timeout-image -t MS DEV image.png` | `timeout-image DEV MS frame.raw` | Control `timeout_image_io`, then `mmap` |

Three details that cost time:

- `REMOVE` is declared with a pointer type (`_IOW('~', 2, __u32)`), but takes the device number **by value**.
- `set-caps` must set `keep_format` before it closes the file, or `close()` frees the format.
- The timeout image needs two `open()` calls. The button `timeout_image_io` changes the role of the *next* file. This file then takes the
  timeout token with `S_FMT`, and maps a special offset after the normal buffers. `write()` does not work on it.

Our version takes a raw frame, where the original starts GStreamer to decode a picture. Create the frame with FFmpeg:

```sh
ffmpeg -i no-signal.png -vf scale=1280:720 -pix_fmt yuyv422 -f rawvideo -frames:v 1 frame.raw
loopctl set-caps /dev/video10 YUYV:1280x720@30
loopctl timeout-image /dev/video10 1000 frame.raw
```

<!-- include-code: text results/loopctl.txt -->
<!-- include-code: c examples/c/loopctl.c -->
<!-- include-code: cpp examples/cpp/loopctl.cpp -->
<!-- include-code: go examples/go/cmd/loopctl/main.go -->
<!-- include-code: rust examples/rust/src/bin/loopctl.rs -->
<!-- include-code: python examples/python/loopctl.py -->

Node.js has neither `ioctl()` nor `mmap()`. A native module of 100 lines adds them; the program itself is JavaScript.

<!-- include-code: c examples/nodejs/native/ioctl.c -->
<!-- include-code: javascript examples/nodejs/loopctl.mjs -->

## Data structures

![Structures of v4l2loopback](img/loopback-objects.svg)

`v4l2_loopback_device` is the device. `v4l2_loopback_opener` is one open file: each `open()`
allocates it. There is no "producer" or "consumer" type: an opener *becomes* one of them when it
takes a token.

## Tokens: who does what

A device has three format tokens and three stream tokens: `CAPTURE`, `OUTPUT` and `TIMEOUT`. They are
bits. An opener takes a token, and gives it back at the end.

| Token | Taken by | Given back by |
|---|---|---|
| Format token | `S_FMT`, `REQBUFS` | `REQBUFS(0)`, `close()` |
| Stream token | `STREAMON`, first `read()` or `write()` | `STREAMOFF`, `close()` |

Consequences:

1. **One producer and one consumer at a time.** A second consumer gets `EBUSY`. This rule exists
   since version 0.13. `max_openers` limits the *open files*, not the streams.
2. The first opener that takes a token fixes the format. After it, enumeration returns **one**
   format, one size and one rate; `S_FMT` returns this format whatever you ask for.
3. A crash of the producer gives its tokens back, because the kernel closes its files.

The lab confirms the first rule. The same file shows the other experiments of this chapter:

<!-- include-code: text results/loopback-internals.txt -->

To serve several applications, use PipeWire, or create several devices and duplicate the frames
(pipeline `fanout`).

## exclusive_caps: why browsers see the device or not

`QUERYCAP` returns the roles of the node:

| Mode | No producer | Producer active |
|---|---|---|
| `exclusive_caps=0` | `CAPTURE` and `OUTPUT` | `CAPTURE` and `OUTPUT` |
| `exclusive_caps=1` | `OUTPUT` only | `CAPTURE` only |

Chrome and other applications accept a node only if it has `CAPTURE` and **not** `OUTPUT`. In the
source, the condition for `OUTPUT` is: "the output *stream* token is free, and `keep_format` is off".

![Roles of the device over time](img/lb-caps.svg)

So with `exclusive_caps=1`:

- **Start the producer before the application**, or the camera is not in the list. Browsers
  refresh their list when udev reports a new device; a change of role creates no udev event.
- A second producer gets `EINVAL`, not `EBUSY`: the node has no `OUTPUT` role anymore.
- `v4l2-compliance` and GStreamer's `v4l2sink` can complain, because the role changes during the
  life of the node.

## The ring of buffers

`S_FMT` or `REQBUFS` allocates **one** `vmalloc` area for all the buffers. Each buffer has a size
rounded to a page. Two buffers of 1920×1080 YUYV need 8.3 MB.

| Variable | Meaning |
|---|---|
| `write_position` | Number of the next frame; never decreases |
| `read_position` | For each opener, the next frame that it wants |
| `outbufs_list` | Buffers in order of age, for the producer |
| `bufpos2index[]` | Position modulo ring size → buffer index |
| `used_buffer_count` | Real size of the ring: the first `REQBUFS` decides |

![Life of a frame with mapped buffers](img/lb-frame.svg)

### No flow control

- `DQBUF` of the **producer** never waits. It returns the oldest buffer, even if somebody reads it.
- `QBUF` of the **consumer** only sets a flag in the structure of the caller. It does not protect the
  buffer.
- If the consumer is late by more than the ring, `read_position` jumps to the newest frame. In the
  experiment, a consumer at 10 reads per second received the sequences 0, 3, 6, 9…

![Two buffers: the time to read a frame is about one period](img/loopback-ring.svg)

This is right for live video: a slow reader does not block the camera and gets recent frames. The
price is a possible **tear**: with two buffers, the producer starts to write again in a buffer
about one period after its publication. If the consumer encodes directly from the mapped buffer,
it can see two frames mixed. Solutions: copy at once, or create the device with `-b 4` or more.
The delay does not increase, because a reader that keeps up always takes the newest frame.

`REQBUFS` gives at most `max_buffers`: the experiment asked for 4 and got 2. An application that
needs 3 fails.

### mmap, read and write

| Path | Copies in the kernel |
|---|---|
| `mmap` producer, `mmap` consumer | 0: both map the same pages |
| `write()` producer | 1 (`copy_from_user`) |
| `read()` consumer | 1 (`copy_to_user`) |

`mmap()` inserts the pages of the `vmalloc` area one by one (`vm_insert_page`). There is no DMA, no
`USERPTR`, no `DMABUF` import and no `EXPBUF`: v4l2loopback cannot share GPU buffers. A frame from
the GPU must come back to the CPU.

`write()` accepts one *complete* frame per call. A shorter write is a short frame (`bytesused`); a
longer one is truncated.

## Frame rate and time

The rate (`S_PARM`, `set-fps`) is only **information** for the consumer. The real rate is that of the
producer. A mismatch has effects: GStreamer refuses caps with another framerate.
In our tests a device with the default 30 fps refused a pipeline at 25 fps, until
`v4l2loopback-ctl set-fps DEV 25`.

Timestamps: if the producer gives zero, the module uses the monotonic clock at `QBUF`. If the producer
gives a value, it is copied and marked `TIMESTAMP_COPY`. `sequence` is `write_position`: a consumer can
count its losses.

## The four controls

They are V4L2 controls: `v4l2-ctl -d /dev/video10 -c NAME=VALUE`.

| Control | Effect |
|---|---|
| `keep_format` | The format and the `CAPTURE` role stay without a producer |
| `sustain_framerate` | Repeat the last frame if the producer is slow |
| `timeout` | Milliseconds without a frame before the *timeout image*; 0 disables; maximum 100000 |
| `timeout_image_io` | Button: the next opener writes the timeout image |

### Two timers

`buffer_written()` stops and starts both timers at each frame.

**`sustain_timer`** expires after 1.5 frame periods, increases `reread_count`, and wakes up the
readers: they receive the previous frame again. In the experiment, a producer at 5 fps on a 30 fps
device gave 5.00 fps to the reader without the control, and 23.76 fps with it. The result is close to the
nominal rate, not equal: the timers count in *jiffies*, and the period of 1.5 frames comes back at each
new frame.

**`timeout_timer`** sets `timeout_happened`. The next `DQBUF` copies the timeout image over the current
buffer. In the experiment, the producer exited after 30 frames. Without a timeout, the reader waited
forever. With `timeout=200`, it received 5 more frames.

The default timeout image is zeros. In RGB it is black, but in YUYV **it is green**. Give your own:

```sh
v4l2loopback-ctl set-timeout-image -t 1000 /dev/video10 "no-signal.png"
```

### keep_format

Without it, the last `close()` frees the buffers and the format. With it, a browser continues to see
the camera after the producer exits, with the state `capture`. Clear it before you attach a producer with
another format.

## The client usage event

Version 0.13 added a private V4L2 event. The producer learns when a consumer starts and stops its stream.
It can then open the real webcam **only when it is needed**: the LED is off and the CPU idle the rest of the
time.

![On-demand producer](img/lb-ondemand.svg)

The event type is `V4L2_EVENT_PRIVATE_START + 0x08E00000 + 1`, and the payload is a 32-bit count, 0 or 1.
It is not in an installed header, and an earlier version used another number; test it on your version.

<!-- include-code: c examples/c/vcam-ondemand.c -->

In experiment 7, the producer slept until the reader came at 1.5 s, and stopped after its exit. The first
frame that the reader receives is the old one, written at the start; that is why the measured average rate is
low.

Alternatives without the private event: watch `/sys/devices/virtual/video4linux/videoN/state` (role
only), or look for other processes with `fuser /dev/video10`.

## sysfs

In `/sys/devices/virtual/video4linux/videoN/`:

| File | Access | Content |
|---|---|---|
| `format` | Read, write (`@30/1`: only the rate) | `YUYV:640x480@30`, empty if no format |
| `state` | Read | `capture` or `output` |
| `buffers` | Read | Buffers in use |
| `max_openers` | Read, write | Not below the current number of open files |

`state` is the right way for a script to wait for a producer:

```sh
until [ "$(cat /sys/devices/virtual/video4linux/video10/state)" = capture ]; do sleep 0.1; done
```

## A bug in 0.15.3: max_buffers without a limit {#max-buffers-bug}

| | |
|---|---|
| Affected | 0.15.3 (tested). The code of 0.13.2 and 0.14.0 has the same defect (read, not tested) |
| Not affected | 0.12.7 (Ubuntu 22.04), which has no `ADD` ioctl. In all versions, the module limits its *parameter* `max_buffers` to 32 |
| Fixed in | 0.15.4 (2026-06-24), commit `2d85b8bb7d`. This was the newest release in December 2026. We loaded it, and also the `main` branch: a request for 33 or 64 gives 32 |
| Who can trigger it | Any user who can open `/dev/v4l2loopback`. The udev rule of the project gives it to the group `video` |

**Cause.** The device structure contains an array of fixed size, `buffers[MAX_BUFFERS]`, with 32 elements. The
`ADD` ioctl copies `max_buffers` from user space to `buffer_count` without an upper limit. The next loop initializes
`buffer_count` elements, so it writes after the end of the array. `init_buffers()` does the same later.

**Effect.** These are the sizes in our kernel (6.12, x86-64) and the behavior of the two modules:

<!-- include-code: text results/lb-max-buffers.txt -->

With 64 entries, the writes go 3584 bytes after the end of the array: over the other fields of the structure (locks, timers) and then
over the unused end of its 8 KiB allocation. From 69 entries, they can reach the memory of another
object. Our test with 64 did not crash the kernel, but this is luck: a silent corruption can cause a failure much later. A local
user can possibly use it to get more privileges.

**Correction.** Install 0.15.4 or later. If you must keep 0.15.3, apply the upstream correction:

<!-- include-code: diff lab/patches/v4l2loopback-0.15.3-max-buffers.patch -->

```sh
sudo patch -p1 -d /usr/src/v4l2loopback-0.15.3 < lab/patches/v4l2loopback-0.15.3-max-buffers.patch
sudo dkms remove v4l2loopback/0.15.3 --all && sudo dkms install v4l2loopback/0.15.3
sudo modprobe -r v4l2loopback && sudo modprobe v4l2loopback      # close the applications before
```

Test it with `lab/run.sh lab/tests/lb-max-buffers.sh`: the script builds both modules and loads them in the virtual machine. Do not run the
test with the original module on a machine that you use.

**Without an update**, give the control device to root only, for example with a rule in `/etc/udev/rules.d/61-v4l2loopback.rules`:

```text
KERNEL=="v4l2loopback", GROUP="root", MODE="0600"
```

The bug is already known and corrected, so it is not necessary to report it. For a new one, the file `SECURITY.md` of the project asks for a
*confidential* issue on its GitLab server.

## An old bug: the camera that stays invisible {#stuck-camera}

With version 0.12.x and `exclusive_caps=1`, a producer that only calls `write()` leaves the device stuck. After it stops, the node
has neither `Video Capture` nor `Video Output`, and `S_FMT` returns `EINVAL` to the next producer. We had this case on the Ubuntu 22.04 host.

The source explains it. `write()` clears `ready_for_output`, but `close()` sets it again only if the file is marked as a writer, and only
`STREAMON` puts this mark. The repair needs neither root nor a reload of the module: call `STREAMON` on the OUTPUT queue, ignore the error, and close.

```sh
python3 -c 'import fcntl, os, struct
fd = os.open("/dev/video0", os.O_RDWR)
try: fcntl.ioctl(fd, 0x40045612, struct.pack("i", 2))    # VIDIOC_STREAMON, OUTPUT
except OSError: pass'
```

## Formats

The module knows more than 50 FourCC codes: packed and planar YUV, RGB, Bayer, and compressed formats such as MJPEG,
H.264 and VP8. For compressed formats, `sizeimage` is only a maximum. A consumer must accept the format, and
browsers accept few:

| Format | Chrome | Comment |
|---|---|---|
| `YU12` (I420) | Yes | Best choice for size and compatibility |
| `YUYV` | Yes | Accepted by almost all applications |
| `NV12` | Yes | |
| `MJPG` | Yes | Small; the producer can forward the camera data without decoding |
| `RGB3` | Yes | Large |
| H.264 | No | Special applications only |

## Locks

| Lock | Protects | Context |
|---|---|---|
| `v4l2loopback_ctl_mutex` | Creation, removal | Process |
| `image_mutex` | Allocation, tokens, `mmap` | Process |
| `lock` (spinlock, softirq disabled) | Positions, timers | Process and timer |
| `list_lock` (spinlock, softirq disabled) | `outbufs_list` | Process |
| `read_event` | Sleeping readers | Wait queue |

## Permanent configuration

```text
# /etc/modules-load.d/v4l2loopback.conf
v4l2loopback

# /etc/modprobe.d/v4l2loopback.conf
options v4l2loopback video_nr=10 card_label="Virtual Camera" exclusive_caps=1 max_buffers=4
```

If the module is in the initramfs, run `update-initramfs -u` after a change. Choose a high number
(`video_nr=10`) so that the virtual camera does not take `/dev/video0` before the webcam. The script
`examples/shell/vcam.sh persist` writes these files.

Loopback devices have no serial number, hence no useful link in `/dev/v4l/by-id`. The upstream file
`60-persistent-v4l2loopback.rules` creates links from the name.

## Uses

| Use | How |
|---|---|
| Effects, background, overlay in a video call | Webcam → FFmpeg, GStreamer, OBS → loopback |
| Network camera as a webcam | RTSP → loopback |
| Phone or DSLR as a webcam | `scrcpy --v4l2-sink=/dev/video10`, `gphoto2 --stdout --capture-movie` → FFmpeg |
| Slides or a video in a call | File or window → loopback |
| MIPI camera in V4L2-only applications | `libcamerasrc` → loopback |
| One camera, several applications | `fanout` pipeline, or PipeWire |
| Automatic tests of a video application | Known pattern → loopback → application |
| Computer vision | Detector output with boxes → loopback |
| Privacy | A still image or a blur in place of the camera |

## Diagnosis

| Symptom | Cause | Action |
|---|---|---|
| Not in the browser list | No producer, or `exclusive_caps=0` | Start the producer first; check `v4l2-ctl --info` |
| `VIDIOC_S_FMT: Device or resource busy` | A second consumer | `fuser -v /dev/video10` |
| `VIDIOC_S_FMT: Invalid argument` in a producer | A producer is already active, with `exclusive_caps=1` | Stop it |
| Format not the one requested | Format fixed by another opener or `keep_format` | `v4l2loopback-ctl get-caps`; `-c keep_format=0` |
| GStreamer `not-negotiated` | Different framerate or format | `set-fps`; explicit caps |
| Green picture | Timeout image in YUV, or a wrong format | Set an image; compare FourCC codes |
| Torn picture | Two buffers and a slow reader | `max_buffers=4` |
| Reader is blocked | Producer gone | Control `timeout` |
| `modprobe -r` fails: in use | An open file | `fuser`, close the browser tab |
| Module missing after a kernel update | DKMS build failed | `dkms status`, install the headers |

```sh
echo 3 | sudo tee /sys/module/v4l2loopback/parameters/debug    # each frame, in dmesg
```

## Alternatives

| Alternative | Advantage | Limit |
|---|---|---|
| PipeWire virtual source | No kernel module, several readers, sandbox | Only applications with PipeWire camera support |
| `vivid` | In the kernel tree | Test patterns; for development |
| USB gadget UVC (`usb_f_uvc`) | The computer *is* a webcam for another computer | Needs a USB device controller |
| Akvirtualcamera (`akvcam`) | Separate output and capture nodes, conversion | Another out-of-tree module |
| Your own driver | Complete control | [`vcam_min`](#camera-kernel) is a start |
