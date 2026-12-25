#!/usr/bin/env python3
"""Compute everything that a panel needs from the numbers of its datasheet.

    panel_timing.py WIDTH HFRONT HSYNC HBACK HEIGHT VFRONT VSYNC VBACK [RATE] [BPP] [LANES]
    panel_timing.py 800 40 48 40 480 13 1 31             a 7-inch 800x480 DPI panel
    panel_timing.py 800 40 20 20 1280 30 4 10 60 24 4    a portrait DSI panel
    panel_timing.py --spi WIDTH HEIGHT SPI_MHZ [BPP]     refresh rate of an SPI display
"""
import sys

MODELINE = 'Modeline "{w}x{h}_{rate:g}" {mhz:.3f}  {w} {hs} {he} {ht}  {h} {vs} {ve} {vt}'
NODE = """panel-timing {{
	clock-frequency = <{clock}>;
	hactive = <{w}>;
	hfront-porch = <{hf}>;
	hsync-len = <{hl}>;
	hback-porch = <{hb}>;
	vactive = <{h}>;
	vfront-porch = <{vf}>;
	vsync-len = <{vl}>;
	vback-porch = <{vb}>;
}};"""


def timing(w, hf, hl, hb, h, vf, vl, vb, rate=60, bpp=24, lanes=4):
    ht, vt = w + hf + hl + hb, h + vf + vl + vb
    clock = round(ht * vt * rate)
    print(f"total {ht} x {vt}, pixel clock {clock / 1e6:.3f} MHz, line {1e6 * ht / clock:.2f} us, "
          f"vertical blanking {1e3 * (vt - h) * ht / clock:.2f} ms")
    print(f"DPI:  {bpp} data wires at {clock / 1e6:.3f} MHz")
    pairs = 3 if bpp == 18 else 4
    print(f"LVDS: {pairs} data pairs at {clock * 7 / 1e6:.0f} Mbit/s each (7 bits per clock)")
    bit = clock * bpp / lanes
    print(f"DSI:  {lanes} lanes at {bit / 1e6:.0f} Mbit/s each before protocol overhead, "
          f"HS clock {bit / 2e6:.0f} MHz (DDR); add about 10 %")
    print(f"scanout memory bandwidth: {w * h * 4 * rate / 1e6:.0f} MB/s in XRGB8888\n")
    print(MODELINE.format(w=w, h=h, rate=rate, mhz=clock / 1e6, hs=w + hf, he=w + hf + hl, ht=ht,
                          vs=h + vf, ve=h + vf + vl, vt=vt), "\n")
    print(NODE.format(**locals()))


def spi(w, h, mhz, bpp=16):
    bits = w * h * bpp
    print(f"{w}x{h}, {bpp} bits: {bits / 8 / 1024:.0f} KiB per frame, {bits / mhz / 1e3:.1f} ms at {mhz:g} MHz, "
          f"at most {mhz * 1e6 / bits:.1f} full frames per second")


def main():
    a = sys.argv[1:]
    if a[:1] == ["--spi"] and len(a) in (4, 5):
        spi(int(a[1]), int(a[2]), float(a[3]), *map(int, a[4:]))
    elif 8 <= len(a) <= 11 and not a[0].startswith("-"):
        timing(*map(int, a[:8]), *(float(a[8]),) if len(a) > 8 else (), *map(int, a[9:]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
