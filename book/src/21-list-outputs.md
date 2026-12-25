# List displays and outputs {#list-outputs}

| Question | Command, all environments |
|---|---|
| Which connectors, which are connected? | `grep . /sys/class/drm/card*-*/status` |
| Which monitor? | `edid-decode /sys/class/drm/card1-HDMI-A-1/edid` |
| Which modes? | `cat /sys/class/drm/card1-HDMI-A-1/modes` |
| Active mode, planes, formats? | `drm_info`, or `sudo cat /sys/kernel/debug/dri/*/state` |
| Which GPU drives it? | `readlink -f /sys/class/drm/card1/device` |
| Brightness, input source? | `ddcutil detect`, `ddcutil getvcp 10`, `ddcutil getvcp 60` |

The connector name gives the type: `eDP`, `HDMI-A`, `DP`, `DVI-D`, `DVI-I`, `VGA`, `LVDS`, `DSI`. The
kernel sees the *port of the computer*. Behind an adapter, a DVI monitor can be on a `DP`
connector; bit 7 of byte 20 of the EDID (digital or analog) and the CTA extension (HDMI
identifier) tell more. USB-C and Thunderbolt outputs appear as `DP`.

## Three views of the same monitor

| View | Name | Tool |
|---|---|---|
| Kernel | `card1-HDMI-A-1` | sysfs, `drm_info`, `modetest` |
| X.Org `modesetting` | `HDMI-1` | `xrandr` |
| Wayland | `HDMI-A-1` | `wayland-info`, `wlr-randr`, `kscreen-doctor`, `gdctl` |

The NVIDIA X driver uses its own numbers (`HDMI-0`, `DP-2`).

```sh
xrandr --props                                    # X11: modes, size, EDID, properties
wayland-info | sed -n '/wl_output/,/^interface/p' # Wayland
kscreen-doctor -o; gdctl show; swaymsg -t get_outputs; hyprctl monitors
```

`xrandr` on Wayland shows only what Xwayland simulates. Its modes and rates are not those of the
hardware.

## Read an EDID

```sh
edid-decode -s -p < /sys/class/drm/card1-HDMI-A-1/edid     # -s: checks; -p: preferred timing
edid-decode < edid.bin | grep -iE 'manufacturer|product name|DTD 1|Maximum TMDS|VRR|HDR'
sudo get-edid | parse-edid                                 # old tools, VBE or I2C
```

`edid-decode` prints the serial number of the monitor. Remove it before you publish a report
(`--skip-sha`, `--hide-serial-numbers`).

Without an EDID (KVM switch, bad cable), the kernel offers up to 1024×768. Solutions: load a
file with the kernel parameter `drm.edid_firmware=HDMI-A-1:edid/monitor.bin`, or force the mode
with `video=HDMI-A-1:1920x1080@60e`.

## Sizes, density, rates

The dot pitch and the diagonal come from the size in the EDID:
`diagonal = √(width² + height²) ÷ 25.4`. The current refresh rate is
`clock ÷ (htotal × vtotal)`: `modetest -c` prints all the numbers. A rate of 59.94 Hz and one of 60 Hz are
two different modes.

## Hotplug

![A monitor is connected](img/output-hotplug.svg)

```sh
udevadm monitor --kernel --property --subsystem-match=drm
sudo udevadm trigger --subsystem-match=drm --action=change       # ask clients to probe again
echo detect | sudo tee /sys/class/drm/card1-HDMI-A-1/status      # on, off, detect
```

## Ports on the machine

A connector that exists in the kernel is not always a physical socket: the firmware describes the
possible outputs of the GPU. On a laptop with two GPUs, look at which card has the external ports. On the
test host, the internal panel is on the Intel GPU, and another card has other connectors.

```sh
sudo dmidecode -t connector | grep -A5 -iE 'video|hdmi|displayport'     # what the vendor wrote
boltctl list; cat /sys/class/typec/port*/data_role                      # Thunderbolt, USB-C
ls /sys/class/typec/port0-partner/                                      # alternate modes
```

## Scripts and programs

<!-- include-code: bash examples/shell/display-inventory.sh -->
<!-- include-code: cpp examples/cpp/drm-outputs.cpp -->
<!-- include-code: rust examples/rust/src/bin/drm-outputs.rs -->
<!-- include-code: go examples/go/cmd/drmlist/main.go -->
<!-- include-code: javascript examples/nodejs/displays.mjs -->
