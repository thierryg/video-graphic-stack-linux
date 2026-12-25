# Video formats, sampling and codecs {#formats-codecs}

"Video format" can mean five different things. Separate them:

| Level | Question | Example |
|---|---|---|
| Raster | How many pixels, how many frames? | 1920×1080, progressive, 59.94 fps |
| Pixel format | Which samples, which precision, which layout? | NV12, 8 bits, 4:2:0 |
| Color | What do the codes mean? | BT.709, limited range |
| Codec | How is it compressed? | H.264 High, level 4.1 |
| Container | How is it stored or sent? | MP4, Matroska, MPEG-TS, RTP |

## Sampling in space, time and value

### Sampling frequency

An analog signal, or the pixel stream on a cable, has a **sampling frequency** in MHz. ITU-R BT.601 chose
13.5 MHz for luma in 1982, because it gives a whole number of samples per line in both 525- and 625-line
television. All the later digital rates are multiples of the same family.

| Signal | Luma sampling | Chroma sampling (Cb, Cr each) | Samples per line, total (active) | Lines, total (active) |
|---|---|---|---|---|
| BT.601, 525 lines, 29.97 fps, 4:2:2 | 13.5 MHz | 6.75 MHz | 858 (720) | 525 (≈486) |
| BT.601, 625 lines, 25 fps, 4:2:2 | 13.5 MHz | 6.75 MHz | 864 (720) | 625 (576) |
| DV 525 (4:1:1) | 13.5 MHz | 3.375 MHz | 858 (720) | 525 (480) |
| HD 720p60 | 74.25 MHz | 37.125 MHz | 1650 (1280) | 750 (720) |
| HD 1080i60, 1080p30 | 74.25 MHz | 37.125 MHz | 2200 (1920) | 1125 (1080) |
| HD 1080p60 | 148.5 MHz | 74.25 MHz | 2200 (1920) | 1125 (1080) |
| UHD 2160p30 | 297 MHz | 148.5 MHz | 4400 (3840) | 2250 (2160) |
| UHD 2160p60 | 594 MHz | 297 MHz | 4400 (3840) | 2250 (2160) |

`frequency = samples per line × lines × frames per second`. For 1080p60: 2200 × 1125 × 60 = 148.5 MHz. For
59.94 fps, divide by 1.001. The name "4:2:2" comes from here: 4 was 13.5 MHz, and 2 was 6.75 MHz.

SDI, the professional cable, carries 10-bit 4:2:2 samples at these frequencies: 270 Mbit/s for BT.601
(13.5 + 6.75 + 6.75 = 27 MHz × 10 bits), 1.485 Gbit/s for HD, 2.97 for 3G, 5.94 for 6G, 11.88 for 12G.

### Chroma sampling

The notation J:a:b describes a block of J = 4 pixels on two lines: `a` chroma samples on the first line and `b`
on the second. A fourth number is alpha.

| Notation | Chroma resolution (horizontal × vertical) | Samples per pixel | Uses |
|---|---|---|---|
| 4:4:4 | 1 × 1 | 3 | Computer graphics, color grading, screen sharing of text |
| 4:4:0 | 1 × ½ | 2 | Rare; rotated 4:2:2 JPEG |
| 4:2:2 | ½ × 1 | 2 | Production, SDI, USB webcams (YUYV), ProRes 422 |
| 4:2:0 | ½ × ½ | 1.5 | Almost all distribution: H.264, HEVC, VP9, AV1, Blu-ray, video calls |
| 4:1:1 | ¼ × 1 | 1.5 | NTSC DV |
| 4:1:0 | ¼ × ¼ | 1.125 | Old codecs (Indeo, Cinepak era) |
| 4:0:0 | None | 1 | Infrared and depth cameras, machine vision |
| 4:4:4:4 | 1 × 1, with alpha | 4 | Compositing |

The **position** of the chroma sample also matters. In MPEG-2, H.264 and HEVC 4:2:0 it is aligned with the left
luma column ("left"); in JPEG and MPEG-1 it is in the center; BT.2020 uses "top-left". A wrong choice moves the
colors by half a pixel. FFmpeg: `chroma_sample_location`.

### Precision

| Bits | Levels | Black–white in limited range | Uses |
|---|--:|---|---|
| 5 or 6 | 32, 64 | Not used | RGB565 for small panels |
| 8 | 256 | 16–235 | SDR distribution, webcams, desktops |
| 10 | 1024 | 64–940 | HDR10, HLG, SDI, production; also better compression of gradients |
| 12 | 4096 | 256–3760 | Dolby Vision, digital cinema, raw sensors |
| 14, 16 | 16384, 65536 | | Raw photography, intermediate files |
| 16-bit half float | 11 significant bits | | Linear light composition, OpenEXR, HDR compositors |

Eight bits with the sRGB curve are just enough for SDR: gradients on a dark background show **bands**. PQ needs at
least 10 bits, because the same codes cover 0 to 10,000 cd/m².

**Storage.** `P010` keeps 10 bits in the *high* bits of a 16-bit word; `yuv420p10le` keeps them in the *low* bits.
Confusion makes the picture 64 times too dark or saturated.

### Frame rates

| Rate | Exact value | Origin and use |
|---|---|---|
| 23.976 | 24000/1001 | Film for NTSC television; streaming |
| 24 | 24 | Cinema |
| 25, 50 | 25, 50 | Countries with 50 Hz mains (PAL, SECAM) |
| 29.97, 59.94 | 30000/1001, 60000/1001 | NTSC countries; the 1000/1001 factor came with color in 1953 |
| 30, 60 | 30, 60 | Computers, webcams, phones |
| 48 | 48 | High frame rate cinema; multiple of 24 for displays |
| 90, 120, 144, 240 | | Virtual reality, games, slow motion |

Use fractions in programs, never 29.97: the error is one frame every few hours, then audio and video separate.

### Interlaced and progressive

An interlaced frame has two **fields** (odd and even lines) taken at different times: 1080i50 is 50 fields and 25 frames per
second. V4L2 describes them with `field`: `NONE` (progressive), `INTERLACED`, `SEQ_TB`, `ALTERNATE`. Progressive displays need a
*deinterlacer*: `bwdif` or `yadif` in FFmpeg, `deinterlace` in GStreamer. Do not scale an interlaced frame before it.

## Uncompressed pixel formats

Output of `examples/python/formats.py --markdown`, for 1920×1080 at 30 fps:

| Format | Sampling | Precision | Bits/pixel in memory | MiB/frame | MB/s at 30 fps | Layout |
|---|---|---|--:|--:|--:|---|
| gray | 4:0:0 | 8 bits | 8 | 1.98 | 62 | planar |
| yuv410p | 4:1:0 | 8 bits | 10 | 2.47 | 78 | planar |
| yuv420p / nv12 | 4:2:0 | 8 bits | 12 | 2.97 | 93 | planar / semi-planar |
| yuv420p10 / p010 | 4:2:0 | 10 bits | 24 | 5.93 | 187 | planar / semi-planar |
| yuv420p12 / p012 | 4:2:0 | 12 bits | 24 | 5.93 | 187 | planar / semi-planar |
| yuv411p | 4:1:1 | 8 bits | 12 | 2.97 | 93 | planar |
| yuyv422 / uyvy422 / nv16 | 4:2:2 | 8 bits | 16 | 3.96 | 124 | packed / semi-planar |
| v210 | 4:2:2 | 10 bits | 21.33 | 5.27 | 166 | packed, 6 pixels in 16 bytes |
| yuv422p10 / p210 | 4:2:2 | 10 bits | 32 | 7.91 | 249 | planar / semi-planar |
| yuv444p / rgb24 | 4:4:4 | 8 bits | 24 | 5.93 | 187 | planar / packed |
| x2rgb10 / y410 | 4:4:4 | 10 bits | 32 | 7.91 | 249 | packed in 32 bits |
| yuv444p12 | 4:4:4 | 12 bits | 48 | 11.87 | 373 | planar |
| bgra / ayuv | 4:4:4:4 | 8 bits | 32 | 7.91 | 249 | packed |
| rgba64 | 4:4:4:4 | 16 bits | 64 | 15.82 | 498 | packed |
| rgbaf16 | 4:4:4:4 | 11 bits | 64 | 15.82 | 498 | packed, half float |

| Format | Where you meet it |
|---|---|
| YUYV (YUY2), UYVY | USB webcams, HDMI capture |
| NV12 | Hardware decoders and encoders, scanout planes, cameras of SoCs |
| I420, YV12 | Software codecs, WebRTC |
| P010 | Hardware HEVC, VP9 and AV1 in HDR |
| XRGB8888, ARGB8888 | Desktops, compositors |
| XRGB2101010 | HDR desktops |
| ABGR16161616F | HDR composition |
| RGB565 | Small displays |
| v210, UYVY 10 bits | Professional capture cards |
| GRAY8, Y16 | Infrared, depth |
| RGGB8, RGGB10P, RGGB12P | Raw sensors. The suffix P is MIPI packing: 4 pixels of 10 bits in 5 bytes |

<!-- include-code: python examples/python/formats.py -->

## How a video codec works

All codecs from H.261 (1988) to AV2 use the same *hybrid* scheme:

1. **Partition** the picture into blocks.
2. **Predict** each block: *intra* from its neighbors, or *inter* from another picture with a motion vector.
3. **Transform** the difference (DCT and relatives), so that the energy is in few coefficients.
4. **Quantize** the coefficients. This is the only step that loses information.
5. **Entropy coding** (Huffman, CAVLC, CABAC, range coder).
6. **Filter in the loop**: deblocking, SAO, CDEF, film grain synthesis.

New generations have larger blocks, more prediction modes and better filters: about 30 to 50 % fewer bits at each generation,
for several times more computation in the encoder.

| Picture type | Refers to | Note |
|---|---|---|
| I, IDR | Nothing | Entry point. After an IDR, no picture refers to one before it |
| P | Past pictures | |
| B | Past and future pictures | Best compression; adds delay. Not used in video calls |

The **GOP** is the distance between two entry points: 1 to 2 s for broadcast and HLS, longer for files. In a call, an IDR is sent on
request of the receiver (RTCP PLI or FIR), because it is large.

### Rate control

| Mode | FFmpeg | Use |
|---|---|---|
| Constant quality | `-crf 23` | Files. 18 is almost transparent for x264, 23 is the default |
| Constant quantizer | `-qp 24` | Tests, hardware encoders |
| Average bitrate, two passes | `-b:v 4M -pass 1/2` | Target size |
| Capped quality | `-crf 23 -maxrate 5M -bufsize 10M` | Streaming |
| Constant bitrate | `-b:v 4M -minrate 4M -maxrate 4M -bufsize 4M` | Broadcast, fixed links |

CRF values are **not** comparable between encoders.

## Codec reference

### Distribution codecs

| Codec | Year | Largest block | Precision, sampling | Typical use | Encoders on Linux |
|---|---|---|---|---|---|
| H.261 | 1988 | 16×16 | 8 bits, 4:2:0 | ISDN video calls; history | FFmpeg |
| MPEG-1 Part 2 | 1993 | 16×16 | 8 bits, 4:2:0 | Video CD | FFmpeg |
| MPEG-2 / H.262 | 1995 | 16×16 | 8 bits, 4:2:0, 4:2:2 | DVD, DVB, ATSC 1.0, broadcast contribution | FFmpeg |
| H.263 | 1996 | 16×16 | 8 bits, 4:2:0 | Early mobile video, Flash | FFmpeg |
| MPEG-4 Part 2 | 1999 | 16×16 | 8 bits, 4:2:0 | DivX, Xvid; old cameras | FFmpeg, Xvid |
| VC-1 | 2006 | 16×16 | 8 bits, 4:2:0 | Windows Media, some Blu-rays | None common |
| Theora | 2004 | 16×16 | 8 bits, up to 4:4:4 | First free web video; removed from browsers | libtheora |
| **H.264 / AVC** | 2003 | 16×16 | 8 to 14 bits by profile, 4:0:0 to 4:4:4 | Everything: web, calls, cameras, Blu-ray | x264, OpenH264, hardware |
| VP8 | 2010 | 16×16 | 8 bits, 4:2:0 | WebRTC baseline, WebM | libvpx |
| **H.265 / HEVC** | 2013 | 64×64 | 8 to 16 bits, all | UHD Blu-ray, 4K television, phones, IP cameras | x265, SVT-HEVC, hardware |
| **VP9** | 2013 | 64×64 | 8, 10, 12 bits, all | Web video, WebRTC | libvpx, SVT-VP9, hardware |
| **AV1** | 2018 | 128×128 | 8, 10, 12 bits, all | Streaming, WebRTC, AVIF | SVT-AV1, libaom, rav1e, hardware |
| H.266 / VVC | 2020 | 128×128 | 8 to 16 bits, all | Broadcast trials, UHD | VVenC |
| MPEG-5 EVC | 2020 | 64×64, 128×128 | 8, 10 bits | Rare; Baseline profile intended to be free of royalties | xeve |
| MPEG-5 LCEVC | 2021 | Enhancement layer | 8 to 14 bits | Adds resolution to another codec | Commercial |
| AV2 | 2026 | 256×256 | 8, 10 bits in the first decoders | Successor of AV1 | AVM (reference) |

**AV2** is new: the Alliance for Open Media published version 1.0.0 of the specification on 2026-05-28 and VideoLAN published the
decoder dav2d three days later. In December 2026 we found no shipping device with hardware decoding. Do not plan a product on it yet.

### Production and intermediate codecs

They compress each picture alone (*intra only*): fast seek, many generations without visible loss, large files.

| Codec | Precision, sampling | Data rate, 1080p at 29.97 fps | Use |
|---|---|---|---|
| Motion-JPEG | 8 bits, 4:2:0, 4:2:2 | 10–80 Mbit/s | USB webcams, IP cameras |
| DV, DVCPRO | 8 bits, 4:1:1, 4:2:0 | 25 Mbit/s (SD) | Tapes; history |
| ProRes 422 Proxy, LT, 422, HQ | 10 bits, 4:2:2 | 45, 102, 147, 220 Mbit/s | Editing |
| ProRes 4444, XQ | 12 bits, 4:4:4:4 | 330, 500 Mbit/s | Compositing with alpha |
| DNxHD, DNxHR | 8 to 12 bits, 4:2:2, 4:4:4 | 145 to 440 Mbit/s | Editing (Avid) |
| CineForm (VC-5) | 10, 12 bits | Variable | Cameras, wavelets |
| JPEG 2000 | Up to 16 bits, 4:4:4 | 250 Mbit/s maximum in cinema (2K, 4K) | Digital cinema packages, archives |
| JPEG XS | 8 to 16 bits | 2:1 to 10:1 | Transport with microseconds of latency |
| AVC-Intra, XAVC-I | 10 bits, 4:2:2 | 100 to 300 Mbit/s | Cameras |
| APV | 10 bits and more, 4:2:2, 4:4:4 | High | Phones and cameras; FFmpeg 8 decodes it |

### Lossless codecs

| Codec | Use |
|---|---|
| FFV1 | Archives: standard RFC 9043, checksums for each slice |
| H.264 with `-qp 0`, HEVC lossless | Screen recording; needs the High 4:4:4 Predictive profile |
| HuffYUV, Ut Video, Lagarith | Fast capture |
| QOI, PNG, TIFF, DPX, EXR | Image sequences |

RGB to YUV conversion is **not** lossless, even if the codec is. Use `-c:v libx264rgb -qp 0` or FFV1 with `-pix_fmt gbrp` for the screen.

## Profiles and levels

A **profile** is a set of tools; a **level** is a limit of size, rate and memory. A decoder announces both.

| H.264 profile | Tools | Use |
|---|---|---|
| Constrained Baseline | No B pictures, no CABAC | Mandatory for WebRTC, old phones |
| Main | B pictures, CABAC, interlace | Old television |
| High | 8×8 transform | Default of files and streaming |
| High 10, High 4:2:2 | 10 bits, 4:2:2 | Production; few hardware decoders |
| High 4:4:4 Predictive | 4:4:4, lossless | Screen, archives |

| Resolution and rate | H.264 | HEVC | AV1 |
|---|---|---|---|
| 1280×720 at 30 | 3.1 | 3.1 | 3.1 |
| 1920×1080 at 30 | 4.0 | 4.0 | 4.0 |
| 1920×1080 at 60 | 4.2 | 4.1 | 4.1 |
| 3840×2160 at 30 | 5.1 | 5.0 | 5.0 |
| 3840×2160 at 60 | 5.2 | 5.1 | 5.1 |
| 7680×4320 at 60 | 6.1 | 6.1 | 6.1 |

HEVC has Main, Main 10 (HDR), Main 4:2:2 10 and Main 4:4:4. AV1 has Main (4:2:0, 8 and 10 bits), High (4:4:4) and Professional
(4:2:2, 12 bits). VP9 has profiles 0 (8 bits, 4:2:0), 1 (4:4:4), 2 (10 and 12 bits, 4:2:0) and 3.

## Measured comparison

`lab/tests/codecs.sh` encodes the same 90 frames (1280×720, 30 fps, 332 Mbit/s before compression) with two threads. PSNR and SSIM
compare with the source; `inf` and 1.0 prove that a codec is lossless.

| Encoder and settings | Mbit/s | Ratio | Frames/s | PSNR (dB) | SSIM |
|---|--:|--:|--:|--:|--:|
| AV1, SVT preset 8 crf 35 | 2.58 | 128:1 | 57 | 40.17 | 0.9508 |
| H.264, x264 veryfast crf 23 | 2.75 | 121:1 | 157 | 39.77 | 0.9503 |
| H.265, x265 medium crf 26 | 2.22 | 150:1 | 25 | 39.39 | 0.9494 |
| AV1, SVT preset 11 crf 35 | 3.62 | 92:1 | 33 | 38.81 | 0.9462 |
| H.264, x264 slow crf 23 | 3.14 | 106:1 | 64 | 40.69 | 0.9509 |
| H.264, zerolatency crf 23 | 3.96 | 84:1 | 320 | 40.36 | 0.9504 |
| VP8, 4 Mbit/s | 4.03 | 82:1 | 37 | 37.98 | 0.9452 |
| VP9, crf 33 cpu-used 5 | 4.51 | 74:1 | 114 | 41.04 | 0.9523 |
| MPEG-4 Part 2, q 5 | 6.53 | 51:1 | 436 | 41.11 | 0.9515 |
| MPEG-2, q 5 | 7.33 | 45:1 | 534 | 41.50 | 0.9517 |
| Motion-JPEG, q 4 | 13.09 | 25:1 | 506 | 41.85 | 0.9549 |
| DNxHR HQ | 97.32 | 3:1 | 67 | 45.20 | 0.9852 |
| ProRes 422 HQ | 115.74 | 3:1 | 44 | 44.16 | 0.9882 |
| H.264 lossless, qp 0 | 132.36 | 3:1 | 62 | inf | 1.0000 |
| FFV1 (lossless) | 136.98 | 2:1 | 87 | inf | 1.0000 |

How to read this table:

- The clip is **synthetic** (moving test pattern with noise). A natural picture gives other ratios. Measure with your own content.
- The settings do not have the same quality, so do not rank the codecs from one line. Compare the lines with a close SSIM.
- The tests ran in parallel on a shared computer: speeds are only an order of magnitude.
- Speed includes the start of the program, which is important for 90 frames.

What remains true: Motion-JPEG costs four to five times the bitrate of H.264 for a similar SSIM on this clip; intra codecs for production
need about 100 Mbit/s; lossless codecs gain only a factor of 2 to 3 on a noisy picture; and x265 `medium` is several times slower than x264.

For a serious comparison, encode at several bitrates, compute **VMAF** as well, and compare the curves (BD-rate):

```sh
ffmpeg -i encoded.mp4 -i source.y4m -lavfi "[0:v]settb=1/30,setpts=N[a];[1:v]settb=1/30,setpts=N[b];[a][b]libvmaf" -f null -
```

The `setpts` filters are necessary. Without them, the rounded timestamps of some containers shifted the frames in our first measurement, and
lossless files had a PSNR of 29 dB.

## Choose a codec

| Need | First choice | Alternative |
|---|---|---|
| Works everywhere | H.264 High, 8 bits, 4:2:0, in MP4 | |
| Video call, WebRTC | VP8 or H.264 Constrained Baseline | VP9, AV1 with SVC |
| Screen sharing with text | AV1 with screen content tools | VP9; H.264 4:4:4 between your own programs |
| Web streaming at scale | AV1, with H.264 as a fallback | VP9, HEVC |
| 4K HDR file | HEVC Main 10 | AV1 10 bits |
| Security camera | H.265 or H.264, long GOP | |
| Lowest latency on a cable | JPEG XS, raw | H.264 `zerolatency`, intra refresh |
| Editing | ProRes 422, DNxHR | |
| Archive | FFV1 in Matroska | JPEG 2000 |
| Virtual camera | No codec: I420 | Motion-JPEG |

### Typical bitrates

| Resolution, rate | H.264 | HEVC, VP9 | AV1 |
|---|---|---|---|
| 640×360, 30 fps, call | 0.5–0.8 Mbit/s | 0.3–0.6 | 0.25–0.5 |
| 1280×720, 30 fps, call | 1.5–2.5 | 1–1.8 | 0.8–1.5 |
| 1920×1080, 30 fps, streaming | 4–6 | 2.5–4 | 2–3 |
| 3840×2160, 60 fps, streaming | 35–50 | 20–30 | 15–25 |

These are usual starting points, not measurements of this book.

### Licenses

H.264, HEVC and VVC are covered by patent pools. VP8, VP9, AV1 and AV2 are published for use without royalties by their authors; some third
parties make claims. Distributions therefore ship limited FFmpeg packages (Fedora: `ffmpeg-free`; openSUSE and Fedora: Mesa without
H.264 and HEVC in VA-API). A missing decoder on a new installation is often a package question, not a driver bug.

## Codecs in browsers and WebRTC

| Codec | WebRTC status | Comment |
|---|---|---|
| VP8 | Mandatory for browsers (RFC 7742) | Safest choice |
| H.264 Constrained Baseline | Mandatory for browsers (RFC 7742) | Often a hardware encoder |
| VP9 | Chrome and Firefox | Scalable layers |
| AV1 | Chrome 113 and later; Firefox 136 and later according to MDN | Sources disagree about the conditions in Firefox: test |
| H.265 | Optional; Chrome supports it when the hardware does | No guarantee of a common codec |

Ask the browser instead of guessing: `RTCRtpSender.getCapabilities('video')`, `VideoEncoder.isConfigSupported()`,
`navigator.mediaCapabilities.encodingInfo()`.

## Hardware codecs on Linux

| Hardware | API | Common encoders |
|---|---|---|
| Intel (Quick Sync) | VA-API, oneVPL, Vulkan Video | H.264, HEVC; VP9 from Ice Lake; AV1 from Arc and Meteor Lake |
| AMD (VCN) | VA-API, Vulkan Video | H.264, HEVC; AV1 from RDNA 3 |
| NVIDIA | NVENC, Vulkan Video | H.264, HEVC; AV1 from the RTX 40 series |
| SoCs | V4L2 stateful or stateless | H.264, HEVC |

```sh
vainfo | grep -E 'EncSlice|VLD'                                     # encode, decode
ffmpeg -vaapi_device /dev/dri/renderD128 -i in.mp4 -vf format=nv12,hwupload -c:v h264_vaapi -qp 24 out.mp4
ffmpeg -i in.mp4 -c:v h264_nvenc -preset p5 -cq 23 out.mp4
```

A hardware encoder needs 10 to 30 % more bits than a good software encoder at the same quality, but it leaves the CPU free. These commands
need the hardware and were not run in the lab.

## Bitstreams and containers

| H.264 stream format | Separation of the NAL units | Used in |
|---|---|---|
| Annex B | Start codes `00 00 00 01` | MPEG-TS, V4L2, raw `.h264` files |
| AVCC | Length before each unit; SPS and PPS in the header | MP4, Matroska |

A decoder that shows nothing often has the wrong format, or has not received SPS and PPS. FFmpeg converts with
`-bsf:v h264_mp4toannexb`; GStreamer with `h264parse`.

| Container | Codecs | Live | Note |
|---|---|---|---|
| MP4 (ISOBMFF), CMAF | H.264, HEVC, AV1, VP9 | Fragmented only | `-movflags +faststart` for the web |
| Matroska, WebM | Almost all; WebM: VP8, VP9, AV1 | Yes | Survives a crash |
| MPEG-TS | MPEG-2, H.264, HEVC | Yes | Broadcast, SRT, HLS |
| MOV | ProRes, DNx | No | Editing |
| MXF | Professional codecs | Partly | Broadcast |
| AVI | Old codecs | No | No B pictures or variable rate: avoid |
| Y4M | Raw YUV with a header | Yes, in a pipe | Tests |

| Protocol | Latency | Use |
|---|---|---|
| WebRTC | 0.1–0.5 s | Calls |
| RTP, RTSP | 0.1–2 s | IP cameras |
| SRT, RIST | 0.2–2 s | Contribution over the Internet |
| Low-Latency HLS, DASH | 2–6 s | Large audience |
| HLS, DASH | 6–30 s | Large audience |

## Inspect

```sh
ffprobe -v error -select_streams v -show_entries \
  stream=codec_name,profile,level,width,height,pix_fmt,r_frame_rate,field_order,color_space,color_range \
  -of default=nw=1 file.mp4
ffprobe -select_streams v -show_frames -show_entries frame=pict_type,key_frame,pkt_size -of csv file.mp4 | head
mediainfo file.mp4
ffmpeg -hide_banner -pix_fmts; ffmpeg -hide_banner -codecs; ffmpeg -hide_banner -h encoder=libx264
gst-discoverer-1.0 -v file.mp4
```
