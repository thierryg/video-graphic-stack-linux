#!/usr/bin/env python3
"""Named display resolutions: aspect ratio, pixel count and data rates.

    resolutions.py                 text table
    resolutions.py --markdown      table used in Chapter 2 of the book
    resolutions.py 3440x1440@100   analyze one mode
"""
import re
import sys
from math import gcd

# name, width, height, family
MODES = [
    ("CGA", 320, 200), ("QVGA", 320, 240), ("CIF", 352, 288), ("SIF (PAL)", 384, 288),
    ("HVGA", 480, 320), ("VGA", 640, 480), ("PAL (square pixels)", 768, 576), ("WVGA", 800, 480),
    ("FWVGA", 854, 480), ("SVGA", 800, 600), ("WSVGA (PAL 16:9)", 1024, 576), ("WSVGA", 1024, 600),
    ("XGA", 1024, 768), ("HD 720p", 1280, 720), ("WXGA", 1280, 768), ("WXGA", 1280, 800),
    ("XGA+", 1152, 864), ("FWXGA", 1366, 768), ("QuadVGA", 1280, 960), ("WXGA+", 1440, 900),
    ("SXGA", 1280, 1024), ("WSXGA (HD+)", 1600, 900), ("SXGA+", 1400, 1050), ("WSXGA+", 1680, 1050),
    ("UXGA", 1600, 1200), ("Full HD", 1920, 1080), ("2K DCI", 2048, 1080), ("WUXGA", 1920, 1200),
    ("UWFHD", 2560, 1080), ("QXGA", 2048, 1536), ("SQFHD", 1920, 1920), ("(W)QHD", 2560, 1440),
    ("WQXGA", 2560, 1600), ("UWQHD", 3440, 1440), ("QSXGA", 2560, 2048), ("WQSXGA", 3200, 2048),
    ("QUXGA", 3200, 2400), ("4K UHD", 3840, 2160), ("4K DCI", 4096, 2160), ("WQUXGA", 3840, 2400),
    ("5K Ultrawide", 5120, 2160), ("5K UHD", 5120, 2880), ("8K UHD", 7680, 4320), ("8K Full Format", 8192, 4320),
]
NOMINAL = [("1:1", 1), ("5:4", 5 / 4), ("4:3", 4 / 3), ("3:2", 3 / 2), ("16:10", 16 / 10), ("5:3", 5 / 3),
           ("16:9", 16 / 9), ("17:9", 17 / 9), ("21:9", 21 / 9), ("32:9", 32 / 9)]


def family(w, h):
    """Closest marketing ratio, with '≈' unless it is exact, '-' beyond 3 %."""
    name, r = min(NOMINAL, key=lambda n: abs(w / h - n[1]))
    if abs(w / h / r - 1) > 0.03:
        return "-"
    a, b = (int(v) for v in name.split(":"))
    return name if w * b == h * a else "≈" + name


def row(name, w, h):
    g = gcd(w, h)
    # 32 bpp memory, and 24 bpp at 60 Hz without blanking
    return (name, f"{w} × {h}", f"{w // g}:{h // g}", family(w, h), f"{w / h:.3f}", f"{w * h / 1e6:.2f}",
            f"{w * h * 4 / 2**20:.1f}", f"{w * h * 24 * 60 / 1e9:.2f}")


HEAD = ("Name", "Pixels", "Exact ratio", "Family", "Decimal", "Mpixel", "MiB at 32 bpp", "Gbit/s at 60 Hz")


def main():
    args = sys.argv[1:]
    if args and args[0] != "--markdown":
        m = re.fullmatch(r"(\d+)x(\d+)(?:@(\d+(?:\.\d+)?))?", args[0])
        if not m or not int(m[1]) or not int(m[2]):
            sys.exit("usage: resolutions.py [--markdown | WIDTHxHEIGHT[@HZ]]")
        w, h, hz = int(m[1]), int(m[2]), float(m[3] or 60)
        print(dict(zip(HEAD[1:-1], row("", w, h)[1:-1])))
        print(f"active pixel data at {hz:g} Hz: {w * h * hz * 24 / 1e9:.2f} Gbit/s (8 bpc), "
              f"{w * h * hz * 30 / 1e9:.2f} Gbit/s (10 bpc)")
        return
    rows = [row(*m) for m in sorted(MODES, key=lambda m: m[1] * m[2])]
    if args:
        print("| " + " | ".join(HEAD) + " |\n|---|--:|--:|--:|--:|--:|--:|--:|")
        for r in rows:
            print("| " + " | ".join(r) + " |")
        return
    widths = [max(len(r[i]) for r in rows + [HEAD]) for i in range(len(HEAD))]
    for r in [HEAD] + rows:
        print("  ".join(c.ljust(n) if i == 0 else c.rjust(n) for i, (c, n) in enumerate(zip(r, widths))))


if __name__ == "__main__":
    main()
