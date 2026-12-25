# Annex C. Cheat sheet {#cheat-sheet .unnumbered}

## What do I have? {.unnumbered}

| Goal | Command |
|---|---|
| Cameras | `v4l2-ctl --list-devices` |
| Formats of a camera | `v4l2-ctl -d /dev/video0 --list-formats-ext` |
| Webcams on USB | `lsusb -t \| grep -i video` |
| Who uses it | `sudo fuser -v /dev/video*` |
| Outputs | `grep . /sys/class/drm/card*-*/status` |
| Monitor | `edid-decode /sys/class/drm/card1-HDMI-A-1/edid` |
| GPU and driver | `lspci -nnk -d ::03xx` |
| Renderer | `glxinfo -B`, `eglinfo -B`, `vulkaninfo --summary` |
| Video decoding | `vainfo` |
| Session | `echo $XDG_SESSION_TYPE $XDG_CURRENT_DESKTOP` |
| Everything | `examples/shell/hw-inventory.sh` |

## Virtual camera in four commands {.unnumbered}

```sh
sudo modprobe v4l2loopback video_nr=10 card_label="Virtual Camera" exclusive_caps=1
ffmpeg -f v4l2 -input_format mjpeg -video_size 1280x720 -i /dev/video0 -vf hflip -pix_fmt yuv420p -f v4l2 /dev/video10 &
v4l2-ctl -d /dev/video10 --info | grep -A3 'Device Caps'      # must say Video Capture
xdg-open http://localhost:8000/camera.html                     # served from examples/web
```

## Outputs {.unnumbered}

| Goal | X11 | GNOME | KDE | wlroots |
|---|---|---|---|---|
| List | `xrandr` | `gdctl show` | `kscreen-doctor -o` | `wlr-randr` |
| Mode | `xrandr --output O --mode M --rate R` | `gdctl set` | `kscreen-doctor output.O.mode.M@R` | `wlr-randr --output O --mode M@RHz` |
| Capture | `ffmpeg -f x11grab` | Portal | Portal | `grim`, `wf-recorder` |

## Test without hardware {.unnumbered}

| Need | Command |
|---|---|
| Camera | `modprobe vivid` |
| USB webcam | `examples/kernel/gadget-setup.sh plug` in a virtual machine |
| Screen | `modprobe vkms`, or `examples/kernel/vdisp_min.c` |
| Compositor | `weston --backend=headless` |
| X server | `Xvfb :9 -screen 0 1920x1080x24` |
| Picture | `gst-launch-1.0 videotestsrc ! autovideosink` |

## ioctl numbers of v4l2loopback {.unnumbered}

| Request | Value |
|---|---|
| `VERSION` | `0x80047e00` |
| `ADD` | `0x40487e01` |
| `REMOVE` | `0x40047e02` |
| `QUERY` | `0xc0487e03` |
