#!/bin/sh
# vm.sh - run a command as root inside the lab kernel, booted with QEMU/KVM.
#
#   lab/vm.sh COMMAND...            (called inside the lab container)
#
# virtme-ng boots the Debian kernel of the image on the container's own root
# file system (writable: the container is disposable), so the guest sees the
# same tools and the same /work directory.
set -eu
kver=$(basename /lib/modules/*-amd64)
kvm=--disable-kvm
[ -w /dev/kvm ] && kvm=
# shellcheck disable=SC2086
exec vng --run "/boot/vmlinuz-$kver" $kvm --cpus "${VM_CPUS:-3}" --memory "${VM_MEM:-2G}" \
    --rw --user root ${VM_QEMU:+--qemu-opts="$VM_QEMU"} --exec "$*"
