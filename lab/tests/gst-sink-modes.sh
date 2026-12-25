#!/bin/sh
# In the VM: which v4l2sink settings deliver frames through v4l2loopback?
cd /work || exit 1
modprobe v4l2loopback devices=0
v4l2loopback-ctl add -n two -x 1 /dev/video10 >/dev/null
v4l2loopback-ctl add -n eight -x 1 -b 8 /dev/video11 >/dev/null
sleep 1
gst-inspect-1.0 --version | head -n1
for dev in 10 11; do
    for mode in "" "io-mode=rw" "io-mode=mmap"; do
        for drop in "" "identity drop-allocation=true !"; do
            # shellcheck disable=SC2086
            timeout 5 gst-launch-1.0 -q videotestsrc is-live=true ! \
                video/x-raw,format=I420,width=640,height=360,framerate=25/1 ! $drop v4l2sink sync=false $mode device=/dev/video$dev >/tmp/g.log 2>&1 &
            sleep 1.2
            timeout 3 ffmpeg -v error -y -f v4l2 -i /dev/video$dev -frames:v 20 -f rawvideo /tmp/o.raw 2>/tmp/e.log
            size=$(stat -c %s /tmp/o.raw 2>/dev/null || echo 0); rm -f /tmp/o.raw
            printf 'buffers=%s mode=%-13s drop-allocation=%-4s frames read=%s/20  %s\n' "$([ $dev = 10 ] && echo 2 || echo 8)" \
                "${mode:-default}" "$([ -n "$drop" ] && echo yes || echo no)" $((size / 345600)) "$(grep -m1 -i error /tmp/g.log | cut -c1-90)"
            pkill gst-launch-1.0; wait 2>/dev/null
        done
    done
done | tee results/gst-sink-modes.txt
