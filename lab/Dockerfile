# Lab image: every toolchain and inspection tool used by the book, plus a Linux
# kernel booted in QEMU by virtme-ng, so that kernel modules (v4l2loopback,
# vivid, vimc, vkms, our own vcam_min) are never loaded into the host kernel.
#
#   docker build -t lab/video:trixie lab
FROM debian:trixie-slim

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      ca-certificates curl git make pkg-config xz-utils file procps psmisc jq \
      gcc g++ cargo rustc golang-go nodejs python3 \
      linux-image-amd64 linux-headers-amd64 kmod udev \
      qemu-system-x86 virtme-ng busybox-static iproute2 \
      libdrm-dev libgbm-dev libegl-dev libgles-dev libudev-dev \
      libxcb1-dev libxcb-randr0-dev libxcb-image0-dev libx11-dev libxrandr-dev \
      libwayland-dev wayland-protocols libwayland-bin \
      libgtk-4-dev qt6-base-dev libv4l-dev \
      v4l-utils edid-decode libdrm-tests drm-info kmscube \
      weston wayland-utils xvfb x11-utils x11-xserver-utils xauth mesa-utils \
      mesa-utils-extra vulkan-tools mesa-vulkan-drivers libgl1-mesa-dri vainfo clinfo \
      ffmpeg gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
      pciutils usbutils lshw hwinfo i2c-tools read-edid inxi \
      libcamera-tools imagemagick shellcheck \
 && rm -rf /var/lib/apt/lists/*

# Codecs and plugins needed by examples/shell/vcam-pipelines.sh
RUN apt-get update && apt-get install -y --no-install-recommends \
      gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav \
      gstreamer1.0-x python3-numpy x11-apps fonts-dejavu-core qemu-system-modules-opengl \
 && rm -rf /var/lib/apt/lists/*

# v4l2loopback from the upstream release tag, built for the image's kernel.
ARG V4L2LOOPBACK_VERSION=0.15.3
RUN set -e; KVER=$(basename /lib/modules/*-amd64); \
    mkdir /usr/src/v4l2loopback; \
    curl -fsSL https://github.com/umlaeute/v4l2loopback/archive/refs/tags/v${V4L2LOOPBACK_VERSION}.tar.gz \
      | tar xz -C /usr/src/v4l2loopback --strip-components=1; \
    make -C /usr/src/v4l2loopback KERNELRELEASE= KERNEL_DIR=/lib/modules/$KVER/build v4l2loopback.ko; \
    install -D -m644 /usr/src/v4l2loopback/v4l2loopback.ko /lib/modules/$KVER/updates/v4l2loopback.ko; \
    depmod $KVER; \
    make -C /usr/src/v4l2loopback/utils; \
    install -m755 /usr/src/v4l2loopback/utils/v4l2loopback-ctl /usr/local/bin/

# libVLC examples, headers for the Node.js native module
RUN apt-get update && apt-get install -y --no-install-recommends \
      libnode-dev libvlc-dev vlc-plugin-base vlc-plugin-video-output \
 && rm -rf /var/lib/apt/lists/*

# GPU computing (PoCL runs OpenCL on the CPU), shader compiler, device tree compiler
RUN apt-get update && apt-get install -y --no-install-recommends \
      ocl-icd-opencl-dev opencl-c-headers pocl-opencl-icd libvulkan-dev glslang-tools \
      device-tree-compiler \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /work
