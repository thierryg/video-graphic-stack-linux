# Integrate an external LCD {#external-lcd}

An "external LCD" is anything from an HDMI monitor to a bare panel with a flat cable. The work depends only on the **interface**.

## Choose the path

| Interface | Typical size | What you need on Linux | Work |
|---|---|---|---|
| HDMI, DisplayPort, USB-C | 5" and more | Nothing; sometimes an EDID correction | Minutes |
| USB with DisplayLink | Any | `udl` (old chips), or `evdi` and a proprietary daemon | Minutes |
| USB, your own device | Any | `gud` protocol: the driver is already in the kernel | Firmware |
| SPI, with a controller (ILI9341, ST7789, ST7735) | 1" to 4" | `panel-mipi-dbi` and a small file, device tree | Hours |
| I²C or SPI, monochrome OLED (SSD1306) | 1" | `ssd130x`, device tree | Hours |
| DPI (parallel RGB) | 4" to 10" | `panel-simple` or `panel-dpi`, device tree | One day |
| LVDS | 7" to 21" | `panel-lvds`, sometimes a bridge | One day |
| MIPI DSI | 2" to 12" | A panel driver with the initialization commands | Days |
| eDP | 11" to 17" | `panel-edp`; identification with EDID | Days |

A PC has no accessible DSI, DPI or SPI. There, use HDMI or eDP controller boards, or USB.

![Software and hardware in the integration of a panel](img/lcd-chain.svg)

## Read the datasheet

Get these numbers before you connect anything:

1. **Interface**: number of lanes, bits per pixel, bit order (JEIDA or VESA for LVDS), polarities.
2. **Timings**: active size, porches, sync width, minimum and maximum pixel clock.
3. **Supplies**: voltages, maximum current, order and delays. The logic level (1.8 V or 3.3 V) must match the SoC.
4. **Backlight**: LED current and voltage. It needs a *constant current* driver and can use more power than the rest. Never connect it to a GPIO.
5. **Initialization**: commands for DSI and SPI.
6. **Pinout of the flat cable**, and the side of the contacts. A cable in the wrong direction can put the backlight voltage on a data line.

`panel_timing.py` computes the rest: clocks, data rate per lane, modeline and device tree node.

```sh
python3 examples/python/panel_timing.py 800 40 20 20 1280 30 4 10 60 24 4
python3 examples/python/panel_timing.py --spi 240 320 32
```

The second command answers a frequent question: a 240×320 display on SPI at 32 MHz reaches at most 26 full frames per second. The driver sends only the damaged area, so
a small animation can be faster.

<!-- include-code: text results/lcd.txt -->

## HDMI and DisplayPort displays

Small HDMI displays often have a wrong or missing EDID. Symptoms: black screen, cropped picture, 1024×768 on an 800×480 panel.

```sh
cat /sys/class/drm/card1-HDMI-A-1/status; edid-decode < /sys/class/drm/card1-HDMI-A-1/edid
```

| Correction | Where | Persistent |
|---|---|---|
| `video=HDMI-A-1:800x480M@60` or `video=HDMI-A-1:e` (force on) | Kernel command line | Yes |
| `drm.edid_firmware=HDMI-A-1:edid/lcd.bin` | Command line, file in `/lib/firmware/edid/` **and in the initramfs** | Yes |
| `edid_override` | `/sys/kernel/debug/dri/N/HDMI-A-1/`, then a new detection | No: for tests |
| `xrandr --newmode`, `--addmode` | X11 session | No |
| Custom mode in the compositor | Sway: `output HDMI-A-1 mode --custom 800x480@60Hz` | Yes |

```sh
sudo sh -c 'cat lcd.bin > /sys/kernel/debug/dri/1/HDMI-A-1/edid_override'
echo detect | sudo tee /sys/class/drm/card1-HDMI-A-1/status
```

An *EDID emulator* plug solves the same problem in hardware, and keeps a server output active without a monitor. The pixel clock of a TMDS link has a minimum of 25 MHz: a small
panel then needs large porches or repeated pixels.

## SPI displays {#spi-lcd}

The controller has its own memory. It refreshes the glass alone, and the CPU sends only changes. `panel-mipi-dbi` works with all the controllers that follow MIPI DBI: no C code is
necessary. It needs a device tree node and a firmware file with the initialization commands.

| Signal | Raspberry Pi pin (GPIO) | Role |
|---|---|---|
| SCLK, MOSI | 23 (GPIO 11), 19 (GPIO 10) | SPI bus |
| CS | 24 (GPIO 8, CE0) | Display selected |
| D/C | 18 (GPIO 24) | 0 = command, 1 = data |
| RESET | 22 (GPIO 25) | Reset |
| LED | 12 (GPIO 18), through a transistor | Backlight |
| Touch CS, IRQ | 26 (GPIO 7, CE1), 11 (GPIO 17) | XPT2046 |

<!-- include-code: dts examples/devicetree/spi-lcd-overlay.dts -->

```sh
sudo python3 examples/python/mipi_dbi_firmware.py examples/devicetree/ili9341-init.txt /lib/firmware/panel.bin
dtc -@ -I dts -O dtb -o spi-lcd.dtbo examples/devicetree/spi-lcd-overlay.dts
sudo cp spi-lcd.dtbo /boot/firmware/overlays/ && echo 'dtoverlay=spi-lcd' | sudo tee -a /boot/firmware/config.txt
# after the reboot
dmesg | grep -iE 'mipi-dbi|spi0'; modetest -c | grep -A3 SPI; drm_info | head -40
```

<!-- include-code: text examples/devicetree/ili9341-init.txt -->
<!-- include-code: python examples/python/mipi_dbi_firmware.py -->

The name of the firmware file is the **first** `compatible` string. Command `0x36` sets the orientation and the color order: if red and blue are exchanged, change its bit 3. Colors
that look like a negative need command `0x21` (inversion on).

Old tutorials use `fbtft` in `drivers/staging`, or a program that copies the framebuffer (`fbcp`). Both are obsolete: they have no KMS, so no compositor.

## DPI and LVDS panels

They have no commands: power, clock and correct timings are enough. If the panel is not in the table of `panel-simple`, describe it in the device tree.

```dts
panel {
	compatible = "example,lcd-800x480", "panel-dpi";
	power-supply = <&vcc_lcd>;
	backlight = <&backlight>;
	width-mm = <154>;
	height-mm = <86>;

	panel-timing {
		clock-frequency = <29232000>;
		hactive = <800>;  hfront-porch = <40>; hsync-len = <48>; hback-porch = <40>;
		vactive = <480>;  vfront-porch = <13>; vsync-len = <1>;  vback-porch = <31>;
		hsync-active = <0>; vsync-active = <0>; de-active = <1>; pixelclk-active = <0>;
	};
	port {
		panel_in: endpoint { remote-endpoint = <&dpi_out>; };
	};
};
```

For LVDS, use `compatible = "vendor,name", "panel-lvds"` and `data-mapping = "vesa-24"`, `"jeida-24"` or `"jeida-18"`. This fragment is an example, not the description of a real panel.

| Picture | Probable cause |
|---|---|
| Shifted, wraps around | Porches, or active size |
| Noise on single pixels | `pixelclk-active`: data is sampled on the wrong edge |
| Dark colors correct, bright colors wrong | LVDS mapping: JEIDA or VESA |
| Bands in gradients | 18-bit panel without dithering |
| Rolls | Sync polarity, or clock out of range |

## DSI panels: write the driver {#panel-driver}

Search `drivers/gpu/drm/panel/` first, by the name of the *controller* (ILI9881C, NT35510, ST7703, HX8394): several panels use the same one, and only the commands differ.

A `drm_panel` driver has four operations. The host calls them in this order:

| Operation | When | Work |
|---|---|---|
| `prepare` | The link is ready, no video | Supplies, reset, initialization commands |
| `enable` | Video runs | Usually nothing; the core then turns on the backlight |
| `disable` | Before the video stops | The core has turned off the backlight |
| `unprepare` | After the video stops | Sleep commands, reset, supplies off |

The backlight must be on only when the picture is correct. This is why the user never sees noise at boot.

<!-- include-code: c examples/kernel/panel_min.c -->
<!-- include-code: dts examples/devicetree/dsi-panel.dts -->

The module compiles without warnings with `W=1` for Linux 6.12, and `dtc` accepts the device trees. We did **not** run them on a panel. Newer kernels prefer
`devm_drm_panel_alloc()` to `drm_panel_init()`.

| Problem | Test |
|---|---|
| Nothing, no error | Is the panel driver bound? `ls /sys/bus/mipi-dsi/devices/*/driver` |
| `deferred probe pending` | `cat /sys/kernel/debug/devices_deferred`: a supply, the backlight or the host is missing |
| Commands time out | Lanes, reset polarity, low-power mode (`MIPI_DSI_MODE_LPM`), clock running too early |
| Picture only after a warm reboot | Reset or supply delays too short |
| Picture half as wide, repeated | Dual-link panel: two DSI hosts |

## Backlight, touch and rotation

```sh
ls /sys/class/backlight/; cat /sys/class/backlight/*/{brightness,max_brightness}
echo 128 | sudo tee /sys/class/backlight/backlight/brightness        # or: brightnessctl set 50%
sudo libinput list-devices; sudo libinput debug-events; sudo evtest   # touch
```

Monitors on a cable have no backlight device: use DDC/CI, `ddcutil setvcp 10 50`.

| Layer | Rotation |
|---|---|
| Console | `fbcon=rotate:1` |
| Panel property | `rotation = <90>` in the device tree, or `video=DSI-1:panel_orientation=right_side_up`: compositors read it |
| Compositor | Sway: `output DSI-1 transform 90` |
| X11 | `xrandr --output DSI-1 --rotate right` |

Touch coordinates must turn with the picture. In the device tree, use `touchscreen-inverted-x`, `touchscreen-swapped-x-y` and `touchscreen-size-x`. In udev, use a matrix, here for 90° clockwise:

```text
# /etc/udev/rules.d/99-touch.rules
ENV{ID_INPUT_TOUCHSCREEN}=="1", ENV{LIBINPUT_CALIBRATION_MATRIX}="0 -1 1 1 0 0"
```

With several screens, also attach the touch device to its output (Sway: `input type:touch map_to_output DSI-1`).

## USB displays

**DisplayLink**: the kernel driver `udl` supports only the USB 2.0 chips. Later chips need the module `evdi` and the closed daemon of the vendor. **GUD** (Generic USB Display) is an open protocol: the
device describes its formats and modes, and the driver `gud` in the kernel does the rest. A small Linux board or a microcontroller can become a display with it. This is the simplest way to a new USB display product without
a new kernel driver. To write one yourself, start from [Chapter 6](#display-driver).

## Integration in a product

1. **Boot**: the firmware shows a logo; `simpledrm` keeps it; Plymouth continues; the real driver takes over without a mode change if it reads the hardware state.
2. **Console**: `vt.global_cursor_default=0 quiet`, and no `fbcon` if the user must not see text.
3. **Application**: a kiosk compositor (`cage`, `weston --shell=kiosk`), or Qt `eglfs` and SDL `kmsdrm` without a compositor.
4. **Power**: DPMS, lower brightness, then suspend. Test 1000 cycles of suspend and resume: the panel sequence fails here first.
5. **Test**: `modetest -s CONNECTOR:800x1280` for color bars, a gradient for the bit depth, a one-pixel frame at the border for the porches, and a moving bar for tearing.
6. **Electromagnetic compatibility**: the pixel clock and its harmonics disturb radios. Spread spectrum or a slightly different clock is often the solution.

<!-- include-code: python examples/python/panel_timing.py -->
