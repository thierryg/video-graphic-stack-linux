# Toolkits {#toolkits}

A toolkit turns events into widgets, and widgets into buffers. It hides X11 and Wayland.

| Layer | GTK 4 | Qt 6 |
|---|---|---|
| Widgets | GTK, libadwaita | Qt Widgets, Qt Quick (QML) |
| Scene | GSK render nodes | Scene graph (QSG) |
| Rendering | GSK renderers: Vulkan, `ngl`, Cairo | RHI: Vulkan, OpenGL, software; QPainter |
| Text | Pango, HarfBuzz | Own engine, HarfBuzz |
| Window system | GDK backends: Wayland, X11, Broadway | QPA plug-ins: `wayland`, `xcb`, `eglfs`, `linuxfb`, `offscreen` |
| Object model | GObject, introspection for bindings | QObject, signals and slots, moc |
| Event loop | GMainLoop | QEventLoop (can use GLib) |
| License | LGPL 2.1+ | LGPL 3, GPL, commercial |

## GTK

GTK (1996, for GIMP) is written in C. GTK 4 builds a tree of *render nodes* for each frame and
gives it to the GPU. It can pass a video dma-buf directly to a Wayland subsurface
(`GtkGraphicsOffload`), so the compositor can use a hardware plane. The X11 backend is
deprecated and is planned to disappear in GTK 5.

```sh
GDK_BACKEND=x11 gtk4-demo            # force a backend
GSK_RENDERER=cairo gtk4-demo         # vulkan, ngl, cairo
GDK_DEBUG=help gtk4-demo; GTK_DEBUG=interactive gtk4-demo    # inspector
```

<!-- include-code: c examples/c/gtk4-monitors.c -->

## Qt

Qt (1995) is written in C++. *Qt Quick* renders QML through the RHI layer; *Qt Widgets* uses the
CPU painter. For devices, `eglfs` drives KMS directly, and *Qt Wayland Compositor* builds a
compositor in QML.

```sh
QT_QPA_PLATFORM=wayland ./app         # xcb, eglfs, linuxfb, offscreen, vnc
QT_LOGGING_RULES="qt.qpa.*=true" ./app
QSG_INFO=1 QSG_RHI_BACKEND=vulkan ./app
```

<!-- include-code: cpp examples/cpp/qt-screens.cpp -->

## Others

| Toolkit | Language | Note |
|---|---|---|
| SDL 3 | C | Window, GPU API, input, audio, camera; Wayland by default |
| GLFW, winit | C, Rust | Only a window and a context |
| EFL (Enlightenment) | C | Retained scene (Evas); used by Tizen |
| wxWidgets | C++ | Uses native widgets: GTK on Linux |
| FLTK | C++ | Very small; Wayland since 1.4 |
| Tk | C, Tcl | X11 |
| Motif | C | X11, historical; CDE |
| Dear ImGui | C++ | Immediate mode, tools |
| Slint, iced, egui | Rust | iced is the base of COSMIC |
| Flutter | Dart | Own renderer, GTK shell on Linux |
| Electron | JavaScript | Chromium; `--ozone-platform-hint=auto` |
| LVGL | C | Microcontrollers and small Linux devices |
| JavaFX, Swing | Java | X11; Wayland support in development |

## Do not render video as a widget

For a player or a camera view, give the frames as dma-bufs to a subsurface (Wayland), or use
the video sink of the framework (`gtk4paintablesink`, `qml6glsink`, `waylandsink`). A copy of
each frame through a widget costs a color conversion and an upload.
