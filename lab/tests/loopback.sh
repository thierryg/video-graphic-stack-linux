#!/bin/sh
# In the VM: v4l2loopback-ctl life cycle and every producer example.
cd /work || exit 1
# Compile in the container (fast, with network), then continue in the VM.
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/vcam-feed bin/v4l2-capture
    (cd examples/go && go build -o bin/ ./cmd/vcamfeed)
    (cd examples/rust && cargo build -q --release --bin vcam-feed)
    exec lab/vm.sh "$0"
fi
modprobe v4l2loopback devices=0
exec 3>results/v4l2loopback-ctl.txt
show() { echo "\$ $*" >&3; "$@" >&3 2>&1; echo >&3; }
show v4l2loopback-ctl --version
show v4l2loopback-ctl add --name "Virtual Camera" --exclusive-caps 1 /dev/video10
show v4l2loopback-ctl add --name "Second Camera" --exclusive-caps 1 --max-width 1920 --max-height 1080 /dev/video11
show v4l2loopback-ctl list
show v4l2loopback-ctl query /dev/video10
show v4l2loopback-ctl set-caps /dev/video11 "YUYV:640x480@25/1"
show v4l2loopback-ctl get-caps /dev/video11
show v4l2loopback-ctl set-fps /dev/video11 15
show v4l2loopback-ctl get-fps /dev/video11
echo '# exclusive_caps before, during and after a producer:' >&3
caps() { v4l2-ctl -d /dev/video10 --info | sed -n '/Device Caps/,$p' | sed -n 's/^\t*//;2p'; }
echo "idle:    $(caps)" >&3
examples/c/bin/vcam-feed /dev/video10 640 480 30 300 & p=$!; sleep 1
echo "feeding: $(caps)" >&3
kill $p; wait $p 2>/dev/null; sleep 0.3
echo "stopped: $(caps)" >&3
echo >&3
try() {
    "$@" & p=$!; sleep 1.5
    r=$(timeout -s KILL 6 examples/c/bin/v4l2-capture /dev/video10 640 480 YUYV 30 2>&1 >/tmp/f.yuv | tail -n1)
    n=$(python3 -c 'print(len(set(open("/tmp/f.yuv","rb").read(614400))))')
    echo "$1 $2: $r, $n distinct byte values"
    kill $p 2>/dev/null; sleep 0.4; kill -KILL $p 2>/dev/null
}
{
    try examples/c/bin/vcam-feed /dev/video10 640 480 30
    try examples/go/bin/vcamfeed -d /dev/video10
    try examples/rust/target/release/vcam-feed /dev/video10 640 480 30
    try python3 examples/python/v4l2.py feed /dev/video10
    try node examples/nodejs/vcam-feed.mjs /dev/video10 640x480 30
} 2>&1 | tee results/producers.txt
# Python filter between a webcam (vivid) and the loopback
modprobe vivid n_devs=1; sleep 1
cam=$(v4l2-ctl --list-devices | awk '/vivid/ {f=1; next} f && /video/ {print $1; exit}')
v4l2-ctl -d "$cam" -i 0
timeout -k 2 12 python3 examples/python/vcam-filter.py "$cam" /dev/video10 -n 40 -r 25 -f mirror
examples/shell/vcam.sh status
show v4l2loopback-ctl delete /dev/video10 /dev/video11
show v4l2loopback-ctl list
examples/shell/vcam.sh up 12 "From Script" && examples/shell/vcam.sh down 12 && echo "vcam.sh: ok"
sed -n 1,200p results/v4l2loopback-ctl.txt
