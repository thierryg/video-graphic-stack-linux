#!/bin/sh
# camera-inventory.sh - everything about the video inputs of this machine:
# V4L2 nodes, USB identity and bandwidth, formats, media topology, users.
# Needs v4l-utils; usbutils, psmisc and pipewire add more detail. No root.
set -u
have() { command -v "$1" >/dev/null 2>&1; }
title() { printf '\n=== %s\n' "$*"; }

title "V4L2 devices"
if have v4l2-ctl; then v4l2-ctl --list-devices 2>/dev/null; else echo "install v4l-utils"; fi

title "Stable names (use these in scripts, not /dev/videoN)"
find /dev/v4l -type l -printf '%p -> %l\n' 2>/dev/null | sort

for sys in /sys/class/video4linux/video*; do
    [ -e "$sys" ] || { echo "no video node"; break; }
    n=${sys##*/}
    title "/dev/$n: $(cat "$sys/name")"
    # Climb from the video interface to the USB device that owns it.
    d=$(readlink -f "$sys/device" 2>/dev/null || true)
    while [ -n "$d" ] && [ "$d" != / ]; do
        if [ -r "$d/idVendor" ]; then
            printf 'usb:     %s:%s port %s, %s Mbit/s, max power %s\n' "$(cat "$d/idVendor")" \
                "$(cat "$d/idProduct")" "${d##*/}" "$(cat "$d/speed")" "$(cat "$d/bMaxPower")"
            break
        fi
        d=$(dirname "$d")
    done
    [ -e "$sys/device/driver" ] && echo "driver:  $(basename "$(readlink -f "$sys/device/driver")")"
    have fuser && u=$(fuser "/dev/$n" 2>/dev/null) && [ -n "$u" ] &&
        for p in $u; do echo "used by: $p $(cat "/proc/$p/comm" 2>/dev/null)"; done
    have v4l2-ctl || continue
    v4l2-ctl -d "/dev/$n" --info 2>/dev/null | sed -n '/Device Caps/,/^[^\t]/p' | grep -P '^\t\t' | sed 's/^\t\t/cap:     /'
    # One line per format and size, with the highest frame rate.
    v4l2-ctl -d "/dev/$n" --list-formats-ext 2>/dev/null | awk '
        function flush() { if (size) printf "format:  %s %-10s %s fps\n", cc, size, best; size = ""; best = 0 }
        /\[[0-9]+\]:/  { flush(); cc = $2; gsub(/\x27/, "", cc) }
        /Size:/        { flush(); size = $3 }
        /Interval:/    { if (match($0, /\([0-9.]+ fps/)) { f = substr($0, RSTART + 1, RLENGTH - 5); if (f + 0 > best) best = f + 0 } }
        END            { flush() }'
done

if have media-ctl; then
    for m in /dev/media*; do
        [ -e "$m" ] || continue
        title "Media controller $m"
        media-ctl -d "$m" -p 2>/dev/null | grep -E '^(driver|model|bus info)|entity|->|<-'
    done
fi
have wpctl && { title "PipeWire video nodes"; wpctl status 2>/dev/null | sed -n '/^Video/,/^Settings/p'; }
exit 0
