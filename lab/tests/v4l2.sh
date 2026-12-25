#!/bin/sh
# In the VM: our kernel driver, the vivid test driver, and every V4L2 example.
# shellcheck disable=SC2319,SC2069,SC2015
cd /work || exit 1
# Compile in the container (fast, with network), then continue in the VM.
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/kernel KDIR="$(echo /lib/modules/*-amd64/build)" >/dev/null 2>&1
    make -s -C examples/c bin/v4l2-enum bin/v4l2-capture
    make -s -C examples/cpp bin/v4l2-list bin/v4l2-luma
    (cd examples/go && go build -o bin/ ./cmd/v4l2list)
    (cd examples/rust && cargo build -q --release --bin v4l2-list)
    exec lab/vm.sh "$0"
fi
modprobe videobuf2-vmalloc; modprobe videobuf2-v4l2
insmod examples/kernel/vcam_min.ko || { dmesg | tail; exit 1; }
{
    echo '$ insmod vcam_min.ko; dmesg | tail -n1'; dmesg | grep registered | tail -n1
    echo; echo '$ v4l2-ctl -d /dev/video0 --info --list-formats-ext'
    v4l2-ctl -d /dev/video0 --info --list-formats-ext
    echo; echo '$ v4l2-capture /dev/video0 640 480 YUYV 60 >out.yuv'
    examples/c/bin/v4l2-capture /dev/video0 640 480 YUYV 60 2>&1 >/tmp/out.yuv
    echo; echo '$ v4l2-luma /dev/video0 4'
    examples/cpp/bin/v4l2-luma /dev/video0 4
} >results/vcam_min.txt 2>&1
v4l2-compliance -d /dev/video0 -s 30 2>&1 | tr "\r" "\n" | grep -v "Video Capture: Frame" >results/vcam_min-compliance.txt
rmmod vcam_min && echo "rmmod vcam_min: ok" >>results/vcam_min.txt
modprobe vivid n_devs=1; sleep 1
v4l2-ctl --list-devices >results/lab-devices.txt 2>&1
dev=$(v4l2-ctl --list-devices | awk '/vivid/ {f=1; next} f && /video/ {print $1; exit}')
{
    examples/c/bin/v4l2-enum "$dev" | head -n 45
} >results/v4l2-enum-vivid.txt 2>&1
media-ctl -d /dev/media0 -p >results/media-ctl-vivid.txt 2>&1
for t in "examples/cpp/bin/v4l2-list" "examples/go/bin/v4l2list" "examples/rust/target/release/v4l2-list" "python3 examples/python/v4l2.py list" "node examples/nodejs/cameras.mjs"; do
    n=$($t 2>/dev/null | grep -c .); echo "$t: $n lines"; [ "$n" -gt 5 ] || { echo "FAILED"; $t 2>&1 | head; }
done
tail -n 3 results/vcam_min-compliance.txt
cat results/vcam_min.txt | tail -n 14
