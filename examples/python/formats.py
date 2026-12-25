#!/usr/bin/env python3
"""Data rate of uncompressed video formats.

    formats.py                       table for 1920x1080 at 30 fps
    formats.py -s 3840x2160 -r 60    another mode
    formats.py --markdown            Markdown table

Sampling is written J:a:b. For a block of J (4) pixels on two lines, a is the
number of chroma samples on the first line and b on the second line.
"""
import argparse

# name (FFmpeg), J:a:b, bits of precision, bits stored per sample, components with alpha, layout
FORMATS = [
    ("gray", "4:0:0", 8, 8, 1, "planar"),
    ("yuv410p", "4:1:0", 8, 8, 3, "planar"),
    ("yuv420p / nv12", "4:2:0", 8, 8, 3, "planar / semi-planar"),
    ("yuv420p10 / p010", "4:2:0", 10, 16, 3, "planar / semi-planar"),
    ("yuv420p12 / p012", "4:2:0", 12, 16, 3, "planar / semi-planar"),
    ("yuv411p", "4:1:1", 8, 8, 3, "planar"),
    ("yuyv422 / uyvy422 / nv16", "4:2:2", 8, 8, 3, "packed / semi-planar"),
    ("v210", "4:2:2", 10, 32 / 3, 3, "packed, 6 pixels in 16 bytes"),
    ("yuv422p10 / p210", "4:2:2", 10, 16, 3, "planar / semi-planar"),
    ("yuv444p / rgb24", "4:4:4", 8, 8, 3, "planar / packed"),
    ("x2rgb10 / y410", "4:4:4", 10, 32 / 3, 3, "packed in 32 bits"),
    ("yuv444p12", "4:4:4", 12, 16, 3, "planar"),
    ("bgra / ayuv", "4:4:4:4", 8, 8, 4, "packed"),
    ("rgba64", "4:4:4:4", 16, 16, 4, "packed"),
    ("rgbaf16", "4:4:4:4", 11, 16, 4, "packed, half float"),
]


def samples_per_pixel(sampling, components):
    """Average number of samples for each pixel."""
    j, a, b = (int(v) for v in sampling.split(":")[:3])
    chroma = 2 * (a + b) / (2 * j) if components >= 3 else 0
    return 1 + chroma + (1 if components == 4 else 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-s", "--size", default="1920x1080")
    ap.add_argument("-r", "--rate", type=float, default=30)
    ap.add_argument("--markdown", action="store_true")
    a = ap.parse_args()
    w, h = (int(v) for v in a.size.split("x"))
    rows = [("Format", "Sampling", "Precision", "Bits/pixel in memory", "MiB/frame", f"MB/s at {a.rate:g} fps", "Layout")]
    for name, samp, bits, stored, comp, layout in FORMATS:
        bpp = samples_per_pixel(samp, comp) * stored
        size = w * h * bpp / 8
        rows.append((name, samp, f"{bits} bits", f"{bpp:.4g}", f"{size / 2**20:.2f}", f"{size * a.rate / 1e6:.0f}", layout))
    if a.markdown:
        print("\n".join("| " + " | ".join(r) + " |" + ("\n|---|---|---|--:|--:|--:|---|" if i == 0 else "") for i, r in enumerate(rows)))
    else:
        widths = [max(len(r[i]) for r in rows) for i in range(7)]
        print("\n".join("  ".join(c.ljust(n) for c, n in zip(r, widths)).rstrip() for r in rows))


if __name__ == "__main__":
    main()
