#!/usr/bin/env python3
"""Draw the illustrations that are neither graphs nor sequences, as SVG.

    mkillust.py OUTPUT_DIR
"""
import math
import sys
from html import escape
from pathlib import Path

FONT = "DejaVu Sans, Liberation Sans, sans-serif"
INK, GRAY, BLUE = "#1d2733", "#8b98a8", "#2f5ea8"


class Svg:
    def __init__(self, w, h):
        self.w, self.h, self.e = w, h, []

    def rect(self, x, y, w, h, fill="#fff", stroke=INK, sw=1, rx=0, extra=""):
        self.e.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" rx="{rx}" {extra}/>')

    def line(self, x1, y1, x2, y2, c=INK, sw=1, dash=""):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.e.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{c}" stroke-width="{sw}"{d}/>')

    def text(self, x, y, s, size=11, anchor="middle", c=INK, bold=False):
        b = ' font-weight="bold"' if bold else ""
        self.e.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" fill="{c}"{b}>{escape(s)}</text>')

    def raw(self, s):
        self.e.append(s)

    def save(self, path):
        path.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" viewBox="0 0 {self.w} {self.h}" '
                        f'font-family="{FONT}">\n' + "\n".join(self.e) + "\n</svg>\n")


def timeline(out):
    ev = [(1984, "X Window System (MIT)"), (1987, "X11, VGA"), (1993, "Mesa"), (1996, "GTK, Qt/KDE; Xfce"),
          (1998, "DRM/DRI work starts"), (1999, "fbdev in 2.2; V4L; GNOME 1"), (2002, "V4L2 in 2.5; HDMI 1.0"),
          (2004, "X.Org fork of XFree86"), (2006, "uvcvideo project; DisplayPort"), (2008, "Wayland started; GEM"),
          (2009, "Kernel mode setting (2.6.29)"), (2012, "Wayland 1.0; dma-buf (3.3)"), (2015, "Atomic KMS (4.2)"),
          (2016, "Vulkan 1.0"), (2018, "libcamera started"), (2021, "PipeWire default in Fedora 34"),
          (2022, "Nvidia open kernel modules"), (2024, "Explicit sync; COSMIC alpha"),
          (2026, "GNOME 50, Plasma 6.8: no X11 session; X.Org 26.1")]
    s = Svg(760, 40 + 24 * len(ev))
    s.line(110, 20, 110, 20 + 24 * len(ev), BLUE, 3)
    for i, (y, t) in enumerate(ev):
        yy = 34 + i * 24
        s.raw(f'<circle cx="110" cy="{yy}" r="5" fill="#fff" stroke="{BLUE}" stroke-width="2.5"/>')
        s.text(92, yy + 4, str(y), 12, "end", BLUE, True)
        s.text(128, yy + 4, t, 12, "start")
    s.save(out / "timeline.svg")


def chroma(out):
    s = Svg(760, 225)
    for k, (name, hs, vs, bpp) in enumerate([("4:4:4", 1, 1, 24), ("4:2:2", 2, 1, 16), ("4:2:0", 2, 2, 12), ("4:1:1", 4, 1, 12)]):
        ox, oy, c = 20 + k * 186, 40, 36
        s.text(ox + 2 * c, 22, name, 15, bold=True)
        for y in range(4):
            for x in range(4):
                s.rect(ox + x * c, oy + y * c, c, c, "#f4f4f4", GRAY, .6)
        for y in range(0, 4, vs):
            for x in range(0, 4, hs):
                s.rect(ox + x * c + 2, oy + y * c + 2, hs * c - 4, vs * c - 4, "#8fb6ea", BLUE, 1.2, 4, 'fill-opacity="0.45"')
        for y in range(4):
            for x in range(4):
                s.raw(f'<circle cx="{ox + (x + .5) * c}" cy="{oy + (y + .5) * c}" r="5" fill="#444"/>')
        s.text(ox + 2 * c, 206, f"{bpp} bits per pixel (8-bit)", 10.5)
    s.save(out / "chroma.svg")


def layouts(out):
    s = Svg(760, 290)
    col = {"Y": "#d9d9d9", "U": "#9cc0f0", "V": "#f0a9a0", "R": "#f3a39b", "G": "#a9dba2", "B": "#a4c1f2", "X": "#fff"}

    def cells(x, y, seq, w=26):
        for i, c in enumerate(seq):
            s.rect(x + i * w, y, w, 24, col[c[0]], INK, .7)
            s.text(x + (i + .5) * w, y + 16, c, 9.5)
    s.text(10, 20, "XRGB8888 (DRM 'XR24'), packed: byte order in memory is B, G, R, X", 12, "start", bold=True)
    cells(10, 28, ["B0", "G0", "R0", "X0", "B1", "G1", "R1", "X1", "B2", "G2", "R2", "X2"])
    s.text(10, 82, "YUYV 4:2:2, packed: two pixels share U0 and V0 in four bytes", 12, "start", bold=True)
    cells(10, 90, ["Y0", "U0", "Y1", "V0", "Y2", "U2", "Y3", "V2", "Y4", "U4", "Y5", "V4"])
    s.text(10, 144, "NV12 4:2:0, semi-planar: one Y plane, one interleaved UV plane at half height", 12, "start", bold=True)
    cells(10, 152, [f"Y{i}" for i in range(12)])
    cells(10, 178, ["U0", "V0", "U2", "V2", "U4", "V4", "U6", "V6", "U8", "V8", "U10", "V10"])
    s.text(340, 169, "plane 0: stride × height", 10.5, "start")
    s.text(340, 195, "plane 1: stride × height / 2", 10.5, "start")
    s.text(10, 228, "I420 ('YU12') 4:2:0, planar: Y, then U, then V, each chroma plane a quarter of Y", 12, "start", bold=True)
    cells(10, 236, [f"Y{i}" for i in range(12)])
    cells(10, 262, ["U0", "U2", "U4", "U6", "U8", "U10"], 13 * 2)
    cells(180, 262, ["V0", "V2", "V4", "V6", "V8", "V10"], 26)
    s.save(out / "pixel-layouts.svg")


def timings(out):
    s = Svg(760, 400)
    x0, y0, w, h = 60, 50, 440, 230       # active area
    fp, sy, bp, vf, vs, vb = 50, 60, 90, 26, 22, 34
    s.rect(x0, y0, w + fp + sy + bp, h + vf + vs + vb, "#e6e9ee", INK)
    s.rect(x0 + w + fp, y0, sy, h + vf + vs + vb, "#f3c9a5", "none")
    s.rect(x0, y0 + h + vf, w + fp + sy + bp, vs, "#f3c9a5", "none", 0, 0, 'fill-opacity="0.8"')
    s.rect(x0, y0, w, h, "#cfe3fb", BLUE, 1.5)
    s.text(x0 + w / 2, y0 + h / 2 - 6, "Active region", 16, bold=True)
    s.text(x0 + w / 2, y0 + h / 2 + 16, "hdisplay × vdisplay: the only part that carries pixels", 11)
    tx = y0 + h + vf + vs + vb
    for x, wd, t in ((x0 + w, fp, "front porch"), (x0 + w + fp, sy, "hsync"), (x0 + w + fp + sy, bp, "back porch")):
        s.text(x + wd / 2, 40, t, 9)
    for y, ht, t in ((y0 + h, vf, "front porch"), (y0 + h + vf, vs, "vsync"), (y0 + h + vf + vs, vb, "back porch")):
        s.text(x0 + 6, y + ht / 2 + 4, t, 9.5, "start")
    for i, (x, t) in enumerate(((x0 + w, "hdisplay"), (x0 + w + fp, "hsync_start"), (x0 + w + fp + sy, "hsync_end"), (x0 + w + fp + sy + bp, "htotal"))):
        y = tx + 14 + i * 14
        s.line(x0, y, x, y, BLUE, 1)
        s.line(x, tx, x, y, BLUE, .7, "3,2")
        s.text(x0 + 8, y - 2, t, 9.5, "start", BLUE)
    s.save(out / "mode-timings.svg")


def bandwidth(out):
    links = [("DVI single link", 3.96), ("DVI dual link", 7.92), ("HDMI 1.4 (TMDS)", 8.16), ("DP 1.2 HBR2 ×4", 17.28), ("HDMI 2.0 (TMDS)", 14.4),
             ("DP 1.4 HBR3 ×4", 25.92), ("HDMI 2.1 FRL6", 42.67), ("DP 2.1 UHBR10 ×4", 38.69), ("DP 2.1 UHBR20 ×4", 77.37), ("HDMI 2.2 FRL", 85.33)]
    links.sort(key=lambda v: v[1])
    modes = [("1080p60", 3.2), ("1440p144", 14.1), ("4K60 10b", 15.7), ("4K144 10b", 39.2), ("8K60 10b", 62.1)]
    s = Svg(760, 60 + 26 * len(links) + 30)
    k, x0 = 6.2, 160
    for i, (n, v) in enumerate(links):
        y = 50 + i * 26
        s.text(x0 - 8, y + 13, n, 10.5, "end")
        s.rect(x0, y, v * k, 18, "#8fb6ea", BLUE, 1)
        s.text(x0 + v * k + 6, y + 13, f"{v:g}", 10, "start")
    for i, (n, v) in enumerate(modes):
        x = x0 + v * k
        s.line(x, 40, x, 50 + 26 * len(links), "#c0392b", 1, "4,3")
        s.text(x, 34 if i % 2 else 20, n, 9.5, c="#c0392b")
    s.text(x0, 50 + 26 * len(links) + 18, "Gbit/s of pixel data after line coding. Dashed lines: uncompressed modes with reduced blanking (approximate).", 9.5, "start", GRAY)
    s.save(out / "link-bandwidth.svg")


def tearing(out):
    s = Svg(760, 200)

    def screen(x, title, cut):
        s.text(x + 100, 20, title, 11.5, bold=True)
        s.rect(x, 30, 200, 120, "#f7f7f7", INK, 1.5)
        if cut:
            s.rect(x + 60, 40, 26, 55, "#2f5ea8", "none")
            s.rect(x + 110, 95, 26, 45, "#2f5ea8", "none")
            s.line(x, 95, x + 200, 95, "#c0392b", 1.2, "5,3")
        else:
            s.rect(x + 110, 40, 26, 100, "#2f5ea8", "none")
    screen(20, "Single buffer: tearing", True)
    screen(280, "Page flip at vblank", False)
    s.text(120, 170, "scanout reads frame N above", 10)
    s.text(120, 185, "and frame N+1 below the red line", 10)
    s.text(380, 170, "front buffer stays complete;", 10)
    s.text(380, 185, "back buffer is drawn meanwhile", 10)
    for i, (t, c) in enumerate((("front", "#cfe3fb"), ("back", "#e7f3df"))):
        s.rect(560, 40 + i * 56, 80, 40, c, INK, 1, 4)
        s.text(600, 65 + i * 56, t, 11)
    s.raw('<path d="M650 60 C 700 60 700 116 650 116" fill="none" stroke="#1d2733" stroke-width="1.5"/>')
    s.text(700, 92, "flip", 10.5, "start")
    s.save(out / "tearing.svg")


def aliasing(out):
    s = Svg(760, 190)
    ox, w, my = 40, 680, 95
    pts = lambda f: " ".join(f"{ox + i * w / 400:.1f},{my - 60 * math.sin(2 * math.pi * f * i / 400):.1f}" for i in range(401))
    s.raw(f'<polyline points="{pts(9)}" fill="none" stroke="#c0392b" stroke-width="1.4"/>')
    s.raw(f'<polyline points="{pts(-1)}" fill="none" stroke="{BLUE}" stroke-width="2.2"/>')
    for k in range(11):
        x = ox + k * w / 10
        s.raw(f'<circle cx="{x}" cy="{my - 60 * math.sin(2 * math.pi * 9 * k / 10):.1f}" r="5" fill="#1d2733"/>')
    s.text(ox, 182, "Red: 9 cycles. Dots: 10 samples, fewer than the 18 required. Blue: the 1-cycle signal that the samples describe.", 10.5, "start")
    s.save(out / "aliasing.svg")


def ring(out):
    """The two-buffer ring of v4l2loopback on a time axis."""
    s = Svg(760, 250)
    x0, dx = 150, 95
    for i in range(7):
        s.line(x0 + i * dx, 30, x0 + i * dx, 225, "#d5dbe3", 1, "3,3")
        s.text(x0 + i * dx, 22, f"t{i}", 10, c=GRAY)
    s.text(105, 62, "buffer 0", 11, "end")
    s.text(105, 107, "buffer 1", 11, "end")
    for f in range(6):
        y = 42 + (f % 2) * 45
        s.rect(x0 + f * dx - 34, y, 34, 30, "#f3c9a5", INK, .8)
        s.text(x0 + f * dx - 17, y + 19, "write", 8.5)
        s.rect(x0 + f * dx, y, min(2 * dx - 34, 600 - f * dx), 30, "#cfe3fb", BLUE, 1)
        s.text(x0 + f * dx + 36, y + 19, f"frame {f}", 10)
    s.text(105, 157, "fast reader", 11, "end")
    s.text(105, 202, "slow reader", 11, "end")
    for f in range(6):
        s.rect(x0 + f * dx + 3, 140, 40, 26, "#e6f4e6", "#4a8a4a", 1)
        s.text(x0 + f * dx + 23, 157, f"{f}", 10)
    for f in (0, 3):
        s.rect(x0 + f * dx + 3, 185, 275, 26, "#fbe3e0", "#c0392b", 1)
        s.text(x0 + f * dx + 140, 202, f"reads {f}: overwritten before the end", 10)
    s.text(x0, 240, "write_position increases at each t. A reader that is late jumps to the newest frame.", 10, "start", GRAY)
    s.save(out / "loopback-ring.svg")


def main():
    out = Path(sys.argv[1])
    for f in (timeline, chroma, layouts, timings, bandwidth, tearing, aliasing, ring):
        f(out)


if __name__ == "__main__":
    main()
