#!/bin/sh
# In the container (no VM): Wayland, X11, GTK, Qt and raster examples on
# headless display servers.
cd /work || exit 1
make -s -C examples/c bin/wl-shm-window bin/xcb-outputs bin/raster bin/gtk4-monitors
make -s -C examples/cpp bin/qt-screens
export XDG_RUNTIME_DIR=/tmp/xdg LIBGL_ALWAYS_SOFTWARE=1; mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
weston --backend=headless --socket=wl-test --width=1280 --height=720 --idle-time=0 >/tmp/weston.log 2>&1 &
Xvfb :7 -screen 0 1920x1080x24 >/dev/null 2>&1 &
sleep 2
exec >results/display.txt 2>&1
run() { echo "\$ $*"; timeout 15 "$@" 2>&1 | grep -v -e dconf -e '^$' | head -n "${MAX:-40}"; echo; }
export WAYLAND_DISPLAY=wl-test DEMO_QUIT=1
run examples/c/bin/wl-shm-window 60
MAX=50 run wayland-info
echo '$ WAYLAND_DEBUG=1 wl-shm-window 1'; WAYLAND_DEBUG=1 timeout 5 examples/c/bin/wl-shm-window 1 2>&1 | grep -v ^global | grep -E 'registry#|xdg|surface|callback|shm' | grep -v 'global(' | head -n 40; echo
GDK_BACKEND=wayland run examples/c/bin/gtk4-monitors
QT_QPA_PLATFORM=offscreen run examples/cpp/bin/qt-screens
export DISPLAY=:7
run examples/c/bin/xcb-outputs
GDK_BACKEND=x11 run examples/c/bin/gtk4-monitors
QT_QPA_PLATFORM=xcb run examples/cpp/bin/qt-screens
MAX=12 run xdpyinfo
MAX=14 run eglinfo -B
examples/c/bin/raster /tmp/r.ppm && convert /tmp/r.ppm results/raster.png
