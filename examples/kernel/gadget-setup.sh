#!/bin/sh
# gadget-setup.sh - plug or unplug the emulated USB webcam (root, lab VM only).
#   gadget-setup.sh plug | unplug
# dummy_hcd provides a USB device controller connected to a USB host
# controller inside the same kernel: no cable and no hardware.
set -eu
G=/sys/kernel/config/usb_gadget/cam
here=$(cd "$(dirname "$0")" && pwd)
case ${1:-} in
plug)
    modprobe dummy_hcd; modprobe usb_f_fs
    mountpoint -q /sys/kernel/config || mount -t configfs none /sys/kernel/config
    mkdir -p $G/strings/0x409 $G/configs/c.1 $G/functions/ffs.cam
    echo 0x1209 >$G/idVendor; echo 0x0001 >$G/idProduct
    echo "Example" >$G/strings/0x409/manufacturer
    echo "Emulated USB webcam" >$G/strings/0x409/product
    ln -s $G/functions/ffs.cam $G/configs/c.1/
    mkdir -p /dev/ffs-cam; mount -t functionfs cam /dev/ffs-cam
    "$here/usbcam-gadget" /dev/ffs-cam &
    sleep 0.5
    # Binding to a controller is the moment when the cable is "plugged in".
    basename "$(ls -d /sys/class/udc/* | head -n1)" >$G/UDC
    ;;
unplug)
    echo "" >$G/UDC
    ;;
*) sed -n '2,5p' "$0"; exit 2 ;;
esac
