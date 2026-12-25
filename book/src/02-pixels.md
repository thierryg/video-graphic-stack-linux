# Pixels, color and resolutions {#pixels}

## Light and sampling

A display makes colors by adding red, green and blue light; a camera sensor measures
intensity behind red, green and blue filters. Both rely on human vision: three types of
cones, a finer perception of brightness than of color, and a non-linear response.

A digital image *samples* a continuous scene on a grid. The Nyquist–Shannon theorem states
that a sampling rate must be more than twice the highest frequency of the signal.
Otherwise, high frequencies appear as false low frequencies: *aliasing*. On a picture they
are moiré patterns and jagged edges; in time, they are wheels that turn backward.

![Aliasing: the samples of a high frequency describe a low one](img/aliasing.svg)

Remedies: filter before you sample (optical low-pass filter of a camera, mipmaps on a GPU,
area average when you reduce an image), or sample more (multisample anti-aliasing).

### The frequency domain

A picture is also a sum of periodic patterns. The two-dimensional Fourier transform converts positions (x, y) to frequencies (u, v):

```text
F(u, v) = ∬ f(x, y) · e^(−j2π(ux + vy)) dx dy
```

Low frequencies are the large areas; high frequencies are the edges and the details. For sampled pictures, programs use the discrete
transform with the fast algorithm (FFT). This view explains many facts of this book:

- The sampling limit applies to each axis: `u_s > 2 u_max` and `v_s > 2 v_max`. A two-dimensional alias is a moiré pattern.
- A blur is a *low-pass* filter. Blur first, then reduce the size.
- Codecs use a relative of this transform, the DCT, and remove the high frequencies that the eye does not see ([Chapter 24](#formats-codecs)).

## Color

A color value has a meaning only with four attributes. Drivers and frameworks carry them
separately, and a wrong one is the usual cause of washed-out or tinted video.

| Attribute | Question | Common values |
|---|---|---|
| Primaries | Which red, green and blue? | BT.709 (HD, sRGB), DCI-P3, BT.2020 (UHD, HDR) |
| Transfer function | Which curve from code to light? | sRGB, BT.1886 (gamma 2.4), PQ, HLG |
| Matrix | How to convert RGB to Y′CbCr? | BT.601 (SD), BT.709 (HD), BT.2020 |
| Range | Which codes are black and white? | Full: 0–255. Limited: 16–235 for Y, 16–240 for CbCr |

Compute blending, scaling and blur in *linear* light. Interpolation of sRGB codes darkens
the edges between saturated colors.

HDR adds luminance metadata: mastering display and MaxCLL (static), or per-scene values
(dynamic). On KMS they go through the `HDR_OUTPUT_METADATA` and `Colorspace` connector
properties; on Wayland, through the `color-management-v1` protocol.

### Quantization, palettes and other color models

**Uniform** quantization uses regular steps. For a number of bits, choose between *range* (the span of the colors) and *resolution* (the
smallest difference): more of one is less of the other. This is why HDR needs more bits. **Indexed** color (a *palette*) gives the codes only to the
colors that the picture needs: GIF, PNG-8, the format `C8` of DRM, old VGA modes.

Each component is a *channel*. RGB fits displays and Y′CbCr fits video. **HSV** (hue, saturation, value) fits color pickers and color
detection, such as a green screen: a range of hue is easier to describe than a volume in RGB. A conversion between *models* (RGB to HSV) is
a formula. A conversion between *color spaces* (BT.2020 to BT.709) also needs the primaries, and a decision for the colors out of the gamut.

The visible detail of a picture depends on its dimensions, the density of the screen, the gamut, the bit depth and the transfer function. The
weakest element limits the result, and it is not always the resolution.

## Y′CbCr and chroma subsampling

Y′ is luma; Cb and Cr are color differences. For BT.709:

```text
Y' = 0.2126 R' + 0.7152 G' + 0.0722 B'
Cb = (B' - Y') / 1.8556        Cr = (R' - Y') / 1.5748
```

The eye resolves less detail in color, so Cb and Cr can have fewer samples.

![Chroma subsampling: gray dots are luma samples, blue areas share one Cb and one Cr sample](img/chroma.svg)

Red text on a black background becomes blurred in 4:2:0. Video calls that share a desktop
suffer from it, as do HDMI links that use 4:2:0 to reach 4K 60 Hz.

## Formats in memory

A pixel format defines the components, their order, their depth and the number of planes.

![Memory layout of the most common formats](img/pixel-layouts.svg)

| Property | Meaning |
|---|---|
| Stride (pitch, `bytesperline`) | Bytes between two lines. It is at least width × bytes per pixel, often aligned to 64 or 256 |
| Plane | A separate array of components, with its own offset and stride |
| `sizeimage` | Bytes of the complete frame, alignment included |
| Modifier | 64-bit code for the arrangement in memory: linear, tiled, compressed |

**Never compute an address from the width.** Use the stride that the driver returns:
`address = base + offset + y × stride + x × bytes_per_pixel`.

### FourCC codes: two incompatible lists

V4L2 and DRM both use four-character codes, but not the same ones, and they name components
in a different order.

| Memory bytes | DRM (`drm_fourcc.h`) | V4L2 (`videodev2.h`) | GStreamer | FFmpeg |
|---|---|---|---|---|
| B G R X | `XRGB8888` (`XR24`) | `V4L2_PIX_FMT_XBGR32` (`XR24`) | `BGRx` | `bgr0` |
| R G B X | `XBGR8888` (`XB24`) | `V4L2_PIX_FMT_RGBX32` (`XB24`) | `RGBx` | `rgb0` |
| R G B | `BGR888` (`BG24`) | `V4L2_PIX_FMT_RGB24` (`RGB3`) | `RGB` | `rgb24` |
| Y U Y V | `YUYV` | `V4L2_PIX_FMT_YUYV` (`YUYV`) | `YUY2` | `yuyv422` |
| Y…, UV… | `NV12` | `V4L2_PIX_FMT_NV12` (`NV12`) | `NV12` | `nv12` |
| Y…, U…, V… | `YUV420` (`YU12`) | `V4L2_PIX_FMT_YUV420` (`YU12`) | `I420` | `yuv420p` |
| JPEG images | none | `MJPG` or `JPEG` | `image/jpeg` | `mjpeg` codec |

DRM names a format as a little-endian word: `XRGB8888` has X in the highest byte, so the
first byte in memory is blue.

### Modifiers

A linear layout is slow for a GPU, because vertical neighbors are far apart. Hardware uses
*tiles* and lossless compression (AFBC, DCC, CCS). A modifier describes them, for
example `I915_FORMAT_MOD_Y_TILED`. `DRM_FORMAT_MOD_LINEAR` is 0;
`DRM_FORMAT_MOD_INVALID` means "unknown, use the implicit rule of the driver". Producers and
consumers must negotiate the list of modifiers that both accept.

## Resolutions and aspect ratios {#resolutions}

::: {.landscape}
![Video standards by size and aspect ratio. *Vector Video Standards8* by Jedi787plus, Wikimedia Commons, GNU Free Documentation License](img/video-standards.png)
:::

The vector original is `book/src/img/video-standards.svg`. In this figure, the lines through the origin are aspect ratios: all the modes on one line
have the same shape. The figure uses nominal ratios. The table below gives exact ones.

### Three ratios

| Term | Definition | Example: PAL widescreen DVD |
|---|---|---|
| SAR, storage aspect ratio | Width ÷ height in samples | 720 ÷ 576 = 5:4 |
| PAR, pixel aspect ratio | Shape of one pixel | 64:45 |
| DAR, display aspect ratio | SAR × PAR | 16:9 |

Computer modes have square pixels (PAR 1:1), except historical ones: 320×200 on a 4:3 tube
has a PAR of 5:6. FFmpeg uses "SAR" for the *sample* aspect ratio, which is the PAR of this
table. `ffprobe -show_streams` prints both `sample_aspect_ratio` and `display_aspect_ratio`.

### Families

| Ratio | Decimal | Use | Members |
|---|---|---|---|
| 5:4 | 1.250 | 17- and 19-inch LCD | SXGA 1280×1024, QSXGA 2560×2048 |
| 4:3 | 1.333 | Television, CRT monitors, many sensors | VGA, SVGA, XGA, UXGA, QXGA |
| 3:2 | 1.500 | Laptops, photography | 2160×1440, 2256×1504, 3000×2000 |
| 16:10 | 1.600 | Laptops, workstations | WXGA 1280×800, WXGA+ 1440×900, WUXGA, WQXGA |
| 5:3 | 1.667 | Small panels | WVGA 800×480, WXGA 1280×768 |
| 16:9 | 1.778 | HD and UHD television, webcams | HD, FHD, QHD, UHD-1, UHD-2 |
| 17:9 (approximate) | 1.896 | Digital cinema container | DCI 2K 2048×1080, DCI 4K 4096×2160 |
| 21:9 (approximate) | 2.333–2.389 | Ultrawide | 2560×1080 (64:27), 3440×1440 (43:18), 3840×1600 (12:5) |
| 32:9 | 3.556 | Two 16:9 screens in one | 3840×1080, 5120×1440 |

Notes for engineers:

- "21:9" is a commercial name. CTA-861 defines 64:27 (2.370), and real panels are 2.370,
  2.389 or 2.400.
- "4K" is 3840×2160 in television (UHD-1) and 4096×2160 in cinema (DCI). "2K" is 2048×1080 in
  cinema; many stores use it for 2560×1440.
- 1366×768 is not exactly 16:9 (683:384), and 1366 is not a multiple of 8. EDID detailed
  timings can express it, but CVT and some encoders cannot; hence 1360 or 1368.
- H.264 codes blocks of 16×16. A 1080-line video is coded with 1088 lines and a crop.
- 4:2:0 requires an even width and an even height. 4:2:2 requires an even width.

### Table of modes

The bandwidth columns are for 60 frames per second without blanking. The table is the
output of `examples/python/resolutions.py --markdown`.

| Name | Pixels | Exact ratio | Family | Decimal | Mpixel | MiB at 32 bpp | Gbit/s at 60 Hz |
|---|--:|--:|--:|--:|--:|--:|--:|
| CGA | 320 × 200 | 8:5 | 16:10 | 1.600 | 0.06 | 0.2 | 0.09 |
| QVGA | 320 × 240 | 4:3 | 4:3 | 1.333 | 0.08 | 0.3 | 0.11 |
| CIF | 352 × 288 | 11:9 | ≈5:4 | 1.222 | 0.10 | 0.4 | 0.15 |
| SIF (PAL) | 384 × 288 | 4:3 | 4:3 | 1.333 | 0.11 | 0.4 | 0.16 |
| HVGA | 480 × 320 | 3:2 | 3:2 | 1.500 | 0.15 | 0.6 | 0.22 |
| VGA | 640 × 480 | 4:3 | 4:3 | 1.333 | 0.31 | 1.2 | 0.44 |
| WVGA | 800 × 480 | 5:3 | 5:3 | 1.667 | 0.38 | 1.5 | 0.55 |
| FWVGA | 854 × 480 | 427:240 | ≈16:9 | 1.779 | 0.41 | 1.6 | 0.59 |
| PAL (square pixels) | 768 × 576 | 4:3 | 4:3 | 1.333 | 0.44 | 1.7 | 0.64 |
| SVGA | 800 × 600 | 4:3 | 4:3 | 1.333 | 0.48 | 1.8 | 0.69 |
| WSVGA (PAL 16:9) | 1024 × 576 | 16:9 | 16:9 | 1.778 | 0.59 | 2.2 | 0.85 |
| WSVGA | 1024 × 600 | 128:75 | ≈5:3 | 1.707 | 0.61 | 2.3 | 0.88 |
| XGA | 1024 × 768 | 4:3 | 4:3 | 1.333 | 0.79 | 3.0 | 1.13 |
| HD 720p | 1280 × 720 | 16:9 | 16:9 | 1.778 | 0.92 | 3.5 | 1.33 |
| WXGA | 1280 × 768 | 5:3 | 5:3 | 1.667 | 0.98 | 3.8 | 1.42 |
| XGA+ | 1152 × 864 | 4:3 | 4:3 | 1.333 | 1.00 | 3.8 | 1.43 |
| WXGA | 1280 × 800 | 8:5 | 16:10 | 1.600 | 1.02 | 3.9 | 1.47 |
| FWXGA | 1366 × 768 | 683:384 | ≈16:9 | 1.779 | 1.05 | 4.0 | 1.51 |
| QuadVGA | 1280 × 960 | 4:3 | 4:3 | 1.333 | 1.23 | 4.7 | 1.77 |
| WXGA+ | 1440 × 900 | 8:5 | 16:10 | 1.600 | 1.30 | 4.9 | 1.87 |
| SXGA | 1280 × 1024 | 5:4 | 5:4 | 1.250 | 1.31 | 5.0 | 1.89 |
| WSXGA (HD+) | 1600 × 900 | 16:9 | 16:9 | 1.778 | 1.44 | 5.5 | 2.07 |
| SXGA+ | 1400 × 1050 | 4:3 | 4:3 | 1.333 | 1.47 | 5.6 | 2.12 |
| WSXGA+ | 1680 × 1050 | 8:5 | 16:10 | 1.600 | 1.76 | 6.7 | 2.54 |
| UXGA | 1600 × 1200 | 4:3 | 4:3 | 1.333 | 1.92 | 7.3 | 2.76 |
| Full HD | 1920 × 1080 | 16:9 | 16:9 | 1.778 | 2.07 | 7.9 | 2.99 |
| 2K DCI | 2048 × 1080 | 256:135 | ≈17:9 | 1.896 | 2.21 | 8.4 | 3.19 |
| WUXGA | 1920 × 1200 | 8:5 | 16:10 | 1.600 | 2.30 | 8.8 | 3.32 |
| UWFHD | 2560 × 1080 | 64:27 | ≈21:9 | 2.370 | 2.76 | 10.5 | 3.98 |
| QXGA | 2048 × 1536 | 4:3 | 4:3 | 1.333 | 3.15 | 12.0 | 4.53 |
| SQFHD | 1920 × 1920 | 1:1 | 1:1 | 1.000 | 3.69 | 14.1 | 5.31 |
| (W)QHD | 2560 × 1440 | 16:9 | 16:9 | 1.778 | 3.69 | 14.1 | 5.31 |
| WQXGA | 2560 × 1600 | 8:5 | 16:10 | 1.600 | 4.10 | 15.6 | 5.90 |
| UWQHD | 3440 × 1440 | 43:18 | ≈21:9 | 2.389 | 4.95 | 18.9 | 7.13 |
| QSXGA | 2560 × 2048 | 5:4 | 5:4 | 1.250 | 5.24 | 20.0 | 7.55 |
| WQSXGA | 3200 × 2048 | 25:16 | ≈16:10 | 1.562 | 6.55 | 25.0 | 9.44 |
| QUXGA | 3200 × 2400 | 4:3 | 4:3 | 1.333 | 7.68 | 29.3 | 11.06 |
| 4K UHD | 3840 × 2160 | 16:9 | 16:9 | 1.778 | 8.29 | 31.6 | 11.94 |
| 4K DCI | 4096 × 2160 | 256:135 | ≈17:9 | 1.896 | 8.85 | 33.8 | 12.74 |
| WQUXGA | 3840 × 2400 | 8:5 | 16:10 | 1.600 | 9.22 | 35.2 | 13.27 |
| 5K Ultrawide | 5120 × 2160 | 64:27 | ≈21:9 | 2.370 | 11.06 | 42.2 | 15.93 |
| 5K UHD | 5120 × 2880 | 16:9 | 16:9 | 1.778 | 14.75 | 56.2 | 21.23 |
| 8K UHD | 7680 × 4320 | 16:9 | 16:9 | 1.778 | 33.18 | 126.6 | 47.78 |
| 8K Full Format | 8192 × 4320 | 256:135 | ≈17:9 | 1.896 | 35.39 | 135.0 | 50.96 |

### Convert between ratios

To put a source of size `sw×sh` in a destination `dw×dh`:

- **Fit** (letterbox or pillarbox): scale = min(dw/sw, dh/sh), then add bars.
- **Fill** (crop): scale = max(dw/sw, dh/sh), then cut the excess.
- **Stretch**: two different scales. The picture is distorted.

```sh
# FFmpeg: fit in 1280x720 with bars, square pixels
ffmpeg -i in.mp4 -vf "scale=1280:720:force_original_aspect_ratio=decrease,pad=1280:720:-1:-1,setsar=1" out.mp4
# FFmpeg: fill 1280x720, cut the excess
ffmpeg -i in.mp4 -vf "scale=1280:720:force_original_aspect_ratio=increase,crop=1280:720,setsar=1" out.mp4
# GStreamer: videoscale keeps the ratio with bars
gst-launch-1.0 videotestsrc ! video/x-raw,width=640,height=480 ! \
  videoscale add-borders=true ! video/x-raw,width=1280,height=720,pixel-aspect-ratio=1/1 ! \
  videoconvert ! autovideosink
```

### Physical size and density

`dpi = pixels ÷ (millimeters ÷ 25.4)`. The size comes from the EDID, in millimeters in the
detailed timing and in centimeters in the base block. Projectors report 0, and some
televisions report a wrong size (a well-known value is 160×90 mm, which is only the ratio).
Compositors use the density to choose a scale factor; users must be able to change it.
