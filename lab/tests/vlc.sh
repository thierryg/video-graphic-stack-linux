#!/bin/sh
# libVLC examples: playback, snapshot, and libVLC to v4l2loopback in the VM.
cd /work || exit 1
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/vlc-play bin/vlc-to-vcam bin/v4l2-capture
    ffmpeg -v error -f lavfi -i testsrc2=s=640x360:r=25 -t 5 -c:v libx264 -pix_fmt yuv420p -y /tmp/clip.mp4
    exec lab/vm.sh "$0"
fi
modprobe v4l2loopback devices=0; v4l2loopback-ctl add -n "VLC camera" -x 1 /dev/video10 >/dev/null
export VLC_ARGS="--vout=vdummy --aout=adummy" HOME=/tmp XDG_RUNTIME_DIR=/tmp
{
    echo '$ vlc-play clip.mp4'; timeout 15 examples/c/bin/vlc-play /tmp/clip.mp4
    echo; echo '$ vlc-to-vcam /dev/video10 640 360 clip.mp4 &   v4l2-capture /dev/video10 640 360 YUYV 50'
    timeout 15 examples/c/bin/vlc-to-vcam /dev/video10 640 360 /tmp/clip.mp4 & p=$!
    for _ in $(seq 50); do [ "$(cat /sys/devices/virtual/video4linux/video10/state)" = capture ] && break; sleep 0.1; done
    timeout 8 examples/c/bin/v4l2-capture /dev/video10 640 360 YUYV 50 2>&1 >/tmp/v.yuv
    wait $p
    echo; echo '$ vlc_snapshot.py clip.mp4 shot.png'
    timeout 15 python3 examples/python/vlc_snapshot.py /tmp/clip.mp4 /tmp/shot.png && file /tmp/shot.png
} 2>&1 | grep -v -e 'dbus' -e '^$' | tee results/vlc.txt
