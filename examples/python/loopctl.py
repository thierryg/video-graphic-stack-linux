#!/usr/bin/env python3
"""v4l2loopback-ctl in Python, with the standard library only.

    loopctl.py version | list
    loopctl.py add [/dev/videoN] [name=TEXT] [exclusive_caps=0|1] [max_buffers=N]
                   [max_openers=N] [max_width=N] [max_height=N]
    loopctl.py delete DEV | query DEV
    loopctl.py get-caps DEV | set-caps DEV YUYV:1280x720[@30[/1]] | set-caps DEV any
    loopctl.py get-fps DEV | set-fps DEV 30[/1]
    loopctl.py timeout-image DEV MILLISECONDS FRAME.raw
"""
import fcntl
import mmap
import os
import re
import struct
import sys
from contextlib import contextmanager
from pathlib import Path

CONFIG = struct.Struct("ii32s4I4i")       # struct v4l2_loopback_config, 72 bytes
FIELDS = ("output_nr", "unused", "label", "min_width", "max_width", "min_height", "max_height",
          "max_buffers", "max_openers", "debug", "announce_all_caps")
SYSFS = Path("/sys/devices/virtual/video4linux")
OUT, CAPTURE = 2, 1
KEEP_FORMAT = 0x0098F900
TIMEOUT, TIMEOUT_IMAGE_IO = KEEP_FORMAT + 2, KEEP_FORMAT + 3


def ioc(direction, typ, nr, size):
    """1 = write (user to kernel), 2 = read, 3 = both."""
    return direction << 30 | size << 16 | ord(typ) << 8 | nr


ADD, REMOVE = ioc(1, "~", 1, CONFIG.size), ioc(1, "~", 2, 4)
QUERY, VERSION = ioc(3, "~", 3, CONFIG.size), ioc(2, "~", 0, 4)
G_FMT, S_FMT, G_PARM = ioc(3, "V", 4, 208), ioc(3, "V", 5, 208), ioc(3, "V", 21, 204)
REQBUFS, QUERYBUF, S_CTRL = ioc(3, "V", 8, 20), ioc(3, "V", 9, 88), ioc(3, "V", 28, 8)


@contextmanager
def opened(path="/dev/v4l2loopback"):
    fd = os.open(path, os.O_RDWR | os.O_CLOEXEC)
    try:
        yield fd
    finally:
        os.close(fd)


def number(dev):
    m = re.fullmatch(r"/dev/video(\d+)", dev)
    if not m:
        raise ValueError(f"{dev} is not /dev/videoN")
    return int(m[1])


def attribute(nr, name):
    return (SYSFS / f"video{nr}" / name).read_text().strip()


def set_control(fd, cid, value):
    fcntl.ioctl(fd, S_CTRL, struct.pack("Ii", cid, value))


def query(fd, nr):
    buf = bytearray(CONFIG.pack(nr, -1, b"", 0, 0, 0, 0, 0, 0, 0, 0))
    fcntl.ioctl(fd, QUERY, buf)
    c = dict(zip(FIELDS, CONFIG.unpack(buf)))
    c["label"] = c["label"].split(b"\0")[0].decode(errors="replace")
    return c


def cmd_version():
    buf = bytearray(4)
    with opened() as fd:
        fcntl.ioctl(fd, VERSION, buf)
    v = struct.unpack("I", buf)[0]
    print(f"{v >> 16}.{v >> 8 & 0xff}.{v & 0xff}")


def cmd_list():
    with opened() as fd:
        for nr in sorted(int(p.name[5:]) for p in SYSFS.glob("video*")):
            try:
                c = query(fd, nr)
            except OSError:
                continue        # another virtual device
            print(f"/dev/video{nr}", c["label"], attribute(nr, "state"), attribute(nr, "format") or "any", sep="\t")


def cmd_add(*args):
    c = dict.fromkeys(FIELDS, 0) | {"output_nr": -1, "unused": -1, "label": b"", "announce_all_caps": -1}
    for a in args:
        key, _, value = a.partition("=")
        if a.startswith("/"):
            c["output_nr"] = c["unused"] = number(a)
        elif key == "name":
            c["label"] = value.encode()[:31]
        elif key == "exclusive_caps":
            c["announce_all_caps"] = int(not int(value))
        elif key in ("max_buffers", "max_openers", "max_width", "max_height"):
            c[key] = int(value)
        else:
            raise ValueError(f"unknown option {a}")
    if c["max_buffers"] > 32:
        raise ValueError("max_buffers must be at most 32")
    with opened() as fd:
        print(f"/dev/video{fcntl.ioctl(fd, ADD, bytearray(CONFIG.pack(*c.values())))}")


def cmd_delete(dev):
    with opened() as fd:
        fcntl.ioctl(fd, REMOVE, number(dev))        # by value


def cmd_query(dev):
    with opened() as fd:
        c = query(fd, number(dev))
    print(f"device: /dev/video{c['output_nr']}\nname: {c['label']}\n"
          f"width: {c['min_width']}-{c['max_width']}\nheight: {c['min_height']}-{c['max_height']}\n"
          f"max_buffers: {c['max_buffers']}\nmax_openers: {c['max_openers']}\n"
          f"exclusive_caps: {int(not c['announce_all_caps'])}")


def cmd_get_caps(dev):
    print(attribute(number(dev), "format") or "any")


def cmd_set_caps(dev, caps):
    if caps == "any":
        with opened(dev) as fd:
            return set_control(fd, KEEP_FORMAT, 0)
    m = re.fullmatch(r"(.{4}):(\d+)x(\d+)(?:@(\S+))?", caps)
    if not m:
        raise ValueError("expected FOURCC:WIDTHxHEIGHT[@FPS]")
    f = bytearray(208)
    struct.pack_into("I4xII4s", f, 0, OUT, int(m[2]), int(m[3]), m[1].encode())
    with opened(dev) as fd:
        fcntl.ioctl(fd, S_FMT, f)
        set_control(fd, KEEP_FORMAT, 1)
    if m[4]:
        cmd_set_fps(dev, m[4])


def cmd_get_fps(dev):
    with opened(dev) as fd:
        for typ in (OUT, CAPTURE):      # exclusive_caps=1 allows only one of them
            p = bytearray(204)
            struct.pack_into("I", p, 0, typ)
            try:
                fcntl.ioctl(fd, G_PARM, p)
                break
            except OSError:
                if typ == CAPTURE:
                    raise
    num, den = struct.unpack_from("II", p, 12)
    print(f"{den}/{num}")


def cmd_set_fps(dev, fps):
    num, _, den = fps.partition("/")
    if int(num) <= 0 or int(den or 1) <= 0:
        raise ValueError(f"bad rate {fps}")
    (SYSFS / f"video{number(dev)}" / "format").write_text(f"@{int(num)}/{int(den or 1)}")


def cmd_timeout_image(dev, ms, file):
    picture = Path(file).read_bytes()
    with opened(dev) as fd:
        set_control(fd, TIMEOUT_IMAGE_IO, 1)        # acts on the next open
    with opened(dev) as fd:
        f, b = bytearray(208), bytearray(88)
        struct.pack_into("I", f, 0, OUT)
        fcntl.ioctl(fd, G_FMT, f)
        fcntl.ioctl(fd, S_FMT, f)
        size = struct.unpack_from("I", f, 28)[0]
        if len(picture) != size:
            raise ValueError(f"{file}: expected {size} bytes")
        fcntl.ioctl(fd, REQBUFS, bytearray(struct.pack("5I", 1, OUT, 1, 0, 0)))
        struct.pack_into("II", b, 0, 0, OUT)
        struct.pack_into("I", b, 60, 1)
        fcntl.ioctl(fd, QUERYBUF, b)
        offset, length = struct.unpack_from("I4xI", b, 64)
        with mmap.mmap(fd, length, offset=offset) as m:
            m[:size] = picture
    with opened(dev) as fd:
        set_control(fd, TIMEOUT, int(ms))


def main():
    command = globals().get("cmd_" + (sys.argv[1] if len(sys.argv) > 1 else "").replace("-", "_"))
    if not command:
        sys.exit(__doc__)
    try:
        command(*sys.argv[2:])
    except (OSError, ValueError, TypeError) as e:
        sys.exit(f"loopctl: {e}")


if __name__ == "__main__":
    main()
