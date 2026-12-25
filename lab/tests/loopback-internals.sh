#!/bin/sh
# Observe the internal rules of v4l2loopback described in the book.
cd /work || exit 1
if ! grep -q virtme /proc/cmdline; then
    make -s -C examples/c bin/vcam-feed bin/v4l2-capture bin/vcam-ondemand
    exec lab/vm.sh "$0"
fi
modprobe v4l2loopback devices=0
echo "formats: $(v4l2loopback-ctl add -x 0 /dev/video20 >/dev/null; v4l2-ctl -d /dev/video20 --list-formats | grep -c "\[")"; v4l2loopback-ctl delete /dev/video20
D=/dev/video10 S=/sys/devices/virtual/video4linux/video10 C=examples/c/bin
new() { v4l2loopback-ctl delete $D 2>/dev/null; v4l2loopback-ctl add -x 1 $D >/dev/null; }
ready() { for _ in $(seq 50); do [ "$(cat $S/state)" = capture ] && return; sleep 0.1; done; echo "producer not ready"; }
stop() { kill "$1" 2>/dev/null; sleep 0.4; }
{
echo "# 1. two consumers at the same time"
new; $C/vcam-feed $D 640 480 30 & p=$!; ready
timeout 6 $C/v4l2-capture $D 640 480 YUYV 60 2>/tmp/a >/dev/null & a=$!
sleep 0.5; timeout 6 $C/v4l2-capture $D 640 480 YUYV 10 2>/tmp/b >/dev/null
wait $a; echo "first:  $(tail -n1 /tmp/a)"; echo "second: $(tail -n1 /tmp/b)"
echo; echo "# 2. two producers"
timeout 3 $C/vcam-feed $D 640 480 30 2>&1 | tail -n1
echo; echo "# 3. slow consumer (10 reads per second, producer at 30): sequence numbers"
python3 - <<'P'
import fcntl, mmap, os, struct, sys, time
sys.path.insert(0, "/work/examples/python")
fd = os.open("/dev/video10", os.O_RDWR)
B = 88
def req(n, d): return fcntl.ioctl(fd, n, bytearray(d), True)
def ioc(n, d):
    b = bytearray(d); fcntl.ioctl(fd, n, b); return b
WR = lambda nr, sz: 0xC0000000 | sz << 16 | ord("V") << 8 | nr
W = lambda nr, sz: 0x40000000 | sz << 16 | ord("V") << 8 | nr
r = ioc(WR(8, 20), struct.pack("5I", 4, 1, 1, 0, 0))
print("REQBUFS: asked 4, got", struct.unpack_from("I", r)[0])
ioc(W(18, 4), struct.pack("i", 1))
seq = []
for _ in range(8):
    b = bytearray(B); struct.pack_into("II", b, 0, 0, 1); struct.pack_into("I", b, 60, 1)
    b = ioc(WR(17, B), b); seq.append(struct.unpack_from("I", b, 56)[0]); ioc(WR(15, B), b); time.sleep(0.1)
print("sequence:", *[s - seq[0] for s in seq])
P
stop $p
echo; echo "# 4. producer exits after 30 frames, consumer wants 35, 4 seconds allowed"
for t in 0 200; do
    new; v4l2-ctl -d $D -c timeout=$t
    $C/vcam-feed $D 640 480 30 30 & p=$!; ready
    timeout 4 $C/v4l2-capture $D 640 480 YUYV 35 >/tmp/t.yuv 2>/dev/null; r=$?; stop $p
    python3 -c "
d = open('/tmp/t.yuv', 'rb').read(); n = len(d) // 614400
print('timeout=$t: exit $r,', n, 'frames received,', sum(not any(d[i*614400:i*614400+4096]) for i in range(n)), 'of them the (zero) timeout image')"
done
echo; echo "# 5. sustain_framerate: producer at 5 fps, nominal 30 fps"
for s in 0 1; do
    new; v4l2-ctl -d $D -c sustain_framerate=$s
    $C/vcam-feed $D 640 480 5 & p=$!; ready; v4l2loopback-ctl set-fps $D 30 >/dev/null 2>&1
    printf 'sustain_framerate=%s: ' $s; timeout 9 $C/v4l2-capture $D 640 480 YUYV 20 2>&1 >/dev/null | tail -n1; stop $p
done
echo; echo "# 6. keep_format: format and state survive the producer"
for k in 0 1; do
    new; $C/vcam-feed $D 640 480 30 & p=$!; ready; v4l2-ctl -d $D -c keep_format=$k; stop $p
    echo "keep_format=$k: state=$(cat $S/state) format=$(cat $S/format)"
done
echo; echo "# 7. on-demand producer"
new; timeout 9 $C/vcam-ondemand $D 6 & p=$!; ready; sleep 1.5
timeout 4 $C/v4l2-capture $D 640 480 YUYV 60 2>&1 >/dev/null | tail -n1; wait $p
} 2>&1 | tee results/loopback-internals.txt
