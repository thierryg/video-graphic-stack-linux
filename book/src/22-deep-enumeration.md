# Deep hardware enumeration {#deep-enumeration}

Go from the general to the particular: platform, buses, drivers, subsystems, firmware. Two scripts
collect everything: `examples/shell/hw-inventory.sh` (with external tools) and
`examples/python/hwinventory.py` (only sysfs, no root, JSON). They leave out serial numbers.

## Platform

```sh
hostnamectl; uname -a; cat /proc/cmdline
lscpu; free -h; lsmem
sudo dmidecode -t system -t baseboard -t bios
cat /sys/class/dmi/id/{sys_vendor,product_name,board_name,bios_version}
sudo lshw -short; sudo lshw -C display -C multimedia; sudo hwinfo --gfxcard --monitor --camera
inxi -Gxxx                                        # readable graphics summary
```

## PCI and GPU

```sh
lspci -nnk -d ::03xx                    # class 03: display controllers, with the driver
lspci -tv                               # tree
sudo lspci -vvv -s 01:00.0              # BARs, link speed and width, capabilities
sudo lspci -xxxx -s 01:00.0             # configuration space
cat /sys/bus/pci/devices/0000:01:00.0/{current_link_speed,current_link_width,max_link_width,numa_node,boot_vga}
cat /sys/bus/pci/devices/0000:01:00.0/power/runtime_status      # is the second GPU asleep?
```

| `lspci -vvv` line | Meaning |
|---|---|
| `Region 0: ... [size=16M]` | Registers |
| `Region 2: ... prefetchable [size=8G]` | Video memory window. Equal to the memory size: Resizable BAR is active |
| `LnkCap`, `LnkSta` | Possible and current link. A low speed at idle is normal |
| `Kernel driver in use` | Bound driver |
| `Kernel modules` | Possible modules |

| Vendor | Tools |
|---|---|
| Intel | `sudo intel_gpu_top`, `intel_reg`, `/sys/kernel/debug/dri/*/i915_*` |
| AMD | `amdgpu_top`, `radeontop`, `umr`, `/sys/class/drm/card0/device/{gpu_busy_percent,pp_dpm_sclk,mem_info_vram_total}` |
| NVIDIA | `nvidia-smi -q`, `nvidia-settings -q all` |
| All | `nvtop`, `gputop`, `cat /proc/PID/fdinfo/*` (keys `drm-*`) |

## USB

```sh
lsusb; lsusb -t; lsusb -v -d 0c45:
usb-devices
sudo cat /sys/kernel/debug/usb/devices
for d in /sys/bus/usb/devices/*/; do
  [ -f "$d/idVendor" ] && echo "$(basename "$d") $(cat "$d/idVendor"):$(cat "$d/idProduct") $(cat "$d/speed")M $(cat "$d/product" 2>/dev/null)"
done
sudo modprobe usbmon; sudo tshark -i usbmon1 -c 200       # trace the bus
```

## Graphics subsystem

```sh
ls -l /dev/dri/by-path/                 # which card is which PCI device
drm_info; modetest -M i915 -c -p -e
for c in /sys/class/drm/card?; do echo "$c $(basename "$(readlink -f $c/device/driver)")"; done
sudo cat /sys/kernel/debug/dri/*/{name,state,framebuffer,gem_names} 2>/dev/null
ls /sys/class/backlight/ /sys/class/drm/*/ddc 2>/dev/null
eglinfo -B; glxinfo -B; vulkaninfo --summary; clinfo -l
vainfo; vdpauinfo
```

## Media subsystem

```sh
v4l2-ctl --all -d /dev/video0
for m in /dev/media*; do media-ctl -p -d "$m"; done
for s in /dev/v4l-subdev*; do v4l2-ctl -d "$s" --list-subdev-mbus-codes; done
sudo v4l2-dbg -d /dev/video0 --log-status
cec-ctl --list-devices
```

## I²C and DDC

```sh
sudo modprobe i2c-dev; i2cdetect -l
sudo ddcutil detect --verbose
sudo ddcutil capabilities
```

Do **not** scan all the addresses of an unknown bus with `i2cdetect -y`: a read can change the state of some chips,
and the display buses also carry other devices.

## Firmware, ACPI and device tree

```sh
sudo dmesg | grep -iE 'drm|i915|amdgpu|nvidia|firmware'
sudo cat /sys/kernel/debug/dri/*/{i915_gem,amdgpu}_firmware* 2>/dev/null
modinfo -F firmware amdgpu | head
sudo acpidump -b && iasl -d *.dat                          # ACPI tables, camera descriptions of laptops
ls /proc/device-tree; dtc -I fs -O dts /proc/device-tree   # embedded: panel, bridges, sensors
sudo cat /sys/kernel/debug/devices_deferred                # drivers that wait for a dependency
```

`devices_deferred` is the first file to read when an embedded screen or camera does not appear.

## Modules and parameters

```sh
lsmod | grep -E 'drm|video|v4l|uvc|media|snd'
modinfo i915 | grep ^parm
systool -v -m amdgpu
grep -H . /sys/module/{drm,i915,amdgpu,nvidia_drm,uvcvideo,v4l2loopback}/parameters/* 2>/dev/null
```

## Input, audio over HDMI

```sh
sudo libinput list-devices; cat /proc/bus/input/devices
aplay -l | grep -iE 'hdmi|dp'; grep . /proc/asound/card*/eld*  2>/dev/null     # ELD: audio part of the EDID
```

## The two scripts

<!-- include-code: bash examples/shell/hw-inventory.sh -->
<!-- include-code: python examples/python/hwinventory.py -->
