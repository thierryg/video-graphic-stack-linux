#!/bin/sh
# The six versions of loopctl must behave alike, and agree with v4l2loopback-ctl.
cd /work || exit 1
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/loopctl bin/v4l2-capture bin/vcam-feed & make -s -C examples/cpp bin/loopctl &
    (cd examples/go && go vet ./cmd/loopctl && go build -o bin/ ./cmd/loopctl) & (cd examples/rust && cargo build -q --release --bin loopctl) &
    make -s -C examples/nodejs/native & wait
    exec lab/vm.sh "$0"
fi
modprobe v4l2loopback devices=0
D=/dev/video10
head -c 614400 /dev/zero | tr '\0' 'Q' >/tmp/q.raw          # a frame of 0x51 bytes
scenario() { # every command, with errors
    for c in "version" "add $D name=Test_camera exclusive_caps=1 max_buffers=4 max_openers=5 max_width=1920" \
             "add $D" "list" "query $D" "get-caps $D" "set-caps $D YUYV:640x480@25" "get-caps $D" "get-fps $D" \
             "set-fps $D 30000/1001" "get-fps $D" "list" "timeout-image $D 150 /tmp/q.raw" "add max_buffers=64" "query /dev/video99"; do
        echo "\$ loopctl $c"; "$@" $c 2>/tmp/err; r=$?; [ $r = 0 ] || echo "(failed)"
    done
    # the picture must come back when the producer is gone
    "$@" set-caps $D any; examples/c/bin/vcam-feed $D 640 480 30 15 >/dev/null 2>&1 & sleep 0.3
    timeout 5 examples/c/bin/v4l2-capture $D 640 480 YUYV 20 >/tmp/c.yuv 2>/dev/null
    python3 -c "d=open('/tmp/c.yuv','rb').read(); print('timeout frames:', 'present' if d[-614400:] == b'Q'*614400 else 'MISSING')"
    wait; "$@" set-caps $D any; echo "\$ loopctl delete $D"; "$@" delete $D || echo "(failed)"; "$@" list
}
for v in "C examples/c/bin/loopctl" "C++23 examples/cpp/bin/loopctl" "Go examples/go/bin/loopctl" "Rust examples/rust/target/release/loopctl" \
         "Python python3 examples/python/loopctl.py" "Node.js node examples/nodejs/loopctl.mjs"; do
    n=${v%% *}; scenario ${v#* } >/tmp/o."$n" 2>&1
    if cmp -s /tmp/o.C /tmp/o."$n"; then echo "$n: same output as C"; else echo "$n: DIFFERENT"; diff /tmp/o.C /tmp/o."$n"; fi
done >/tmp/summary
{ cat /tmp/o.C; echo; cat /tmp/summary; echo; echo "# reference: v4l2loopback-ctl"
  examples/c/bin/loopctl add $D name=Test_camera exclusive_caps=1 max_buffers=4 >/dev/null; examples/c/bin/loopctl set-caps $D YUYV:640x480@25
  v4l2loopback-ctl list 2>&1; v4l2loopback-ctl get-caps $D; v4l2loopback-ctl query $D; } | tee results/loopctl.txt
