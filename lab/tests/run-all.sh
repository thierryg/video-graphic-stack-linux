#!/bin/sh
# Host side: run every lab test, in parallel, and collect results/.
cd "$(dirname "$0")/../.." || exit 1
log=$(mktemp -d); trap 'rm -rf "$log"' EXIT
lab/run.sh lab/tests/build.sh >"$log/build" 2>&1 &
lab/run.sh lab/tests/display.sh >"$log/display" 2>&1 &
lab/run.sh lab/tests/v4l2.sh >"$log/v4l2" 2>&1 &
lab/run.sh lab/tests/loopback.sh >"$log/loopback" 2>&1 &
lab/run.sh vm lab/tests/gst-sink-modes.sh >"$log/gst-modes" 2>&1 &
for e in ffmpeg gst; do
    for h in 1 2; do lab/run.sh vm "lab/tests/pipelines.sh $e $h" >"$log/$e-$h" 2>&1 & done
done
VM_QEMU="-device virtio-gpu-pci,edid=on,xres=1920,yres=1080" lab/run.sh lab/tests/kms.sh >"$log/kms" 2>&1 &
lab/run.sh lab/tests/vlc.sh >"$log/vlc" 2>&1 &
for d in usb display; do lab/run.sh lab/tests/drivers.sh $d >"$log/drivers-$d" 2>&1 & done
lab/run.sh lab/tests/loopback-internals.sh >"$log/internals" 2>&1 &
for p in 1 2 3; do lab/run.sh lab/tests/codecs.sh $p >"$log/codecs-$p" 2>&1 & done
lab/run.sh lab/tests/loopctl.sh >"$log/loopctl" 2>&1 &
lab/run.sh lab/tests/gl-camera.sh >"$log/gl-camera" 2>&1 &
for t in gpu lcd lb-max-buffers; do lab/run.sh lab/tests/$t.sh >"$log/$t" 2>&1 & done
wait
for f in "$log"/*; do echo "===== ${f##*/}"; cat "$f"; done
