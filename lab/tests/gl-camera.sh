#!/bin/sh
# Camera to OpenGL with vivid (three paths), then the software ISP on a raw frame.
cd /work || exit 1
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/gl-camera bin/isp
    exec lab/vm.sh "$0"
fi
modprobe vivid n_devs=1 node_types=0x1; sleep 1
export XDG_RUNTIME_DIR=/tmp/xdg; mkdir -m 700 /tmp/xdg
{
for m in copy dmabuf; do timeout 20 examples/c/bin/gl-camera /dev/video0 640 480 60 $m /tmp/$m.ppm 2>&1; done
weston --backend=headless --renderer=gl --width=800 --height=600 --socket=t --idle-time=0 >/tmp/weston.log 2>&1 & W=$!
sleep 3; WAYLAND_DISPLAY=t timeout 20 examples/c/bin/gl-camera /dev/video0 640 480 60 window 2>&1; kill $W
examples/c/bin/isp test /tmp/scene.ppm 2>&1
v4l2-ctl -d /dev/video0 --set-fmt-video=width=640,height=480,pixelformat=RGGB --stream-mmap --stream-count=1 --stream-to=/tmp/f.raw >/dev/null 2>&1
ls -l /tmp/f.raw | awk '{print "raw frame:", $5, "bytes"}'
examples/c/bin/isp /tmp/f.raw 640 480 /tmp/isp.ppm 2>&1
} | tee results/gl-camera.txt
for f in copy dmabuf isp scene; do [ -s /tmp/$f.ppm ] && convert /tmp/$f.ppm -resize 50% /tmp/$f.png; done
convert -size 640x480 -depth 8 gray:/tmp/f.raw -resize 50% /tmp/raw.png
convert /tmp/copy.png /tmp/isp.png /tmp/raw.png +append -strip results/isp.png
cp results/isp.png book/src/img/ 2>/dev/null || true
