# libVLC: embed a media player {#libvlc}

libVLC is the engine of VLC as a C library. An application gets a complete player: network
protocols, demuxers, decoders with hardware acceleration, subtitles, audio and video outputs.
This chapter covers version 3.0 (3.0.24, September 2026). Version 4 is in development and
changes several functions.

## Architecture

![libVLC and the modules of VLC](img/libvlc-arch.svg)

| Library | Content | License |
|---|---|---|
| `libvlc.so.5` | Stable public API | LGPL 2.1+ |
| `libvlccore.so.9` | Engine, private API for modules | LGPL 2.1+ |
| `/usr/lib/x86_64-linux-gnu/vlc/plugins/` | Several hundred modules | LGPL or GPL, for each module |

VLC builds a chain for each media: *access* → *stream filter* → *demux* → *packetizer* →
*decoder* → *filters* → *output*. Each step is a module; VLC chooses the one with the highest
score that accepts the data. `vlc -p v4l2` shows the options of a module.

**Packages.** Without plug-ins, `libvlc_new()` returns `NULL`. On Debian, install `libvlc-dev`,
`vlc-plugin-base` and `vlc-plugin-video-output`. If you ship your own copy, set the variable
`VLC_PLUGIN_PATH`.

**License.** The library is LGPL, but some modules and codecs are GPL. Check the modules that you
distribute.

## Objects

| Object | Role | Created by |
|---|---|---|
| `libvlc_instance_t` | Engine and global options; one per process | `libvlc_new()` |
| `libvlc_media_t` | Description of a source, with its options | `libvlc_media_new_path()`, `_location()`, `_callbacks()`, `_fd()` |
| `libvlc_media_player_t` | Plays one media at a time | `libvlc_media_player_new()` |
| `libvlc_media_list_player_t` | Playlist | `libvlc_media_list_player_new()` |
| `libvlc_event_manager_t` | Events of an object | `libvlc_media_player_event_manager()` |
| `libvlc_renderer_discoverer_t` | Chromecast and others | |

The objects are reference-counted: a `_release()` for each `_new()` or `_retain()`. The player
keeps its own reference to the media.

### MRL and options

A media is a *media resource locator*: `file:///a.mkv`, `rtsp://host/stream`,
`v4l2:///dev/video0`, `screen://`, `dvb://`, `http://`.

| Level | Syntax | Given to |
|---|---|---|
| Global | `--no-audio` | `libvlc_new()` |
| Media | `:network-caching=200` | `libvlc_media_add_option()` |

The two syntaxes are not interchangeable. An unknown global option makes `libvlc_new()` fail.

| Option | Effect |
|---|---|
| `:network-caching=N`, `:live-caching=N`, `:file-caching=N` | Buffer in ms. The largest part of the latency |
| `:v4l2-width`, `:v4l2-height`, `:v4l2-fps`, `:v4l2-chroma=MJPG` | Format of a camera |
| `:rtsp-tcp` | RTP inside the RTSP connection |
| `:avcodec-hw=none` or `any` | Hardware decoding |
| `:start-time=N`, `:input-repeat=N` | Position, loops |
| `:sout=#...` | Stream output chain |
| `--vout=...`, `--aout=...` | Output modules; `vdummy` and `adummy` for tests |

## Threads and events

libVLC runs in its own threads. Callbacks and events arrive in these threads.

- Do not touch widgets in an event handler. Send a message to the main loop: `g_idle_add()`,
  `QMetaObject::invokeMethod()`.
- **Do not call `libvlc_media_player_stop()` or `_release()` in a handler.** In version 3, `stop()`
  waits for the thread that runs your handler: deadlock.
- `libvlc_media_player_play()` returns before the first image. Wait for the event `Playing` or
  `Vout`. A failure to open is the event `EncounteredError`, not a return value.
- `EndReached` requires a `stop()` from another thread before you can play again.

| Event | Meaning |
|---|---|
| `MediaPlayerOpening`, `Buffering`, `Playing`, `Paused`, `Stopped` | State |
| `MediaPlayerEndReached`, `EncounteredError` | End |
| `MediaPlayerTimeChanged`, `PositionChanged`, `LengthChanged` | Position |
| `MediaPlayerVout` | Number of video outputs changed |
| `MediaParsedChanged` | Result of `libvlc_media_parse_with_options()` |

## Example: a player with events and statistics

<!-- include-code: c examples/c/vlc-play.c -->

## Where the picture goes

| Method | Function | Use |
|---|---|---|
| VLC window | None | Tests |
| Window of the application, X11 | `libvlc_media_player_set_xwindow(mp, xid)` | GTK, Qt, on X11 or Xwayland |
| Memory | `libvlc_video_set_callbacks()` | Image processing, virtual camera |
| OpenGL texture | `libvlc_video_set_output_callbacks()` | Version 4 only |

libVLC 3 has no public function that puts video in a *Wayland* surface of the application. Three
solutions: run the application on Xwayland (`GDK_BACKEND=x11`, `QT_QPA_PLATFORM=xcb`), render to
memory, or use version 4.

### Rendering to memory

![Callbacks of the memory output](img/libvlc-vmem.svg)

- `lock()` returns the address where VLC writes. `unlock()` says that the pixels are ready.
  `display()` says that it is **time** to show them. VLC decodes in advance, so use the picture
  in `display()`.
- `set_format()` fixes the format; VLC converts and scales. `set_format_callbacks()` lets you
  accept the native size.
- The names of the formats are those of VLC: `RV32` (BGRX), `RV24`, `I420`, `NV12`, `YUY2`.
- Align the buffer to 32 bytes. VLC writes with SIMD instructions.
- This path copies each frame and disables direct display of hardware-decoded frames.

## Example: libVLC to a virtual camera

The program plays any media and writes the pictures to v4l2loopback. The clock of VLC gives the
rhythm, so the camera has the frame rate of the source, without `-re` or a timer.

<!-- include-code: c examples/c/vlc-to-vcam.c -->

Result in the lab, with a 25 fps clip. All 125 frames of the 5-second clip arrived, and the
reader measured 25.00 fps:

<!-- include-code: text results/vlc.txt -->

## Example: Python without a dependency

The package `python-vlc` is a generated binding of the complete API. The next program calls the
library directly with `ctypes`, and shows the usual error: without `restype`, Python truncates
the 64-bit pointers.

<!-- include-code: python examples/python/vlc_snapshot.py -->

## Other bindings

| Language | Binding |
|---|---|
| C++ | libvlcpp (header only) |
| Python | python-vlc |
| .NET | LibVLCSharp |
| Java | vlcj |
| Go | libvlc-go |
| Rust | vlc-rs |
| Android, iOS | libvlc-android, VLCKit |

## Record and stream

The *stream output* works like a second VLC in the same process:

```c
libvlc_media_add_option(m, ":sout=#transcode{vcodec=h264,vb=2000,acodec=none}"
                           ":duplicate{dst=display,dst=std{access=file,mux=mp4,dst=out.mp4}}");
libvlc_media_add_option(m, ":sout-keep");
```

```sh
cvlc v4l2:///dev/video0 :v4l2-chroma=MJPG \
     --sout '#transcode{vcodec=h264,vb=2000}:rtp{sdp=rtsp://:8554/cam}'
vlc -vv rtsp://localhost:8554/cam          # -vv: log of the selected modules
```

VLC has no V4L2 *output* module. To feed a virtual camera from the VLC command line, send RTP to
FFmpeg or GStreamer (the pipeline `rtp` of Chapter 19), or use `vlc-to-vcam`.

## Choose between libVLC, libmpv, GStreamer and FFmpeg

| Criterion | libVLC | libmpv | GStreamer | libavcodec, libavformat |
|---|---|---|---|---|
| Level | Player | Player | Pipeline | Codecs and containers |
| Embedding in OpenGL | Version 4 | Yes, render API | Yes | You write it |
| Access to frames | Callbacks (copy) | Software render API | `appsink`, dma-buf | Direct |
| Streaming output | Yes | No | Yes | Yes |
| Latency control | Caching options | Options | Complete | Complete |

## Debug

- `libvlc_log_set()` receives the logs; `--verbose=2` prints them.
- `libvlc_errmsg()` gives the last error of the thread.
- `libvlc_media_get_stats()` gives the decoded, displayed and lost pictures.
- `VLC_PLUGIN_PATH=... vlc --reset-plugins-cache` after a change of the plug-ins.
- VLC refuses to run as root; the library does not check it.
