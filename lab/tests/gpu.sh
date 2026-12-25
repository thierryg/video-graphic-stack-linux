#!/bin/sh
# GPU examples with software implementations: llvmpipe, lavapipe, PoCL. No VM is needed.
cd /work || exit 1
export XDG_RUNTIME_DIR=/tmp LIBGL_ALWAYS_SOFTWARE=1
make -s -C examples/gpu && make -s -C examples/gpu bench 2>/tmp/err | tee results/gpu-software.md
grep -v "^WARNING" /tmp/err
