#!/bin/sh
# run.sh - host-side entry point of the lab.
#
#   lab/run.sh build                     build the image
#   lab/run.sh make examples             run a command in the container
#   lab/run.sh vm lab/tests/run-all.sh   run a command in the VM (own kernel)
#
# The tree is streamed in and out with tar rather than bind-mounted, because
# bind mounts fail on some network file systems. Only results/ comes back,
# so independent tests can run in parallel.
set -eu
IMAGE=${IMAGE:-lab/video:trixie}
cd "$(dirname "$0")/.."
[ $# -gt 0 ] || { sed -n '2,12p' "$0"; exit 2; }
if [ "$1" = build ]; then
    exec docker build -t "$IMAGE" lab
fi
if [ "$1" = vm ]; then
    shift
    set -- lab/vm.sh "$@"
fi
kvm=
[ -w /dev/kvm ] && kvm="--device /dev/kvm"
# shellcheck disable=SC2086
tar cf - --exclude='examples/c*/bin' --exclude=examples/go/bin --exclude=examples/gpu/bin --exclude=target lab examples Makefile |
    docker run --rm -i $kvm -e LAB_TIMEOUT -e VM_QEMU="${VM_QEMU:-}" "$IMAGE" sh -c '
        tar xf - && mkdir -p results && { timeout ${LAB_TIMEOUT:-240} "$@" </dev/null >&2; s=$?; tar cf - results; exit $s; }' sh "$@" |
    tar xf -
