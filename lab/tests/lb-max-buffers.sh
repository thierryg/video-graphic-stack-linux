#!/bin/sh
# v4l2loopback 0.15.3: the ADD ioctl accepts more than 32 buffers. Show the size of the
# overflow, then the effect of the patch. The VM is discarded after the test.
cd /work || exit 1
P=/work/lab/patches/v4l2loopback-0.15.3-max-buffers.patch
if ! grep -q virtme /proc/cmdline; then
    K=$(echo /lib/modules/*-amd64/build)
    for v in original patched; do
        cp -r /usr/src/v4l2loopback /tmp/$v
        [ $v = original ] || git -C /tmp/$v apply "$P" || exit 1
        # The only other change: print the sizes when the module loads.
        sed -i 's/^static int __init v4l2loopback_init_module(void)$/#define END(n) (offsetof(struct v4l2_loopback_device, buffers) + (n) * sizeof(struct v4l2l_buffer))\n&/
                s/^\tif (max_buffers > MAX_BUFFERS) {$/\tpr_info("SIZES: structure %zu bytes, buffers[] ends at %zu, 64 entries end at %zu\\n", sizeof(struct v4l2_loopback_device), END(MAX_BUFFERS), END(64));\n&/' /tmp/$v/v4l2loopback.c
        make -s -C /tmp/$v KERNELRELEASE= KERNEL_DIR="$K" v4l2loopback.ko >/tmp/$v.log 2>&1 || { tail -20 /tmp/$v.log; exit 1; }
    done
    exec lab/vm.sh "$0"
fi
modprobe -a videodev v4l2-common 2>/dev/null
# The patched module first: the other one damages the memory of the kernel.
{
for v in patched original; do
    echo "== $v"
    insmod /tmp/$v/v4l2loopback.ko devices=0 || insmod /tmp/$v/v4l2loopback.ko video_nr=30
    dmesg | grep -o 'SIZES: .*' | tail -1
    for n in 4 32 33 64; do
        v4l2loopback-ctl add -b $n /dev/video40 >/dev/null
        echo "add -b $n: max_buffers is $(v4l2loopback-ctl query /dev/video40 2>&1 | grep -i buffers | grep -oE '[0-9]+' | tail -1)"
        [ $v$n = original64 ] || v4l2loopback-ctl delete /dev/video40
    done
    [ $v = original ] || rmmod v4l2loopback
done
} 2>&1 | tee results/lb-max-buffers.txt
