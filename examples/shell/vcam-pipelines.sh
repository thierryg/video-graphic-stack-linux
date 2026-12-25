#!/bin/sh
# vcam-pipelines.sh - complete injection and extraction pipelines around
# v4l2loopback, each one in an FFmpeg and a GStreamer version.
#
#   ./vcam-pipelines.sh [-n] ENGINE PIPELINE
#
#   ENGINE    ffmpeg | gst
#   -n        print the command instead of running it
#
# Injection (SRC -> SINK)
#   test      synthetic pattern
#   raw       webcam, uncompressed YUYV
#   mjpeg     webcam, Motion-JPEG decoded in software
#   h264      webcam with an H.264 output (for example Logitech C920)
#   mirror    webcam, flipped horizontally
#   text      webcam with a title and a clock
#   zoom      webcam, center crop, then scaled back to full size
#   blur      webcam, whole picture blurred (privacy)
#   green     webcam with a green screen replaced by $IMAGE
#   screen    X11 desktop
#   pip       X11 desktop with the webcam in a corner
#   mosaic    two webcams side by side (SRC and SRC2)
#   file      video file $FILE in an endless loop
#   image     still picture $IMAGE
#   rtp       H.264 over RTP/UDP received on port $PORT
#   rtsp      network camera $URL
#   fanout    one webcam to two virtual cameras (SINK and SINK2)
#   record    webcam to SINK and, at the same time, to $OUT
# Extraction (SINK is read as a camera)
#   tofile    virtual camera to $OUT (H.264, MP4)
#   tortp     virtual camera to RTP/UDP $HOST:$PORT
#   view      virtual camera in a window
#
# Variables and defaults:
#   SRC=/dev/video0 SRC2=/dev/video2 SINK=/dev/video10 SINK2=/dev/video11
#   W=1280 H=720 FPS=30 IMAGE=background.png FILE=input.mp4 OUT=out.mp4
#   HOST=127.0.0.1 PORT=5004 URL=rtsp://camera.local/stream
#   LIMIT=N       stop after about N frames (tests)
set -eu

SRC=${SRC:-/dev/video0} SRC2=${SRC2:-/dev/video2}
SINK=${SINK:-/dev/video10} SINK2=${SINK2:-/dev/video11}
W=${W:-1280} H=${H:-720} FPS=${FPS:-30} LIMIT=${LIMIT:-}
IMAGE=${IMAGE:-background.png} FILE=${FILE:-input.mp4} OUT=${OUT:-out.mp4}
HOST=${HOST:-127.0.0.1} PORT=${PORT:-5004} URL=${URL:-rtsp://camera.local/stream}
DISPLAY=${DISPLAY:-:0}

usage() { sed -n '2,41p' "$0"; exit 2; }
dry=
[ "${1:-}" = -n ] && { dry=1; shift; }
[ $# -eq 2 ] || usage

run() {
    if [ -n "$dry" ]; then
        for a in "$@"; do
            case $a in
            *[!A-Za-z0-9_./:=,@%+-]*) printf "'%s' " "$a" ;;
            *) printf '%s ' "$a" ;;
            esac
        done
        echo
    else
        exec "$@"
    fi
}

# ---------------------------------------------------------------- FFmpeg
# yuv420p is the format that every browser and conferencing tool accepts.
ff() { run ffmpeg -hide_banner -nostdin -loglevel warning "$@"; }
ffpipe() {
    lim=${LIMIT:+-frames:v $LIMIT}
    cam="-f v4l2 -framerate $FPS -video_size ${W}x$H"
    out="-pix_fmt yuv420p -f v4l2"
    # The variables above are option lists: word splitting is intended.
    # shellcheck disable=SC2086
    case $1 in
    test)   ff -re -f lavfi -i "testsrc2=size=${W}x$H:rate=$FPS" $lim $out "$SINK" ;;
    raw)    ff $cam -input_format yuyv422 -i "$SRC" $lim $out "$SINK" ;;
    mjpeg)  ff $cam -input_format mjpeg -i "$SRC" $lim -vf scale=out_range=tv $out "$SINK" ;;
    h264)   ff $cam -input_format h264 -i "$SRC" $lim $out "$SINK" ;;
    mirror) ff $cam -i "$SRC" $lim -vf hflip $out "$SINK" ;;
    text)   ff $cam -i "$SRC" $lim -vf "drawtext=text='Room 12  %{localtime\\:%X}':x=20:y=h-60:fontsize=36:fontcolor=white:box=1:boxcolor=black@0.5:boxborderw=8" $out "$SINK" ;;
    zoom)   ff $cam -i "$SRC" $lim -vf "crop=iw/2:ih/2,scale=$W:$H:flags=bicubic" $out "$SINK" ;;
    blur)   ff $cam -i "$SRC" $lim -vf "boxblur=20:2" $out "$SINK" ;;
    green)  ff $cam -i "$SRC" -loop 1 -framerate "$FPS" -i "$IMAGE" $lim -filter_complex \
                "[0:v]chromakey=0x00ff00:0.15:0.08[fg];[1:v]scale=$W:${H}[bg];[bg][fg]overlay=shortest=1" $out "$SINK" ;;
    screen) ff -f x11grab -framerate "$FPS" -i "$DISPLAY" $lim \
                -vf "scale=$W:$H:force_original_aspect_ratio=decrease,pad=$W:$H:(ow-iw)/2:(oh-ih)/2" $out "$SINK" ;;
    pip)    ff -thread_queue_size 64 -f x11grab -framerate "$FPS" -i "$DISPLAY" \
                -thread_queue_size 64 $cam -i "$SRC" $lim -filter_complex \
                "[0:v]scale=$W:${H}[a];[1:v]scale=$((W / 4)):-2[b];[a][b]overlay=W-w-20:H-h-20" $out "$SINK" ;;
    mosaic) ff -thread_queue_size 64 $cam -i "$SRC" -thread_queue_size 64 $cam -i "$SRC2" $lim -filter_complex \
                "[0:v]scale=$((W / 2)):-2[a];[1:v]scale=$((W / 2)):-2[b];[a][b]hstack,pad=$W:$H:0:(oh-ih)/2" $out "$SINK" ;;
    file)   ff -re -stream_loop -1 -i "$FILE" $lim -an \
                -vf "scale=$W:$H:force_original_aspect_ratio=decrease,pad=$W:$H:(ow-iw)/2:(oh-ih)/2,fps=$FPS" $out "$SINK" ;;
    image)  ff -re -loop 1 -framerate "$FPS" -i "$IMAGE" $lim -vf "scale=$W:$H" $out "$SINK" ;;
    rtp)    # FFmpeg needs a session description to interpret RTP packets.
            sdp=${TMPDIR:-/tmp}/vcam-$PORT.sdp
            printf 'v=0\no=- 0 0 IN IP4 127.0.0.1\ns=vcam\nc=IN IP4 0.0.0.0\nt=0 0\nm=video %s RTP/AVP 96\na=rtpmap:96 H264/90000\n' "$PORT" >"$sdp"
            ff -protocol_whitelist file,udp,rtp -fflags nobuffer -flags low_delay -i "$sdp" $lim \
                -vf "scale=$W:$H" $out "$SINK" ;;
    rtsp)   ff -rtsp_transport tcp -fflags nobuffer -flags low_delay -i "$URL" $lim -an -vf "scale=$W:$H" $out "$SINK" ;;
    fanout) ff $cam -i "$SRC" -filter_complex "[0:v]split=2[a][b]" \
                -map "[a]" $lim $out "$SINK" -map "[b]" $lim $out "$SINK2" ;;
    record) ff -y $cam -i "$SRC" -filter_complex "[0:v]split=2[a][b]" -map "[a]" $lim $out "$SINK" \
                -map "[b]" $lim -c:v libx264 -preset veryfast -pix_fmt yuv420p "$OUT" ;;
    tofile) ff -y -f v4l2 -i "$SINK" $lim -c:v libx264 -preset veryfast -crf 23 -pix_fmt yuv420p "$OUT" ;;
    tortp)  ff -f v4l2 -i "$SINK" $lim -c:v libx264 -preset ultrafast -tune zerolatency -g "$FPS" -pix_fmt yuv420p \
                -bsf:v dump_extra -f rtp "rtp://$HOST:$PORT" ;;
    view)   run ffplay -hide_banner -f v4l2 -fflags nobuffer "$SINK" ;;
    *) usage ;;
    esac
}

# ------------------------------------------------------------- GStreamer
gst() { run gst-launch-1.0 -q -e "$@"; }
gstpipe() {
    n=${LIMIT:+num-buffers=$LIMIT}
    size=width=$W,height=$H
    raw="video/x-raw,$size,framerate=$FPS/1"
    i420="videoconvert ! video/x-raw,format=I420"
    # drop-allocation hides the sink's buffer pool from upstream elements.
    # Older GStreamer versions need it with v4l2loopback; 1.26 works without it.
    sink="$i420 ! identity drop-allocation=true ! v4l2sink sync=false device"
    fit="videoscale add-borders=true ! video/x-raw,$size,pixel-aspect-ratio=1/1"
    # shellcheck disable=SC2086
    case $1 in
    test)   gst videotestsrc is-live=true pattern=smpte $n ! "$raw" ! timeoverlay ! $sink="$SINK" ;;
    raw)    gst v4l2src device="$SRC" $n ! "$raw,format=YUY2" ! $sink="$SINK" ;;
    mjpeg)  gst v4l2src device="$SRC" $n ! "image/jpeg,$size,framerate=$FPS/1" ! jpegdec ! $sink="$SINK" ;;
    h264)   gst v4l2src device="$SRC" $n ! "video/x-h264,$size,framerate=$FPS/1" ! h264parse ! avdec_h264 ! $sink="$SINK" ;;
    mirror) gst v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! videoflip video-direction=horiz ! $sink="$SINK" ;;
    text)   gst v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! clockoverlay text="Room 12" halignment=left valignment=bottom \
                shaded-background=true font-desc="Sans 24" ! $sink="$SINK" ;;
    zoom)   gst v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! \
                videocrop left=$((W / 4)) right=$((W / 4)) top=$((H / 4)) bottom=$((H / 4)) ! \
                videoscale ! "video/x-raw,$size" ! $sink="$SINK" ;;
    blur)   gst v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! "video/x-raw,format=AYUV" ! gaussianblur sigma=6 ! $sink="$SINK" ;;
    green)  gst compositor name=c background=black ! "$raw" ! $sink="$SINK" \
                filesrc location="$IMAGE" ! decodebin ! videoconvert ! videoscale ! "video/x-raw,$size" ! imagefreeze is-live=true ! "$raw" ! c.sink_0 \
                v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! alpha method=green ! c.sink_1 ;;
    screen) gst ximagesrc display-name="$DISPLAY" use-damage=false $n ! "video/x-raw,framerate=$FPS/1" ! videoconvert ! $fit ! $sink="$SINK" ;;
    pip)    gst compositor name=c sink_1::xpos=$((W * 3 / 4 - 20)) sink_1::ypos=$((H * 3 / 4 - 20)) ! "$raw" ! $sink="$SINK" \
                ximagesrc display-name="$DISPLAY" use-damage=false $n ! "video/x-raw,framerate=$FPS/1" ! videoconvert ! videoscale ! "video/x-raw,$size" ! queue ! c.sink_0 \
                v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! videoscale ! "video/x-raw,width=$((W / 4)),height=$((H / 4))" ! queue ! c.sink_1 ;;
    mosaic) gst compositor name=c sink_1::xpos=$((W / 2)) ! "$raw" ! $sink="$SINK" \
                v4l2src device="$SRC" $n ! "$raw" ! videoconvert ! videoscale ! "video/x-raw,width=$((W / 2)),height=$((H / 2))" ! queue ! c.sink_0 \
                v4l2src device="$SRC2" $n ! "$raw" ! videoconvert ! videoscale ! "video/x-raw,width=$((W / 2)),height=$((H / 2))" ! queue ! c.sink_1 ;;
    file)   # multifilesrc restarts the file; MPEG-TS and raw H.264 tolerate the seam, MP4 does not.
            gst multifilesrc location="$FILE" loop=true ! tsdemux ! h264parse ! avdec_h264 ! identity sync=true ${LIMIT:+eos-after=$LIMIT} ! \
                videoconvert ! $fit ! $sink="$SINK" ;;
    image)  gst filesrc location="$IMAGE" ! decodebin ! videoconvert ! videoscale ! "video/x-raw,$size" ! imagefreeze is-live=true $n ! "$raw" ! $sink="$SINK" ;;
    rtp)    gst udpsrc port="$PORT" caps="application/x-rtp,media=video,encoding-name=H264,payload=96,clock-rate=90000" ! \
                rtpjitterbuffer latency=50 ! rtph264depay ! h264parse ! avdec_h264 ! identity ${LIMIT:+eos-after=$LIMIT} ! videoconvert ! $fit ! $sink="$SINK" ;;
    rtsp)   gst rtspsrc location="$URL" latency=100 protocols=tcp ! rtph264depay ! h264parse ! avdec_h264 ! videoconvert ! $fit ! $sink="$SINK" ;;
    fanout) gst v4l2src device="$SRC" $n ! "$raw" ! $i420 ! tee name=t \
                t. ! queue leaky=downstream ! identity drop-allocation=true ! v4l2sink sync=false device="$SINK" \
                t. ! queue leaky=downstream ! identity drop-allocation=true ! v4l2sink sync=false device="$SINK2" ;;
    record) gst v4l2src device="$SRC" $n ! "$raw" ! $i420 ! tee name=t \
                t. ! queue leaky=downstream ! identity drop-allocation=true ! v4l2sink sync=false device="$SINK" \
                t. ! queue ! x264enc speed-preset=veryfast tune=zerolatency ! h264parse ! mp4mux ! filesink location="$OUT" ;;
    tofile) gst v4l2src device="$SINK" $n ! videoconvert ! x264enc speed-preset=veryfast tune=zerolatency ! h264parse ! mp4mux ! filesink location="$OUT" ;;
    tortp)  gst v4l2src device="$SINK" $n ! videoconvert ! x264enc tune=zerolatency speed-preset=ultrafast key-int-max="$FPS" ! \
                rtph264pay config-interval=1 pt=96 ! udpsink host="$HOST" port="$PORT" ;;
    view)   gst v4l2src device="$SINK" ! videoconvert ! autovideosink sync=false ;;
    *) usage ;;
    esac
}

case $1 in
ffmpeg) ffpipe "$2" ;;
gst) gstpipe "$2" ;;
*) usage ;;
esac
