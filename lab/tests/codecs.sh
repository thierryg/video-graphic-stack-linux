#!/bin/sh
# Encode the same clip with several codecs: size, speed, quality (SSIM, PSNR).
# The clip is synthetic (moving pattern with noise): use the numbers to compare
# orders of magnitude, and measure your own content before you choose.
#   codecs.sh PART     PART = 1..3, so that the parts can run in parallel
cd /tmp || exit 1
W=1280 H=720 N=90
ffmpeg -v error -f lavfi -i "testsrc2=s=${W}x$H:r=30,noise=alls=6:allf=t+u,format=yuv420p" -frames:v $N -y src.y4m
raw=$((W * H * 3 / 2 * N))
try() { # name file options...
    name=$1 out=$2; shift 2
    s=$(date +%s%N)
    if ! timeout 50 ffmpeg -v error -nostdin -threads 2 -i src.y4m "$@" -y "$out" 2>/tmp/err; then echo "$name|failed: $(tail -n1 /tmp/err | cut -c1-80)"; return; fi
    e=$(date +%s%N); size=$(stat -c %s "$out")
    q=$(ffmpeg -nostdin -i "$out" -i src.y4m -lavfi "[0:v]settb=1/30,setpts=N,format=yuv420p[a];[a]split[a1][a2];[1:v]settb=1/30,setpts=N,split[b1][b2];[a1][b1]ssim;[a2][b2]psnr" -f null - 2>&1 |
        sed -n 's/.*SSIM .*All:\([0-9.]*\).*/\1/p; s/.*PSNR .*average:\([0-9.inf]*\).*/\1/p' | tr '\n' ' ')
    python3 -c "
import sys
size, raw, ns, n = $size, $raw, $((e - s)), $N
q = '$q'.split()
psnr = next((v for v in q if v == 'inf' or float(v) > 1), '?'); ssim = next((v for v in q if v != 'inf' and float(v) <= 1), '?')
print(f'| $name | {size*8*30/n/1e6:.2f} | {raw/size:.0f}:1 | {n/(ns/1e9):.0f} | {psnr[:5]} | {ssim[:6]} |')"
}
case $1 in
1)  try "MPEG-2, q 5" a.m2v -c:v mpeg2video -q:v 5
    try "Motion-JPEG, q 4" a.avi -c:v mjpeg -q:v 4 -pix_fmt yuvj420p
    try "MPEG-4 Part 2, q 5" b.avi -c:v mpeg4 -q:v 5
    try "H.264, x264 veryfast crf 23" a.mp4 -c:v libx264 -preset veryfast -crf 23
    try "H.264, x264 slow crf 23" b.mp4 -c:v libx264 -preset slow -crf 23
    try "H.264, zerolatency crf 23" c.mp4 -c:v libx264 -preset veryfast -tune zerolatency -crf 23
    try "FFV1 (lossless)" a.mkv -c:v ffv1 -level 3
    try "H.264 lossless, qp 0" d.mkv -c:v libx264 -preset veryfast -qp 0 ;;
2)  try "H.265, x265 medium crf 26" e.mp4 -c:v libx265 -preset medium -crf 26 -x265-params log-level=error
    try "VP8, 4 Mbit/s" a.webm -c:v libvpx -b:v 4M -deadline realtime -cpu-used 8
    try "ProRes 422 HQ" a.mov -c:v prores_ks -profile:v 3 -pix_fmt yuv422p10le
    try "DNxHR HQ" b.mov -c:v dnxhd -profile:v dnxhr_hq -pix_fmt yuv422p ;;
3)  try "VP9, crf 33 cpu-used 5" b.webm -c:v libvpx-vp9 -crf 33 -b:v 0 -deadline realtime -cpu-used 5 -row-mt 1
    try "AV1, SVT preset 8 crf 35" b.mkv -c:v libsvtav1 -preset 8 -crf 35
    try "AV1, SVT preset 11 crf 35" c.mkv -c:v libsvtav1 -preset 11 -crf 35
    ffmpeg -hide_banner -encoders 2>/dev/null | grep -E 'vvc|aom|rav1e|apv|jpegxs' ;;
esac
