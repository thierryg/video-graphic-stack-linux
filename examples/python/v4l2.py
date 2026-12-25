#!/usr/bin/env python3
"""V4L2 from Python with only the standard library.

    v4l2.py list [--json]                    cameras, formats, sizes, rates
    v4l2.py feed /dev/video10 [-s 640x480] [-r 30] [-n 0]
                                             act as a camera on a v4l2loopback node
"""
import argparse
import errno
import fcntl
import glob
import json
import os
import struct
import sys
import time

CAPTURE, OUTPUT = 1, 2
CAP_CAPTURE, CAP_OUTPUT, CAP_DEVICE_CAPS = 0x1, 0x2, 0x80000000


def _ioc(direction, nr, size):
    return direction << 30 | size << 16 | ord("V") << 8 | nr


# (request, struct layout). calcsize() gives the size encoded in the request.
QUERYCAP = "=16s32s32sIII12x"
FMTDESC = "=III32sII12x"
FRMSIZE = "=III6I8x"
FRMIVAL = "=IIIII6I8x"
FORMAT = "=II12I152x"
VIDIOC_QUERYCAP = _ioc(2, 0, struct.calcsize(QUERYCAP))
VIDIOC_ENUM_FMT = _ioc(3, 2, struct.calcsize(FMTDESC))
VIDIOC_S_FMT = _ioc(3, 5, struct.calcsize(FORMAT))
VIDIOC_ENUM_FRAMESIZES = _ioc(3, 74, struct.calcsize(FRMSIZE))
VIDIOC_ENUM_FRAMEINTERVALS = _ioc(3, 75, struct.calcsize(FRMIVAL))


def cstr(b):
    return b.split(b"\0", 1)[0].decode("utf-8", "replace")


def fourcc(v):
    return struct.pack("<I", v).decode("ascii", "replace")


def call(fd, req, fmt, *values):
    buf = bytearray(struct.pack(fmt, *values))
    fcntl.ioctl(fd, req, buf)
    return struct.unpack(fmt, buf)


def enumerate_ioctl(fd, req, fmt, make):
    """Yield results until the driver answers EINVAL (end of list)."""
    index = 0
    while True:
        try:
            yield call(fd, req, fmt, *make(index))
        except OSError as e:
            if e.errno in (errno.EINVAL, errno.ENOTTY):
                return
            raise
        index += 1


def rates(fd, pixfmt, w, h):
    out = []
    for r in enumerate_ioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, FRMIVAL,
                             lambda i: (i, pixfmt, w, h, 0, *[0] * 6)):
        num, den = r[5], r[6]
        out.append(round(den / num, 3) if num else 0)
        if r[4] != 1:       # continuous or stepwise: one entry only
            break
    return out


def usb_identity(path):
    """idVendor:idProduct of the USB parent, or None."""
    d = os.path.realpath(f"/sys/class/video4linux/{os.path.basename(path)}/device")
    while d.startswith("/sys/devices/"):
        try:
            with open(d + "/idVendor") as v, open(d + "/idProduct") as p:
                return f"{v.read().strip()}:{p.read().strip()}"
        except OSError:
            d = os.path.dirname(d)
    return None


def describe(path):
    fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)
    try:
        driver, card, bus, version, caps, dcaps = call(fd, VIDIOC_QUERYCAP, QUERYCAP, b"", b"", b"", 0, 0, 0)
        caps = dcaps if caps & CAP_DEVICE_CAPS else caps
        info = {"node": path, "card": cstr(card), "driver": cstr(driver), "bus": cstr(bus),
                "usb": usb_identity(path), "capture": bool(caps & CAP_CAPTURE),
                "output": bool(caps & CAP_OUTPUT), "formats": []}
        if not caps & CAP_CAPTURE:
            return info
        for f in enumerate_ioctl(fd, VIDIOC_ENUM_FMT, FMTDESC, lambda i: (i, CAPTURE, 0, b"", 0, 0)):
            pixfmt, sizes = f[4], []
            for s in enumerate_ioctl(fd, VIDIOC_ENUM_FRAMESIZES, FRMSIZE, lambda i: (i, pixfmt, 0, *[0] * 6)):
                if s[2] == 1:
                    sizes.append({"size": f"{s[3]}x{s[4]}", "fps": rates(fd, pixfmt, s[3], s[4])})
                else:
                    sizes.append({"min": f"{s[3]}x{s[6]}", "max": f"{s[4]}x{s[7]}", "step": f"{s[5]}x{s[8]}"})
                    break
            info["formats"].append({"fourcc": fourcc(pixfmt), "description": cstr(f[3]), "sizes": sizes})
        return info
    finally:
        os.close(fd)


def cmd_list(args):
    devices = []
    for path in sorted(glob.glob("/dev/video[0-9]*"), key=lambda p: int(p[10:])):
        try:
            devices.append(describe(path))
        except OSError as e:
            print(f"{path}: {e.strerror}", file=sys.stderr)
    if args.json:
        print(json.dumps(devices, indent=2))
        return
    for d in devices:
        role = "/".join(r for r in ("capture", "output") if d[r]) or "other"
        print(f"{d['node']}  {d['card']}  ({d['driver']}, usb {d['usb'] or '-'}, {role})")
        for f in d["formats"]:
            print(f"  {f['fourcc']}  {f['description']}")
            for s in f["sizes"]:
                print("     ", f"{s['size']:<10} {s['fps']}" if "size" in s else s)


def cmd_feed(args):
    w, h = (int(v) for v in args.size.split("x"))
    if w % 2 or w <= 0 or h <= 0 or args.rate <= 0:
        sys.exit("the width must be even; size and rate must be positive")
    fd = os.open(args.device, os.O_RDWR)
    yuyv = struct.unpack("<I", b"YUYV")[0]
    # type, padding, width, height, pixelformat, field, stride, size, colorspace, ...
    r = call(fd, VIDIOC_S_FMT, FORMAT, OUTPUT, 0, w, h, yuyv, 1, w * 2, w * h * 2, 8, 0, 0, 0, 0, 0)
    if r[2:5] != (w, h, yuyv):
        sys.exit(f"the driver selected {r[2]}x{r[3]} {fourcc(r[4])}")
    # One gradient line, twice as long as needed: sliding a window animates it.
    ramp = bytes(b for x in range(w) for b in (16 + x * 219 // w, 90 if x % 2 else 160)) * 2
    due, n = time.monotonic(), 0
    try:
        while not args.count or n < args.count:
            off = (n * 8) % (w * 2) & ~3
            os.write(fd, ramp[off:off + w * 2] * h)
            n += 1
            due += 1 / args.rate
            time.sleep(max(0, due - time.monotonic()))
    except KeyboardInterrupt:
        pass
    finally:
        os.close(fd)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(required=True)
    p = sub.add_parser("list")
    p.add_argument("--json", action="store_true")
    p.set_defaults(func=cmd_list)
    p = sub.add_parser("feed")
    p.add_argument("device")
    p.add_argument("-s", "--size", default="640x480")
    p.add_argument("-r", "--rate", type=float, default=30)
    p.add_argument("-n", "--count", type=int, default=0)
    p.set_defaults(func=cmd_feed)
    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
