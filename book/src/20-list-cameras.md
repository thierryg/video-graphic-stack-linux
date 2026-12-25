# List cameras {#list-cameras}

Questions to answer: which cameras exist, on which bus, with which formats, sizes and rates, and
who uses them?

| Question | Fast answer |
|---|---|
| Which nodes, for which device? | `v4l2-ctl --list-devices` |
| Capture, metadata or output? | `v4l2-ctl -d /dev/video0 --info`, section *Device Caps* |
| Formats, resolutions, rates? | `v4l2-ctl -d /dev/video0 --list-formats-ext` |
| USB IDs, speed, port? | `lsusb`, `lsusb -t` |
| Descriptors of the formats? | `lsusb -v -d 046d:082d` |
| Stable name? | `ls -l /dev/v4l/by-id /dev/v4l/by-path` |
| Controls? | `v4l2-ctl -d /dev/video0 -L` |
| Used by whom? | `sudo fuser -v /dev/video*` |
| Complete sensor pipeline? | `media-ctl -p -d /dev/media0`, `cam -l` |

## From the USB port to the node

![One webcam in sysfs](img/usb-tree.svg)

A webcam has several interfaces and often **two** `/dev/videoN` nodes: images and metadata.
Numbers depend on the order of detection. Scripts must use `/dev/v4l/by-id/` (model and serial
number) or `/dev/v4l/by-path/` (physical port).

```sh
# is there a video class device on USB? (class 0e = video)
grep -l 0e /sys/bus/usb/devices/*/bInterfaceClass | cut -d/ -f6
lsusb -t | grep -B2 'Class=Video'

# from node to USB device
udevadm info -q property -n /dev/video0 | grep -E 'ID_(VENDOR|MODEL|USB_DRIVER|PATH|V4L)'
cat /sys/class/video4linux/video0/name
readlink -f /sys/class/video4linux/video0/device     # interface; its parent is the USB device
```

| File of the USB device in sysfs | Content |
|---|---|
| `idVendor`, `idProduct` | IDs |
| `speed` | 480, 5000, 10000 Mbit/s. A USB 3 camera at 480 has a bad cable or port |
| `bMaxPower` | Current that it asks for |
| `power/control`, `power/runtime_status` | Autosuspend |
| `authorized` | Write 0 to disable the device |

## Real output

On the test laptop, `examples/shell/camera-inventory.sh` printed for the integrated webcam:

```text
=== /dev/video1: Integrated_Webcam_FHD: Integrat
usb:     0c45:6d22 port 3-6, 480 Mbit/s, max power 500mA
driver:  uvcvideo
cap:     Video Capture
format:  MJPG 1920x1080  30 fps
format:  MJPG 1280x720   30 fps
format:  YUYV 1920x1080  5 fps
format:  YUYV 1280x720   10 fps
format:  YUYV 640x480    30 fps
```

The table shows the USB 2.0 limit: 1080p at 30 fps exists only in MJPEG.

## Other tools

```sh
ffmpeg -hide_banner -sources v4l2
ffmpeg -hide_banner -f v4l2 -list_formats all -i /dev/video0
gst-device-monitor-1.0 Video/Source
wpctl status | sed -n '/^Video/,/^$/p'
cam -l && cam -c 1 -I
guvcview; qv4l2; cheese; snapshot              # graphical tools
sudo dmesg -w | grep -iE 'uvc|video'           # then connect the camera
udevadm monitor --udev --subsystem-match=video4linux --property
```

## Is the camera used now?

```sh
sudo fuser -v /dev/video*
sudo lsof /dev/video* 2>/dev/null
pw-top -b -n 2 | grep -i v4l2                  # clients through PipeWire
cat /sys/bus/usb/devices/3-6/power/runtime_status      # active or suspended
```

## Scripts and programs

<!-- include-code: bash examples/shell/camera-inventory.sh -->

The same list in five languages:

| Language | File |
|---|---|
| C | `examples/c/v4l2-enum.c` (Chapter 15) |
| C++23 | `examples/cpp/v4l2-list.cpp` |
| Go | `examples/go/cmd/v4l2list/main.go` |
| Rust | `examples/rust/src/bin/v4l2-list.rs` |
| Python 3 | `examples/python/v4l2.py` |
| Node.js | `examples/nodejs/cameras.mjs` |

<!-- include-code: python examples/python/v4l2.py -->
<!-- include-code: go examples/go/cmd/v4l2list/main.go -->
<!-- include-code: rust examples/rust/src/bin/v4l2-list.rs -->
<!-- include-code: javascript examples/nodejs/cameras.mjs -->
