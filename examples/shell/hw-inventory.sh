#!/bin/sh
# hw-inventory.sh - deep hardware report for graphics and video.
#   ./hw-inventory.sh | tee report.txt       (sudo adds dmidecode, debugfs, dmesg)
# Missing tools are reported, never installed. Lines with serial numbers are
# removed, so that the report can be shared.
set -u
sect() {
    title=$1; shift
    printf '\n######## %s\n$ %s\n' "$title" "$*"
    if command -v "$1" >/dev/null 2>&1; then
        timeout 20 "$@" 2>&1 | grep -viE 'serial|uuid' || true
    else
        echo "($1 is not installed)"
    fi
}
sh_sect() {     # a small shell command, for pipes and globs
    title=$1
    printf '\n######## %s\n$ %s\n' "$title" "$2"
    timeout 20 sh -c "$2" 2>&1 | grep -viE 'serial|uuid' || true
}

sect    "Kernel" uname -srm
sh_sect "Kernel command line" "tr ' ' '\n' </proc/cmdline | grep -E 'drm|i915|xe\.|amdgpu|nvidia|nouveau|video=|modeset|iommu'"
sect    "CPU" lscpu
sect    "Memory" free -h
sh_sect "PCI display and multimedia" "lspci -nnk | grep -A3 -Ei 'vga|3d|display|multimedia'"
sh_sect "GPU resources (BARs, link)" "for d in \$(lspci -Dn | awk '\$2 ~ /^03/ {print \$1}'); do lspci -vvs \$d | grep -E '^[0-9a-f]|Region|LnkCap:|LnkSta:|Kernel'; done"
sect    "USB tree" lsusb -t
sh_sect "USB video class interfaces" "lsusb -v 2>/dev/null | grep -E '^Bus|bInterfaceClass +14|bInterfaceSubClass|wWidth|wHeight|bFormatIndex' | grep -B1 -A40 'bInterfaceClass +14' | head -60"
sh_sect "DRM nodes" "ls -l /dev/dri /dev/dri/by-path"
sect    "KMS state" drm_info
sh_sect "Connectors" "grep -H . /sys/class/drm/card*-*/status"
sh_sect "DDC/CI monitors" "ddcutil detect --brief"
sh_sect "Loaded graphics and media modules" "lsmod | grep -E '^(drm|i915|xe|amdgpu|radeon|nouveau|nvidia|ttm|video|uvc|v4l2|mc|cec|vkms|vivid)'"
sh_sect "GPU module parameters" "for m in i915 xe amdgpu nouveau nvidia_drm; do [ -d /sys/module/\$m/parameters ] && grep -Hs . /sys/module/\$m/parameters/* ; done | head -60"
sh_sect "Firmware" "dmesg | grep -iE 'firmware|guc|huc|dmc' | head -20"
sh_sect "OpenGL" "glxinfo -B"
sh_sect "EGL" "eglinfo -B"
sh_sect "Vulkan" "vulkaninfo --summary"
sh_sect "OpenCL" "clinfo -l"
sh_sect "Video acceleration (VA-API)" "vainfo"
sh_sect "Video acceleration (VDPAU)" "vdpauinfo | head -40"
sh_sect "NVIDIA" "nvidia-smi --query-gpu=name,driver_version,pcie.link.gen.current,memory.total --format=csv"
sh_sect "V4L2" "v4l2-ctl --list-devices"
sh_sect "Media topology" "for m in /dev/media*; do media-ctl -d \$m -p; done | head -80"
sh_sect "Input devices" "grep -E '^N:|^H:' /proc/bus/input/devices"
sect    "Hardware tree" lshw -short -quiet -class display -class multimedia -class bus
sect    "inxi" inxi -Gxxx -c0
sh_sect "Platform (root)" "[ \$(id -u) = 0 ] && dmidecode -t system -t baseboard -t bios || echo 'run with sudo for DMI data'"
