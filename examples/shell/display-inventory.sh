#!/bin/sh
# display-inventory.sh - outputs of this machine: connector type, link, mode,
# EDID, and what the running display server reports. No root.
set -u
have() { command -v "$1" >/dev/null 2>&1; }
title() { printf '\n=== %s\n' "$*"; }

title "Session"
echo "type=${XDG_SESSION_TYPE:-?} desktop=${XDG_CURRENT_DESKTOP:-?} DISPLAY=${DISPLAY:-} WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-}"

title "Kernel connectors"
printf '%-18s %-10s %-13s %-9s %-5s %s\n' CONNECTOR DRIVER STATUS ENABLED DPMS PREFERRED
for c in /sys/class/drm/card*-*; do
    [ -r "$c/status" ] || continue
    name=${c##*/}
    drv=$(readlink -f "/sys/class/drm/${name%%-*}/device/driver")
    printf '%-18s %-10s %-13s %-9s %-5s %s\n' "$name" "${drv##*/}" "$(cat "$c/status")" \
        "$(cat "$c/enabled")" "$(cat "$c/dpms")" "$(head -n1 "$c/modes")"
done

if have edid-decode; then
    for c in /sys/class/drm/card*-*; do
        [ -s "$c/edid" ] || [ "$(wc -c <"$c/edid" 2>/dev/null || echo 0)" -gt 0 ] || continue
        title "EDID of ${c##*/}"
        edid-decode "$c/edid" 2>/dev/null |
            grep -E 'Manufacturer:|Model:|Made in|Display Product Name|Bits per|interface|Maximum image|DTD 1:|VIC|HDR|Colorimetry|Range Limits' |
            sort -u | head -n 25
    done
fi

if [ -n "${WAYLAND_DISPLAY:-}" ] && have wayland-info; then
    title "Wayland outputs"
    wayland-info -i wl_output
fi
if [ -n "${DISPLAY:-}" ] && have xrandr; then
    title "RandR (Xorg or Xwayland)"
    xrandr --query | grep -E '^Screen|connected|\*'
    title "RandR providers"
    xrandr --listproviders
fi

title "Backlight"
for b in /sys/class/backlight/*; do
    [ -r "$b/brightness" ] && echo "${b##*/}: $(cat "$b/brightness")/$(cat "$b/max_brightness") ($(cat "$b/type"))"
done
exit 0
