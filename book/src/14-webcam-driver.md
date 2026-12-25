# Writing a webcam driver {#webcam-driver}

This chapter follows a frame from the USB cable to `VIDIOC_DQBUF`, first in a small complete
driver (`usbcam_min`), then in the real one (`uvcvideo`).

## The device

Our camera is fictional: 320×240 YUYV at 30 fps, one *bulk* IN endpoint, a vendor protocol. It
exists as a program, `usbcam-gadget.c`, which uses **FunctionFS** to be the firmware. The kernel
module **`dummy_hcd`** connects a USB device controller to a USB host controller in the same
machine. So the driver runs through the real USB core, without a cable.

| Element | Value |
|---|---|
| IDs | `1209:0001`, reserved for tests by pid.codes |
| Interface | Class 0xFF, one bulk IN endpoint |
| Request 1 | `STREAM`, wValue = 0 or 1 |
| Request 2 | `BRIGHTNESS`, wValue = 0 to 255 |
| Transfer | 8-byte header (magic, flags SOF and EOF, frame counter), then pixels; 16 KiB maximum |

<!-- include-code: c examples/kernel/usbcam_proto.h -->

## Objects

![Objects of `usbcam_min`](img/usbcam-objects.svg)

## From plug to unplug

![Life of the USB webcam driver](img/usbcam-flow.svg)

### Match and probe

The USB core reads the descriptors and compares them with `id_table`. `MODULE_DEVICE_TABLE`
exports the table to `modules.alias`, so that udev can load the module at hotplug. `probe()`
must check the endpoints itself: the device can lie.

`video_register_device()` comes last. From this moment, an application can open the node,
even before `probe()` returns.

### Start

`start_streaming()` allocates four URBs (*USB request blocks*), submits them, and only then
tells the camera to send. The host always has a buffer ready, so no data is lost. One URB
would leave a gap between its completion and its next submission.

### Assemble a frame

The completion handler runs in **atomic context**: no sleep, no mutex, `GFP_ATOMIC` only. It
shares the buffer list with `buf_queue()`, so a spinlock with disabled interrupts protects it.

| Situation | Action |
|---|---|
| Header not valid | Ignore the transfer |
| SOF while a frame is open | The end was lost: complete it as `ERROR` |
| SOF and no buffer in the list | User space is late: drop the frame, but increment `sequence` |
| More data than the frame size | Truncate: never write after the buffer |
| EOF with all the bytes | `DONE` |
| EOF with missing bytes | `ERROR` |

`sequence` counts the frames of the camera, not those delivered. An application detects losses
as gaps in this number.

### Stop

`usb_kill_urb()` waits until the completion handler has finished. After it, no code can touch
the current buffer, and the driver returns everything to videobuf2.

### Unplug

The user can remove the cable during `DQBUF`. Three rules:

1. URBs complete with `-ESHUTDOWN` or `-EPROTO`: do not resubmit them.
2. `disconnect()` calls `vb2_video_unregister_device()`: it stops the stream and wakes up the
   readers with `ENODEV`.
3. The structure is freed in the `release()` callback of `v4l2_device`, when the last file is
   closed. A `kfree()` in `disconnect()` is a use-after-free.

### Short packets

A bulk transfer ends when the buffer is full, or at a packet shorter than the maximum (512
bytes at high speed). The last transfer of a frame ends with such a packet. If its length
could be a multiple of 512, the device would have to send a zero-length packet.

## Test

```sh
lab/run.sh lab/tests/drivers.sh usb        # everything, in the virtual machine
```

<!-- include-code: text results/usbcam_min.txt -->

The unplug during a capture gives `VIDIOC_DQBUF: No such device`, the node disappears, and the
module can be removed. The driver was not tested with real hardware.

## The real driver: uvcvideo

`uvcvideo` (`drivers/media/usb/uvc/`) supports the **USB Video Class**. It matches on the
*class* of the interface (0x0E), not on product IDs. This description is based on Linux 7.3.

![Path of the data in `uvcvideo`](img/uvc-path.svg)

| File | Content |
|---|---|
| `uvc_driver.c` | Descriptors, probe, quirks table |
| `uvc_ctrl.c` | Mapping between UVC and V4L2 controls, extension units |
| `uvc_video.c` | Format negotiation, URBs, payload decoding, clock |
| `uvc_queue.c` | videobuf2 |
| `uvc_v4l2.c` | ioctls |
| `uvc_status.c` | Interrupt endpoint: buttons, control changes |
| `uvc_metadata.c` | Metadata node |

### Descriptors and topology

The *VideoControl* interface describes a graph: camera terminal → processing unit → extension
units → output terminal. The *VideoStreaming* interface lists the formats, the frame sizes and
the intervals. `lsusb -v` prints both. `uvc_probe()` calls, in this order:
`uvc_parse_control()`, `v4l2_device_register()`, `uvc_scan_device()`,
`uvc_ctrl_init_device()`, `uvc_register_chains()`, `media_device_register()`,
`uvc_status_init()`.

### Negotiation

`VIDIOC_S_FMT` becomes the **probe and commit** protocol. The host writes a proposal
(`SET_CUR` on `VS_PROBE_CONTROL`), and reads the answer of the camera (`GET_CUR`), which
contains `dwMaxVideoFrameSize` and `dwMaxPayloadTransferSize`. The host then writes
`VS_COMMIT_CONTROL`. For isochronous cameras, `STREAMON` selects the *alternate setting*
whose packet size is large enough. If the controller has not enough bandwidth, the result is
`ENOSPC`.

### Payload header

Each payload starts with a header of 2 to 12 bytes:

| Field | Meaning |
|---|---|
| `bHeaderLength` | Checked by the driver: at least 2, at most the packet size |
| FID bit | Toggles at each new frame |
| EOF bit | Last payload of the frame |
| ERR bit | The camera reports an error: the buffer is marked bad |
| PTS | Clock of the camera at the start of the capture |
| SCR | Clock of the camera and USB frame number, to convert PTS to host time |

The driver detects the end of a frame by the EOF bit **or** by a change of FID, because some
cameras forget the first and some packets get lost. It increments `sequence` even without a
free buffer, as our small driver does.

### Work queue

Five URBs of up to 32 packets are in flight. A copy of uncompressed 4K data in the completion
handler would block the CPU too long, so the driver moves the copies to an asynchronous
work queue, and resubmits the URB after them.

### Quirks and parameters

Many cameras do not follow the standard. A table associates their IDs with *quirks*.

```sh
modinfo uvcvideo | grep parm
echo 0xffff | sudo tee /sys/module/uvcvideo/parameters/trace      # verbose; then dmesg
echo 0 | sudo tee /sys/module/uvcvideo/parameters/trace
sudo modprobe -r uvcvideo && sudo modprobe uvcvideo quirks=0x80   # FIX_BANDWIDTH
sudo cat /sys/kernel/debug/usb/uvcvideo/*/stats                   # with debugfs
```

| Quirk | Value | Problem that it solves |
|---|---|---|
| `PROBE_MINMAX` | 0x02 | The camera fails on `GET_MIN` or `GET_MAX` |
| `STREAM_NO_FID` | 0x10 | The FID bit does not toggle |
| `FIX_BANDWIDTH` | 0x80 | The camera asks for too much bandwidth |
| `RESTRICT_FRAME_RATE` | 0x200 | Too many frame rates announced |
| `DISABLE_AUTOSUSPEND` | 0x8000 | The camera fails after a suspend |

### Metadata node

Since Linux 4.16 one webcam creates two nodes. The second one has only `V4L2_CAP_META_CAPTURE`
and returns payload headers. Do not take it for a second camera.

## Comparison

| Topic | `usbcam_min` | `uvcvideo` |
|---|---|---|
| Match | VID:PID | Class, plus a table of quirks |
| Endpoint | Bulk | Isochronous or bulk |
| Formats | One | From descriptors |
| Copy | In the completion | Work queue |
| End of frame | SOF and EOF flags | EOF, FID, size |
| Power | None | Autosuspend, resume with restored controls |
| Media controller | No | Yes |

## A CSI-2 sensor driver in short

A sensor driver is an I²C driver that registers a `v4l2_subdev`:

1. `probe()`: get clock, regulators and reset GPIO; read the chip ID; parse the endpoint with
   `v4l2_fwnode_endpoint_alloc_parse()`.
2. Controls: `EXPOSURE`, `ANALOGUE_GAIN`, `HBLANK`, `VBLANK`, `PIXEL_RATE`, `LINK_FREQ`. libcamera
   needs all of them.
3. Pad operations: `enum_mbus_code`, `enum_frame_size`, `get_fmt`, `set_fmt`, `get_selection`.
4. `enable_streams` and `disable_streams`: write the register tables.
5. Runtime power management: power on only during a stream.
6. `v4l2_async_register_subdev_sensor()`.

## Complete sources

<!-- include-code: c examples/kernel/usbcam_min.c -->
<!-- include-code: c examples/kernel/usbcam-gadget.c -->
<!-- include-code: bash examples/kernel/gadget-setup.sh -->
