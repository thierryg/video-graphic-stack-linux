#!/usr/bin/env python3
"""libVLC through ctypes: open a media and save one picture as PNG.

    vlc_snapshot.py MRL out.png [option ...]
    vlc_snapshot.py v4l2:///dev/video10 shot.png :v4l2-width=1280

The complete binding is the python-vlc package; this file shows the calling
convention with no dependency other than libvlc.so.5.
"""
import ctypes
import os
import sys
import time

P = ctypes.c_void_p


def load():
    lib = ctypes.CDLL("libvlc.so.5")
    # Without restype, ctypes truncates 64-bit pointers to int.
    for name, res, args in (
        ("libvlc_new", P, (ctypes.c_int, ctypes.POINTER(ctypes.c_char_p))),
        ("libvlc_media_new_location", P, (P, ctypes.c_char_p)),
        ("libvlc_media_new_path", P, (P, ctypes.c_char_p)),
        ("libvlc_media_add_option", None, (P, ctypes.c_char_p)),
        ("libvlc_media_player_new_from_media", P, (P,)),
        ("libvlc_media_player_play", ctypes.c_int, (P,)),
        ("libvlc_media_player_stop", None, (P,)),
        ("libvlc_media_player_release", None, (P,)),
        ("libvlc_media_release", None, (P,)),
        ("libvlc_release", None, (P,)),
        ("libvlc_video_take_snapshot", ctypes.c_int,
         (P, ctypes.c_uint, ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint)),
    ):
        f = getattr(lib, name)
        f.restype, f.argtypes = res, args
    return lib


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    mrl, out, *options = sys.argv[1:]
    vlc = load()
    args = [b"--quiet", b"--no-audio", *os.environ.get("VLC_ARGS", "").encode().split()]
    inst = vlc.libvlc_new(len(args), (ctypes.c_char_p * len(args))(*args))
    if not inst:
        sys.exit("libvlc_new failed")
    new = vlc.libvlc_media_new_location if "://" in mrl else vlc.libvlc_media_new_path
    media = new(inst, mrl.encode())
    for o in options:
        vlc.libvlc_media_add_option(media, o.encode())
    player = vlc.libvlc_media_player_new_from_media(media)
    vlc.libvlc_media_player_play(player)
    ok = False
    for _ in range(50):         # a snapshot works only once a video output exists
        time.sleep(0.1)
        if vlc.libvlc_video_take_snapshot(player, 0, os.path.abspath(out).encode(), 0, 0) == 0:
            ok = True
            break
    vlc.libvlc_media_player_stop(player)
    vlc.libvlc_media_player_release(player)
    vlc.libvlc_media_release(media)
    vlc.libvlc_release(inst)
    print(f"saved {out}" if ok else "no picture")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
