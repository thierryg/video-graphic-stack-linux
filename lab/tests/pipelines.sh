#!/bin/sh
# In the VM: run every pipeline of vcam-pipelines.sh with one engine.
#   pipelines.sh ffmpeg|gst 1|2     (two halves, to run in parallel)
# vivid plays the webcam; a loopback fed with MJPEG or H.264 plays the cameras
# with compressed outputs. A pipeline passes if a reader receives frames that
# are not uniform (for extraction: if the output file decodes).
# shellcheck disable=SC2319,SC2069,SC2015
cd /work || exit 1
engine=$1
half=${2:-1}
log=results/pipelines-$engine-$half.txt; : >"$log"
export W=640 H=360 FPS=25 SINK=/dev/video10 SINK2=/dev/video11 OUT=/tmp/out.mp4 IMAGE=/tmp/bg.png DISPLAY=:9
P=examples/shell/vcam-pipelines.sh
modprobe vivid n_devs=2; modprobe v4l2loopback devices=0
for i in 10 11 12 13; do v4l2loopback-ctl add -n "vcam $i" -x 1 /dev/video$i >/dev/null; done
v4l2loopback-ctl set-fps /dev/video12 25; v4l2loopback-ctl set-fps /dev/video13 25
sleep 1
gst-inspect-1.0 v4l2sink >/dev/null 2>&1    # build the plugin cache once
cams=$(v4l2-ctl --list-devices | awk '/^vivid/ {f=1; next} f && /video/ {print $1; f=0}')
SRC=$(echo "$cams" | sed -n 1p) SRC2=$(echo "$cams" | sed -n 2p); export SRC SRC2
for c in $SRC $SRC2; do v4l2-ctl -d "$c" -i 0 --set-fmt-video=width=640,height=360,pixelformat=YUYV --set-parm 25 >/dev/null; done
Xvfb :9 -screen 0 1280x720x24 >/dev/null 2>&1 &
sleep 1; xclock -geometry 400x400+100+100 2>/dev/null &
ffmpeg -v error -f lavfi -i testsrc2=s=640x360 -frames:v 1 -y $IMAGE
ffmpeg -v error -f lavfi -i testsrc2=s=640x360:r=25 -t 4 -c:v libx264 -pix_fmt yuv420p -g 25 -y /tmp/in.mp4
ffmpeg -v error -i /tmp/in.mp4 -c copy -y /tmp/in.ts
if [ "$engine" = gst ]; then export FILE=/tmp/in.ts; else export FILE=/tmp/in.mp4; fi
# "Webcams" with compressed formats
ffmpeg -v error -re -f lavfi -i testsrc2=s=640x360:r=25 -c:v mjpeg -q:v 4 -pix_fmt yuvj422p -f v4l2 /dev/video12 2>/tmp/mj.log &
ffmpeg -v error -re -f lavfi -i testsrc2=s=640x360:r=25 -c:v libx264 -tune zerolatency -g 5 -bsf:v dump_extra -pix_fmt yuv420p -f v4l2 /dev/video13 2>/tmp/h2.log &
sleep 1

check_node() {
    timeout 6 ffmpeg -v error -y -f v4l2 -i "$1" -frames:v 5 -pix_fmt gray -f rawvideo /tmp/c.raw 2>/tmp/c.err
    [ "$(stat -c %s /tmp/c.raw 2>/dev/null || echo 0)" -ge 1152000 ] && [ "$(python3 -c 'print(len(set(open("/tmp/c.raw","rb").read()[-230400:])))')" -gt 4 ]
}
verdict() { if [ "$1" -eq 0 ]; then echo "$engine $2: ok" >>"$log"; else { echo "$engine $2: FAILED"; tail -n 3 /tmp/p.err; } >>"$log"; fi; }
inject() {  # name, extra node to check
    rm -f /tmp/c.raw
    timeout 14 $P "$engine" "$1" >/tmp/p.err 2>&1 & p=$!
    r=1
    # The node announces capture as soon as the producer has set its format.
    for _ in $(seq 40); do
        [ "$(cat /sys/devices/virtual/video4linux/video10/state)" = capture ] && { r=0; break; }
        sleep 0.2
    done
    sleep 0.3; check_node $SINK || r=1
    [ -z "${2:-}" ] || check_node "$2" || r=1
    kill $p 2>/dev/null; pkill -x gst-launch-1.0; pkill -f 'video10' ; wait $p 2>/dev/null; sleep 0.5
    verdict $r "$1"
}
if [ "$half" = 1 ]; then
    for t in test raw mirror text zoom blur green screen pip mosaic; do inject $t; done
    cat "$log"; exit
fi
inject file; inject image
inject fanout $SINK2
SRC=/dev/video12 inject mjpeg
SRC=/dev/video13 inject h264
# RTP: a sender on the loopback interface
ffmpeg -v error -re -f lavfi -i testsrc2=s=640x360:r=25 -c:v libx264 -tune zerolatency -g 10 -pix_fmt yuv420p -bsf:v dump_extra -f rtp rtp://127.0.0.1:5004 >/dev/null 2>&1 & s=$!
ip link set lo up; inject rtp; kill $s
# finite pipelines
probe() { ffprobe -v error -count_frames -show_entries stream=nb_read_frames -of csv=p=0 "$1" 2>/dev/null; }
rm -f $OUT; LIMIT=50 timeout 20 $P "$engine" record >/tmp/p.err 2>&1; [ "$(probe $OUT)" -ge 40 ] 2>/dev/null; verdict $? record
ffmpeg -v error -re -f lavfi -i testsrc2=s=640x360:r=25 -pix_fmt yuv420p -f v4l2 $SINK >/dev/null 2>&1 & s=$!
sleep 1
rm -f $OUT; LIMIT=50 timeout 20 $P "$engine" tofile >/tmp/p.err 2>&1; [ "$(probe $OUT)" -ge 40 ] 2>/dev/null; verdict $? tofile
printf 'v=0\no=- 0 0 IN IP4 127.0.0.1\ns=x\nc=IN IP4 127.0.0.1\nt=0 0\nm=video 5006 RTP/AVP 96\na=rtpmap:96 H264/90000\n' >/tmp/r.sdp
PORT=5006 timeout 12 $P "$engine" tortp >/tmp/p.err 2>&1 & sleep 1
rm -f /tmp/r.mp4; timeout 9 ffmpeg -v error -protocol_whitelist file,udp,rtp -i /tmp/r.sdp -frames:v 25 -y /tmp/r.mp4 >/dev/null 2>&1; [ "$(probe /tmp/r.mp4)" -ge 20 ] 2>/dev/null; verdict $? tortp
kill $s
cat "$log"; cat /tmp/mj.log /tmp/h2.log
