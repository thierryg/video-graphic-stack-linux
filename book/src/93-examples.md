# Annex D. Index of the examples {#examples .unnumbered}

| Topic | C | C++23 | Go | Rust | Python 3 | Node.js | Shell |
|---|---|---|---|---|---|---|---|
| List cameras | `v4l2-enum.c` | `v4l2-list.cpp` | `v4l2list` | `v4l2-list.rs` | `v4l2.py list` | `cameras.mjs` | `camera-inventory.sh` |
| Capture | `v4l2-capture.c` | `v4l2-luma.cpp` | | | | | |
| Feed a virtual camera | `vcam-feed.c` | | `vcamfeed` | `vcam-feed.rs` | `v4l2.py feed` | `vcam-feed.mjs` | `vcam-pipelines.sh` |
| Manage v4l2loopback | `loopctl.c` | `loopctl.cpp` | `loopctl` | `loopctl.rs` | `loopctl.py` | `loopctl.mjs` | `vcam.sh` |
| Feed on demand | `vcam-ondemand.c` | | | | | | |
| Filter frames | | | | | `vcam-filter.py` | | |
| libVLC | `vlc-play.c`, `vlc-to-vcam.c` | | | | `vlc_snapshot.py` | | |
| List outputs | `drm-enum.c`, `xcb-outputs.c` | `drm-outputs.cpp`, `qt-screens.cpp` | `drmlist` | `drm-outputs.rs` | `hwinventory.py` | `displays.mjs` | `display-inventory.sh` |
| EDID | `edid-dump.c` | | | | | | |
| KMS, GBM, EGL | `kms-atomic.c`, `gbm-egl.c` | | | | | | |
| Wayland, GTK | `wl-shm-window.c`, `gtk4-monitors.c` | | | | | | |
| Camera to OpenGL | `gl-camera.c` | | | | | `webgl.html`, `webgl-test.mjs` | |
| GPU computing | `examples/gpu/` | | | | | `webgpu.html` | |
| Software ISP | `isp.c` | | | | | | |
| LCD timings, firmware | | | | | `panel_timing.py`, `mipi_dbi_firmware.py` | | |
| Legacy KMS | `kms-legacy.c` | | | | | | |
| Rasterization | `raster.c` | | | | | | |
| Formats, resolutions | | | | | `formats.py`, `resolutions.py` | | |
| Browser test | | | | | | `browser-camera-test.mjs` | |
| Complete inventory | | | | | `hwinventory.py` | | `hw-inventory.sh` |

| Kernel module | Subject |
|---|---|
| `vcam_min.c` | Virtual capture device with videobuf2 |
| `usbcam_min.c`, `usbcam-gadget.c` | USB webcam driver and its emulated camera |
| `vdisp_min.c` | DRM/KMS driver for a new output |
| `panel_min.c` | MIPI DSI panel |

## Build {.unnumbered}

```sh
make -C examples/c && make -C examples/cpp          # C, C++23 (GCC 14 or later)
cd examples/go && go build -o bin/ ./...
cd examples/rust && cargo build --release
make -C examples/nodejs/native                      # native module of loopctl.mjs
make -C examples/kernel                             # modules; load them only in a virtual machine
lab/run.sh build && lab/tests/run-all.sh            # everything, in the container and the virtual machine
```

## Go examples {.unnumbered}

<!-- include-code: go examples/go/v4l2/v4l2.go -->
<!-- include-code: go examples/go/cmd/vcamfeed/main.go -->

## Rust examples {.unnumbered}

<!-- include-code: rust examples/rust/src/lib.rs -->
<!-- include-code: rust examples/rust/src/bin/vcam-feed.rs -->

## C++23, Node.js, Python and shell {.unnumbered}

<!-- include-code: cpp examples/cpp/v4l2-list.cpp -->
<!-- include-code: javascript examples/nodejs/vcam-feed.mjs -->
<!-- include-code: python examples/python/resolutions.py -->
<!-- include-code: bash examples/shell/vcam.sh -->
<!-- include-code: bash examples/shell/vcam-pipelines.sh -->
