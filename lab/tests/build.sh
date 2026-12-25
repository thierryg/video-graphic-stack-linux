#!/bin/sh
# Build every example with the toolchains of the image and record versions.
# shellcheck disable=SC2319,SC2069,SC2015
cd /work || exit 1
{
    echo "gcc $(gcc -dumpfullversion), $(rustc --version), $(go version | cut -d' ' -f3), node $(node --version), $(python3 --version)"
    for p in libdrm wayland-client xcb gbm egl gtk4 Qt6Widgets; do echo "$p $(pkg-config --modversion $p)"; done
} >results/versions.txt
rc=0
for d in c cpp; do
    if make -C examples/$d CFLAGS="-O2 -Wall -Wextra -Werror" >"/tmp/$d.log" 2>&1; then echo "build $d: ok"; else echo "build $d: FAILED"; tail -30 "/tmp/$d.log"; rc=1; fi
done
(cd examples/go && go vet ./... && go build -o bin/ ./cmd/... && echo "build go: ok") 2>&1 || rc=1
(cd examples/rust && cargo build --release 2>&1 | tail -15; test -x target/release/v4l2-list && echo "build rust: ok") || { echo "build rust: FAILED"; rc=1; }
make -C examples/kernel KDIR="$(echo /lib/modules/*-amd64/build)" >/tmp/k.log 2>&1 && echo "build kernel module: ok" || { tail -20 /tmp/k.log; rc=1; }
for f in examples/nodejs/*.mjs; do node --check "$f" || rc=1; done
python3 -m py_compile examples/python/*.py || rc=1
shellcheck -S warning examples/shell/*.sh lab/*.sh lab/tests/*.sh || rc=1
exit $rc
