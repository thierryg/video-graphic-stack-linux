#!/usr/bin/env python3
"""Full video and graphics inventory of a machine, as JSON or text.

Only /sys, /proc and /etc are read: no root, no external command. Serial
numbers are left out, so the report can be attached to a bug.

    hwinventory.py            text
    hwinventory.py --json     machine-readable
"""
import glob
import json
import os
import platform
import re
import sys


def read(path, default=""):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read().strip("\0\n ")
    except OSError:
        return default


def link(path):
    return os.path.basename(os.path.realpath(path)) if os.path.exists(path) else None


def gpus():
    out = []
    for dev in sorted(glob.glob("/sys/bus/pci/devices/*")):
        if not read(dev + "/class").startswith("0x03"):     # 0x03 = display controller
            continue
        nodes = sorted(os.path.basename(n) for n in glob.glob(dev + "/drm/*"))
        out.append({
            "slot": os.path.basename(dev),
            "id": f"{read(dev + '/vendor')[2:]}:{read(dev + '/device')[2:]}",
            "class": {"0x0300": "VGA controller", "0x0302": "3D controller",
                      "0x0380": "display controller"}.get(read(dev + "/class")[:6], "display"),
            "driver": link(dev + "/driver"),
            "boot_vga": read(dev + "/boot_vga") == "1",
            "pcie": f"{read(dev + '/current_link_speed')} x{read(dev + '/current_link_width')}",
            "power": read(dev + "/power/runtime_status"),
            "iommu_group": link(dev + "/iommu_group"),
            "nodes": nodes,
        })
    return out


def parse_edid(e):
    if len(e) < 128 or e[:8] != bytes.fromhex("00ffffffffffff00") or sum(e[:128]) % 256:
        return None
    m = e[8] << 8 | e[9]
    info = {"vendor": "".join(chr(64 + (m >> s & 31)) for s in (10, 5, 0)),
            "product": f"0x{e[10] | e[11] << 8:04x}", "year": 1990 + e[17],
            "edid": f"{e[18]}.{e[19]}", "digital": bool(e[20] & 0x80),
            "size_cm": [e[21], e[22]], "extensions": e[126]}
    for i in range(54, 126, 18):
        if e[i:i + 4] == b"\0\0\0\xfc":
            info["name"] = e[i + 5:i + 18].split(b"\n")[0].decode("ascii", "replace")
    if e[54] or e[55]:
        d = e[54:72]
        info["native"] = f"{d[2] | (d[4] & 0xf0) << 4}x{d[5] | (d[7] & 0xf0) << 4}"
    return info


def outputs():
    out = []
    for c in sorted(glob.glob("/sys/class/drm/card*-*")):
        try:
            with open(c + "/edid", "rb") as f:
                edid = parse_edid(f.read())
        except OSError:
            edid = None
        card, _, name = os.path.basename(c).partition("-")
        out.append({"card": card, "connector": name, "type": name.rsplit("-", 1)[0],
                    "status": read(c + "/status"), "enabled": read(c + "/enabled"),
                    "dpms": read(c + "/dpms"), "modes": len(read(c + "/modes").splitlines()),
                    "monitor": edid})
    return out


def cameras():
    out = []
    for v in sorted(glob.glob("/sys/class/video4linux/*")):
        d, usb = os.path.realpath(v + "/device"), None
        while d.startswith("/sys/devices/") and usb is None:
            if os.path.exists(d + "/idVendor"):
                usb = {"id": f"{read(d + '/idVendor')}:{read(d + '/idProduct')}", "port": os.path.basename(d),
                       "speed_mbps": read(d + "/speed"), "product": read(d + "/product")}
            d = os.path.dirname(d)
        out.append({"node": "/dev/" + os.path.basename(v), "name": read(v + "/name"),
                    "index": int(read(v + "/index", "0")), "driver": link(v + "/device/driver"),
                    "virtual": "/virtual/" in os.path.realpath(v), "usb": usb})
    return out


def modules():
    pat = re.compile(r"^(drm|i915|xe|amdgpu|radeon|nouveau|nvidia|virtio_gpu|vkms|uvcvideo|videodev|"
                     r"videobuf2|vivid|v4l2|ipu|mc|ttm|gpu_sched)\w*$")
    return sorted(ln.split()[0] for ln in read("/proc/modules").splitlines() if pat.match(ln.split()[0]))


def main():
    os_name = re.search(r'^PRETTY_NAME="?([^"\n]*)', read("/etc/os-release"), re.M)
    inv = {
        "system": {"os": os_name.group(1) if os_name else "", "kernel": platform.release(), "arch": platform.machine(),
                   "session": os.environ.get("XDG_SESSION_TYPE"), "desktop": os.environ.get("XDG_CURRENT_DESKTOP")},
        "gpus": gpus(), "outputs": outputs(), "cameras": cameras(),
        "framebuffers": [{"node": os.path.basename(f), "name": read(f + "/name"), "size": read(f + "/virtual_size")}
                         for f in sorted(glob.glob("/sys/class/graphics/fb[0-9]*"))],
        "backlights": [{"name": os.path.basename(b), "type": read(b + "/type"),
                        "level": f"{read(b + '/brightness')}/{read(b + '/max_brightness')}"}
                       for b in sorted(glob.glob("/sys/class/backlight/*"))],
        "modules": modules(),
    }
    if "--json" in sys.argv[1:]:
        print(json.dumps(inv, indent=2))
        return
    for section, items in inv.items():
        print(f"== {section}")
        if isinstance(items, dict):
            for k, v in items.items():
                print(f"  {k}: {v}")
        elif items and isinstance(items[0], str):
            print("  " + " ".join(items))
        else:
            for it in items:
                head, *rest = it.items()
                print(f"  {head[1]}: " + ", ".join(f"{k}={v}" for k, v in rest if v not in (None, "", [])))


if __name__ == "__main__":
    main()
