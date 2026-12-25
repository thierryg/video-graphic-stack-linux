# Drawing and pixel operations {#drawing}

GPUs, display controllers and libraries such as pixman, Cairo or Skia all perform the
operations of this chapter. `examples/c/raster.c` implements them in under 300 lines, without
dependencies.

![Output of `raster.c`: gradients, lines, circles, curves, blending, scaling, blur and dithering](img/raster.png)

## Access to pixels

Write lines from left to right, in the order of memory. A loop over `x` inside a loop over
`y` uses the CPU cache; the opposite order can be ten times slower on a large image.

Framebuffers in video memory are often mapped *write-combined*: sequential writes are fast
and reads are very slow. Compose in ordinary memory, then copy once.

## Rasterization

| Shape | Method |
|---|---|
| Rectangle | Clip to the surface, then fill each line |
| Linear gradient | Interpolate the color along x or y; dither to hide the bands |
| Disk | Test `dx² + dy² ≤ r²`, or compute the half-width of each line |
| Line | Bresenham: integers only, one error accumulator |
| Circle | Midpoint algorithm: one octant, seven symmetries |
| Bézier curve | De Casteljau subdivision until the segment is flat |
| Triangle | Edge functions: the sign tells the side, the value gives barycentric coordinates |

A GPU rasterizes only triangles, lines and points. It evaluates edge functions on tiles of
pixels in parallel, then runs a fragment shader for each covered sample.

**Anti-aliasing** replaces the yes-or-no coverage of a pixel by a fraction. For a disk, the
coverage is approximately `clamp(r + 0.5 − distance, 0, 1)`.

### Lines and sub-pixel precision

A line is `y = y0 + (x − x0) · (y1 − y0) / (x1 − x0)`. Iterate along the axis with the **largest** span; along the other axis, the line has holes.
Bresenham does it with integers. **Xiaolin Wu's** algorithm lights the two nearest pixels in proportion to the distance, for a smooth line. The other
general method is *supersampling*: draw larger, then reduce with a filter. Fonts can use the three stripes of an LCD pixel as three
horizontal samples (*subpixel rendering*). This fails on a rotated screen, and on OLED panels with another arrangement.

### Polar coordinates and parametric curves

A circle is `x = xc + r cos φ`, `y = yc + r sin φ`, for φ from 0 to 2π. More generally, a parametric curve gives x and y as functions of one
parameter. To draw it, sample the parameter, compute the points and join them with lines.

| Curve | x(φ) | y(φ) |
|---|---|---|
| Ellipse | a cos φ | b sin φ |
| Lissajous | A sin(aφ + δ) | B sin(bφ) |
| Rose | cos(kφ) cos φ | cos(kφ) sin φ |
| Cycloid | r (φ − sin φ) | r (1 − cos φ) |
| Hypotrochoid (spirograph) | (R − r) cos φ + d cos((R − r)φ / r) | (R − r) sin φ − d sin((R − r)φ / r) |

A radial gradient uses the same distance as a disk: `t = √((x − xc)² + (y − yc)²) / r`, then `color = start + t · (stop − start)` for each channel.

## Blit

A *blit* (bit block transfer) copies a rectangle between surfaces. Clip source and
destination together. When both rectangles are in the same surface and overlap, choose the
copy direction, as `memmove()` does.

## Alpha blending

Alpha is the opacity of a pixel. The Porter–Duff *over* operator puts source S on
destination D:

```text
straight alpha:       C = Cs × αs + Cd × (1 − αs)
premultiplied alpha:  C = Cs + Cd × (1 − αs)          α = αs + αd × (1 − αs)
```

Wayland, Cairo and KMS use **premultiplied** alpha by default. It needs one multiplication
less, and it filters correctly: a transparent pixel is black and adds nothing. If straight
data is interpreted as premultiplied, edges get a bright fringe.

| Operator | Result | Example |
|---|---|---|
| Clear | 0 | Erase |
| Source | S | Copy with alpha |
| Over | S + D(1 − αs) | Windows, cursors |
| In | S × αd | Mask |
| Out | S(1 − αd) | Hole |
| Atop | S × αd + D(1 − αs) | Shading on an object |
| Xor | S(1 − αd) + D(1 − αs) | |

**Color keying** is the ancestor of alpha: one color means "transparent". Video overlays of
the 2000s used it, and a green screen is its photographic version (a distance in the CbCr
plane, with a soft threshold).

## Scaling

| Filter | Samples | Use |
|---|---|---|
| Nearest | 1 | Integer factors, pixel art |
| Bilinear | 2×2 | Standard GPU filter; blurred when enlarged |
| Bicubic | 4×4 | Better detail; can overshoot |
| Lanczos-3 | 6×6 | High quality, ringing near edges |
| Area average | All covered pixels | The right choice for reduction |

Bilinear filtering below half the size skips pixels and creates aliasing. Reduce in steps
of two, use mipmaps, or use an area filter.

## Convolution and blur

A convolution replaces a pixel by a weighted sum of its neighbors. A Gaussian blur of radius
r needs (2r + 1)² products per pixel. It is *separable*: a horizontal pass and then a
vertical pass need only 2(2r + 1). Compositors use *dual Kawase* blur: scale down, then up,
with a few samples per pass.

The formula is `g(x, y) = Σ Σ ω(s, t) · f(x − s, y − t)`, where the *kernel* ω has an odd number of rows and columns. Its center has the
weight of the current pixel.

| Kernel 3×3 | Weights | Effect |
|---|---|---|
| Box blur | 1/9 · [1 1 1; 1 1 1; 1 1 1] | Fast, rough. Repeated passes approach a Gaussian (central limit theorem) |
| Gaussian blur | 1/16 · [1 2 1; 2 4 2; 1 2 1] | Smooth low-pass filter |
| Sharpen | [0 −1 0; −1 5 −1; 0 −1 0] | Amplifies details and noise |
| Horizontal gradient (Sobel) | [−1 0 1; −2 0 2; −1 0 1] | Detects vertical edges |

## Dithering

Reduction from 8 to 5 bits per component makes visible bands. Dithering adds a small
pattern before the reduction. *Ordered* dithering uses a Bayer matrix and works in parallel.
*Error diffusion* (Floyd–Steinberg) looks better but each pixel depends on the previous
ones. Display controllers do it in hardware for 6-bit panels.

## Libraries

| Library | Role |
|---|---|
| pixman | Software composition with SIMD; X server, Cairo, Weston, wlroots |
| Cairo | 2D vector API; GTK 3, Pango |
| Skia | 2D engine of Chrome, Android, Firefox and LibreOffice; CPU and GPU |
| Pango, HarfBuzz, FreeType | Layout, shaping and rasterization of text |
| libplacebo | Video scaling, color management and tone mapping on the GPU |
| libyuv, swscale, zimg | Conversion and scaling of video frames |

<!-- include-code: c examples/c/raster.c -->
