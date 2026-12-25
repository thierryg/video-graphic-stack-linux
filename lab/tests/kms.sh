#!/bin/sh
# In the VM with a virtio-gpu: DRM/KMS examples and tools, then Weston on KMS.
cd /work || exit 1
# Compile in the container (fast, with network), then continue in the VM.
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/drm-enum bin/kms-legacy bin/kms-atomic bin/edid-dump bin/gbm-egl bin/wl-shm-window
    make -s -C examples/cpp bin/drm-outputs
    exec lab/vm.sh "$0"
fi
modprobe virtio_gpu; sleep 1
exec >results/kms.txt 2>&1
run() { echo "\$ $*"; "$@" 2>&1 | head -n "${MAX:-60}"; echo; }
run ls -l /dev/dri
run examples/c/bin/drm-enum
run examples/c/bin/kms-atomic /dev/dri/card0 60
run examples/c/bin/kms-legacy /dev/dri/card0 60
MAX=12 run examples/cpp/bin/drm-outputs
run python3 examples/python/hwinventory.py
run modetest -M virtio_gpu -c
MAX=90 run drm_info
export XDG_RUNTIME_DIR=/tmp/xdg; mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
MAX=20 run examples/c/bin/gbm-egl /dev/dri/card0
