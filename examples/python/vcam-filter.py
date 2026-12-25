#!/usr/bin/env python3
"""Webcam -> your own Python filter -> v4l2loopback.

FFmpeg decodes the camera and encodes for the loopback; Python sees plain RGB
frames in between. Replace process() with a segmentation model, a face
tracker, a watermark... NumPy is optional but strongly recommended.

    vcam-filter.py /dev/video0 /dev/video10 -s 640x480 -r 30 -f mirror
"""
import argparse
import subprocess
import sys

try:
    import numpy as np
except ImportError:
    np = None


def process(frame, w, h, name):
    if name == "none":
        return frame
    if name == "negative":
        return frame.translate(NEGATIVE)
    if np is None:
        sys.exit(f"the filter '{name}' needs NumPy")
    a = np.frombuffer(frame, np.uint8).reshape(h, w, 3)
    if name == "mirror":
        a = a[:, ::-1]
    elif name == "gray":
        a = np.repeat((a @ np.array([.2126, .7152, .0722])).astype(np.uint8)[..., None], 3, 2)
    elif name == "pixelate":
        a = a[::16, ::16].repeat(16, 0).repeat(16, 1)[:h, :w]
    return a.tobytes()


NEGATIVE = bytes(255 - i for i in range(256))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source")
    ap.add_argument("sink")
    ap.add_argument("-s", "--size", default="640x480")
    ap.add_argument("-r", "--rate", default="30")
    ap.add_argument("-f", "--filter", default="mirror", choices=["none", "negative", "mirror", "gray", "pixelate"])
    ap.add_argument("-n", "--count", type=int, default=0, help="stop after N frames")
    a = ap.parse_args()
    w, h = (int(v) for v in a.size.split("x"))
    ff = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-nostdin"]
    raw = ["-f", "rawvideo", "-pix_fmt", "rgb24", "-video_size", a.size, "-framerate", a.rate]
    src = subprocess.Popen(ff + ["-f", "v4l2", "-framerate", a.rate, "-video_size", a.size, "-i", a.source,
                                 "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    dst = subprocess.Popen(ff + raw + ["-i", "-", "-pix_fmt", "yuv420p", "-f", "v4l2", a.sink],
                           stdin=subprocess.PIPE)
    n, size = 0, w * h * 3
    try:
        while not a.count or n < a.count:
            frame = src.stdout.read(size)
            if len(frame) < size:
                break
            dst.stdin.write(process(frame, w, h, a.filter))
            n += 1
    except (KeyboardInterrupt, BrokenPipeError):
        pass
    finally:
        src.terminate()
        src.stdout.close()
        try:
            dst.stdin.close()
        except BrokenPipeError:
            pass
        dst.wait()
        src.wait()
    print(f"{n} frames")
    return 0 if n else 1


if __name__ == "__main__":
    sys.exit(main())
