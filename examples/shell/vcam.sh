#!/bin/sh
# vcam.sh - create, inspect, persist and remove v4l2loopback virtual cameras.
#
#   sudo ./vcam.sh up [NR] [LABEL]     create /dev/videoNR (default 10 "Virtual Camera")
#   sudo ./vcam.sh down [NR]           remove it
#   ./vcam.sh status                   list the loopback devices and their users
#   sudo ./vcam.sh persist [NR] [LABEL]  load the module with these options at boot
set -eu

nr=${2:-10}
label=${3:-Virtual Camera}
dev=/dev/video$nr

need_root() { [ "$(id -u)" -eq 0 ] || { echo "vcam.sh: '$1' needs root (sudo)" >&2; exit 1; }; }

case ${1:-status} in
up)
    need_root up
    [ ! -e "$dev" ] || { echo "$dev already exists" >&2; exit 1; }
    if command -v v4l2loopback-ctl >/dev/null && modprobe v4l2loopback devices=0 2>/dev/null &&
        [ -e /dev/v4l2loopback ]; then
        # Dynamic mode (module >= 0.13): other loopback devices are not disturbed.
        v4l2loopback-ctl add --name "$label" --exclusive-caps 1 "$dev"
    elif [ -d /sys/module/v4l2loopback ]; then
        echo "the module is loaded without dynamic support: run 'modprobe -r v4l2loopback' first" >&2
        exit 1
    else
        modprobe v4l2loopback devices=1 video_nr="$nr" card_label="$label" exclusive_caps=1
    fi
    command -v udevadm >/dev/null && udevadm settle --timeout=3 || true
    echo "$dev is ready: start a producer, then select '$label' in the application"
    ;;
down)
    need_root down
    if [ -e /dev/v4l2loopback ] && command -v v4l2loopback-ctl >/dev/null; then
        v4l2loopback-ctl delete "$dev"
    else
        modprobe -r v4l2loopback
    fi
    ;;
status)
    found=0
    for d in /sys/devices/virtual/video4linux/video*; do
        [ -e "$d/max_openers" ] || continue     # attribute specific to v4l2loopback
        found=1
        n=/dev/$(basename "$d")
        printf '%s  "%s"  format=%s  state=%s\n' "$n" "$(cat "$d/name")" \
            "$(cat "$d/format" 2>/dev/null || true)" "$(cat "$d/state" 2>/dev/null || echo '?')"
        command -v fuser >/dev/null && fuser -v "$n" 2>&1 | sed 's/^/    /' || true
    done
    [ $found -eq 1 ] || echo "no v4l2loopback device"
    ;;
persist)
    need_root persist
    echo v4l2loopback >/etc/modules-load.d/v4l2loopback.conf
    printf 'options v4l2loopback devices=1 video_nr=%s card_label="%s" exclusive_caps=1\n' \
        "$nr" "$label" >/etc/modprobe.d/v4l2loopback.conf
    echo "written; effective at the next boot (update the initramfs if it contains the module)"
    ;;
*)
    sed -n '2,8p' "$0"
    exit 2
    ;;
esac
