#!/bin/sh
# In the VM: the USB webcam driver against an emulated camera, then the DRM
# display driver.
#   drivers.sh usb|display
cd /work || exit 1
if ! grep -q virtme /proc/cmdline; then
    make -C examples/kernel KDIR="$(echo /lib/modules/*-amd64/build)" >/tmp/k.log 2>&1 || { grep -E 'error|warning' /tmp/k.log; exit 1; }
    grep -E 'warning:' /tmp/k.log
    make -s -C examples/c bin/v4l2-capture bin/kms-atomic bin/drm-enum
    exec lab/vm.sh "$0 $1"
fi
K=examples/kernel
say() { echo; echo "\$ $*"; }
usb() {
    modprobe usbcore; modprobe videobuf2-vmalloc; modprobe videobuf2-v4l2
    insmod $K/usbcam_min.ko
    say gadget-setup.sh plug; $K/gadget-setup.sh plug >/tmp/gadget.log 2>&1; sleep 1.5
    say "lsusb -d 1209:"; lsusb -d 1209:
    say "dmesg | tail"; dmesg | grep -E 'usb 1-1|usbcam' | tail -n 6 | sed 's/^\[ *[0-9.]*\] //'
    dev=$(v4l2-ctl --list-devices 2>/dev/null | awk '/webcam/ {f=1; next} f {print $1; exit}')
    say "v4l2-ctl -d $dev --info"; v4l2-ctl -d "$dev" --info | head -n 6
    say "v4l2-ctl -d $dev -c brightness=100"; v4l2-ctl -d "$dev" -c brightness=100
    say "v4l2-capture $dev 320 240 YUYV 90"; examples/c/bin/v4l2-capture "$dev" 320 240 YUYV 90 >/tmp/u.yuv
    python3 -c 'd=open("/tmp/u.yuv","rb").read(); print(len(d)//153600, "frames,", len(set(d[-153600::2])), "luma levels")'
    say "v4l2-compliance -d $dev -s 10 | tail"; v4l2-compliance -d "$dev" -s 10 2>&1 | tee results/usbcam_min-compliance.txt | grep -E 'FAIL|Total' 
    say "unplug while streaming"
    examples/c/bin/v4l2-capture "$dev" 320 240 YUYV 600 2>/tmp/un.err >/dev/null & p=$!
    sleep 1.5; $K/gadget-setup.sh unplug; wait $p; echo "reader exit status $?: $(tail -n1 /tmp/un.err)"
    [ -e "$dev" ] && echo "node still present" || echo "$dev is gone"
    rmmod usbcam_min && echo "rmmod usbcam_min: ok"
}
display() {
    modprobe drm_shmem_helper; modprobe drm_kms_helper
    insmod $K/vdisp_min.ko; sleep 0.5
    say "drm-enum"; examples/c/bin/drm-enum
    say "modetest -M vdisp_min -c | head"; modetest -M vdisp_min -c 2>/dev/null | head -n 8
    say "kms-atomic /dev/dri/card0 120"; s=$(date +%s%N); examples/c/bin/kms-atomic /dev/dri/card0 120; e=$(date +%s%N)
    echo "$((120000 * 1000000 / (e - s))) frames per second; driver counter: $(cat /sys/devices/platform/vdisp_min/frames)"
    say "head -c 16 /dev/vdisp0; last line"; head -c 16 /dev/vdisp0 | od -An -tx1; tail -c 8 /dev/vdisp0 | od -An -tx1
    say "hotplug: echo 0 > plugged"; cat /sys/class/drm/card0-USB-1/status
    echo 0 >/sys/devices/platform/vdisp_min/plugged; cat /sys/class/drm/card0-USB-1/status
    echo 1 >/sys/devices/platform/vdisp_min/plugged; cat /sys/class/drm/card0-USB-1/status
    mkdir -m 700 /tmp/xdg; export XDG_RUNTIME_DIR=/tmp/xdg HOME=/tmp LIBSEAT_BACKEND=builtin SEATD_VTBOUND=0
    say "weston on the new screen"
    timeout 8 weston --backend=drm --drm-device=card0 --renderer=pixman --continue-without-input --idle-time=0 >/tmp/w.log 2>&1 & sleep 2.5; WAYLAND_DISPLAY=wayland-1 timeout 5 weston-simple-shm >/dev/null 2>&1 & sleep 4
    python3 -c '
d = open("/dev/vdisp0", "rb").read()
open("/tmp/s.ppm", "wb").write(b"P6 800 480 255\n" + b"".join(d[i+2:i+3] + d[i+1:i+2] + d[i:i+1] for i in range(0, len(d), 4)))'
    convert /tmp/s.ppm results/vdisp-weston.png; wait
    grep -E "Output .*(enabled|using)|px,|preferred|fatal" /tmp/w.log | cut -d']' -f2- | head -n 6
    rmmod vdisp_min && echo "rmmod vdisp_min: ok"
}
case $1 in
usb) usb >results/usbcam_min.txt 2>&1; echo; cat results/usbcam_min.txt; echo '$ gadget log'; cat /tmp/gadget.log ;;
display) display >results/vdisp_min.txt 2>&1; cat results/vdisp_min.txt ;;
esac
dmesg | grep -E 'BUG|WARNING|Oops|Call Trace' && dmesg | grep -A 25 -E 'BUG|WARNING|Oops' | head -n 45
exit 0
