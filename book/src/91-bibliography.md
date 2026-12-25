# Annex B. Bibliography {#bibliography .unnumbered}

Web pages were consulted in December 2026.

## Main source {.unnumbered}

1. Bootlin, *Understanding the Linux Graphics Stack*, training slides, 2004–2026, CC BY-SA 3.0. <https://bootlin.com/training/graphics/>, sources: <https://github.com/bootlin/training-materials/>

## Kernel {.unnumbered}

2. *GPU Driver Developer's Guide*. <https://docs.kernel.org/gpu/>
3. *Media subsystem: user API and driver API*. <https://docs.kernel.org/userspace-api/media/>, <https://docs.kernel.org/driver-api/media/>
4. *Buffer Sharing and Synchronization (dma-buf)*. <https://docs.kernel.org/driver-api/dma-buf.html>
5. *Linux USB API* and *FunctionFS*. <https://docs.kernel.org/driver-api/usb/>, <https://docs.kernel.org/usb/functionfs.html>
6. Linux 7.3 sources of `drivers/media/usb/uvc/`. <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/>
7. Linux kernel releases. <https://www.kernel.org/>
8. J. Corbet, A. Rubini, G. Kroah-Hartman, *Linux Device Drivers*, 3rd edition, O'Reilly, 2005. <https://lwn.net/Kernel/LDD3/>

## v4l2loopback and virtual cameras {.unnumbered}

9. v4l2loopback, source code version 0.15.3 and documentation. <https://github.com/v4l2loopback/v4l2loopback>
   Correction of `max_buffers`: <https://github.com/v4l2loopback/v4l2loopback/commit/2d85b8bb7d>
10. Chromium, `video_capture_device_factory_v4l2.cc` and `v4l2_capture_delegate.cc`. <https://source.chromium.org/>
11. Mozilla bug 2007675, virtual cameras with PipeWire. <https://bugzilla.mozilla.org/show_bug.cgi?id=2007675>
12. Red Hat bug 2412269. <https://bugzilla.redhat.com/show_bug.cgi?id=2412269>
13. OBS Studio. <https://obsproject.com/>

## Display servers and desktops {.unnumbered}

14. X.Org Foundation. <https://www.x.org/>
15. *The Wayland Protocol*, D. DeVault. <https://wayland-book.com/>
16. Wayland and its protocols. <https://wayland.freedesktop.org/>, <https://wayland.app/>
17. wlroots. <https://gitlab.freedesktop.org/wlroots/wlroots>
18. DirectFB2. <https://github.com/directfb2>
19. GNOME release notes. <https://release.gnome.org/>; KDE announcements. <https://kde.org/announcements/>; Xfce. <https://www.xfce.org/>; LXQt. <https://lxqt-project.org/>
20. XDG Desktop Portal. <https://flatpak.github.io/xdg-desktop-portal/>

## Rendering {.unnumbered}

21. The Mesa 3D Graphics Library. <https://docs.mesa3d.org/>
22. Khronos: OpenGL, EGL, Vulkan specifications. <https://registry.khronos.org/>
23. F. Giesen, *A trip through the Graphics Pipeline*, 2011. <https://fgiesen.wordpress.com/2011/07/09/a-trip-through-the-graphics-pipeline-2011-index/>
24. T. Porter, T. Duff, "Compositing Digital Images", *SIGGRAPH*, 1984.
25. J. Bresenham, "Algorithm for computer control of a digital plotter", *IBM Systems Journal*, 1965.

## Multimedia {.unnumbered}

26. libVLC 3.0 API documentation. <https://videolan.videolan.me/vlc-3.0/group__libvlc.html>
27. libcamera. <https://libcamera.org/>
28. PipeWire. <https://docs.pipewire.org/>
29. GStreamer. <https://gstreamer.freedesktop.org/documentation/>
30. FFmpeg. <https://ffmpeg.org/documentation.html>; FFmpeg 8.0, reported by LWN. <https://lwn.net/Articles/1034813>

## Formats and codecs {.unnumbered}

31. ITU-R BT.601, BT.709, BT.2020, BT.2100. <https://www.itu.int/rec/R-REC-BT/>
32. ITU-T H.264, H.265, H.266. <https://www.itu.int/rec/T-REC-H/>
33. *AV1 Bitstream & Decoding Process Specification*. <https://aomedia.org/>
34. Alliance for Open Media, "AV2: What the Final Specification Means for Implementers", 2026. <https://aomedia.org/blog%20posts/AV2-What-the-Final-Specification-Means-for-Implementers/>
35. Fora Soft, "AV2 Codec 2026: Status, Hardware Support" (dates of the specification and of dav2d). <https://www.forasoft.com/learn/video-encoding/articles/av2-what-to-expect-2026-2031>
36. RFC 7742, *WebRTC Video Processing and Codec Requirements*, 2016. <https://www.rfc-editor.org/rfc/rfc7742>
37. MDN, *Codecs used by WebRTC*. <https://developer.mozilla.org/en-US/docs/Web/Media/Guides/Formats/WebRTC_codecs>
38. RFC 9043, *FFV1 Video Coding Format*, 2021. <https://www.rfc-editor.org/rfc/rfc9043>
39. USB-IF, *USB Device Class Definition for Video Devices*, 1.5. <https://www.usb.org/document-library/video-class-v15-document-set>
40. VESA: EDID, DisplayID, DMT, CVT, DisplayPort. <https://vesa.org/vesa-standards/>
41. C. Poynton, *Digital Video and HD: Algorithms and Interfaces*, 2nd edition, Morgan Kaufmann, 2012.
42. I. Richardson, *The H.264 Advanced Video Compression Standard*, 2nd edition, Wiley, 2010.

## Figure {.unnumbered}

43. Jedi787plus, *Vector Video Standards8*, Wikimedia Commons, GNU FDL. <https://commons.wikimedia.org/wiki/File:Vector_Video_Standards8.svg>

## LCD, OpenGL and GPU computing

44. Linux 6.12, `drivers/gpu/drm/tiny/panel-mipi-dbi.c` and its device tree binding. <https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/tiny>
45. *DRM panel helpers*. <https://docs.kernel.org/gpu/drm-kms-helpers.html>
46. Khronos, WebGL specifications. <https://registry.khronos.org/webgl/>
47. W3C, *WebGPU*. <https://www.w3.org/TR/webgpu/>
48. GPU for the Web, implementation status. <https://github.com/gpuweb/gpuweb/wiki/Implementation-Status>
49. Chrome for Developers, "What's New in WebGPU (Chrome 144)", 2026. <https://developer.chrome.com/blog/new-in-webgpu-144>
50. Khronos, "OpenCL 3.1 is here", 2026. <https://www.khronos.org/news/permalink/opencl-3.1-is-here>
51. NVIDIA, *CUDA Toolkit release notes*. <https://docs.nvidia.com/cuda/cuda-toolkit-release-notes/index.html>
52. AMD, *ROCm release notes*. <https://rocm.docs.amd.com/en/docs-10.2.0/about/release-notes.html>
53. Phoronix, "Rusticl Had A Great Year For Rust OpenCL In Mesa", 2026. <https://phoronix.com/news/Rusticl-2026>
54. Khronos, *SYCL 2020 specification*. <https://registry.khronos.org/SYCL/>
