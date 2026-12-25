# Writing a display driver: a new type of output {#display-driver}

This chapter adds a new kind of screen to Linux. The example, `vdisp_min`, is a complete
DRM/KMS driver of about 400 lines. Its transport is simulated, so it runs without hardware:
the pixels that would go to the panel appear in `/dev/vdisp0`. Replace one function to
drive a USB display, an SPI panel, an FPGA or a network link.

![Weston on the `vdisp_min` screen. The picture is read from `/dev/vdisp0`, after the driver](img/vdisp-weston.png)

## Choose the right level first

| Your hardware | Write | Not |
|---|---|---|
| A new panel on an existing DSI, eDP or LVDS port | A `drm_panel` driver, often one table in `panel-simple.c` | A DRM driver |
| A converter chip (DSI to HDMI, for example) | A `drm_bridge` driver | A DRM driver |
| A new display controller in a SoC | A full DRM driver: real vblank, `gem_dma` helpers | |
| A screen behind USB, SPI, I²C or a network | A full DRM driver with *shadow planes* and damage: **this chapter** | fbdev |
| A USB gadget that you design | The *Generic USB Display* protocol: the `gud` host driver exists | A new protocol |
| A virtual screen for a test or for remote access | `vkms`, or a headless or virtual output of the compositor | |
| A new physical connector type | One more `DRM_MODE_CONNECTOR_*` value in the user API; needs agreement of the DRM maintainers and a user | A private value |

A new connector constant is rarely needed: `USB`, `SPI`, `DPI` and `Virtual` exist. User space
must know the value to give it a name. In our test, Weston 14 did not know type `USB` and named
the output `UNNAMED-1`, while the kernel named it `USB-1` in sysfs.

## Objects of the driver

![Objects of `vdisp_min`](img/vdisp-objects.svg)

| Object | Hardware question | Callbacks in `vdisp_min` |
|---|---|---|
| Plane | Which formats, which positions, scaling? | `atomic_check`, `atomic_update` |
| CRTC | Which modes? How to start and stop? | `mode_valid`, `atomic_enable`, `atomic_disable` |
| Encoder | Which link? | None: `DRM_MODE_ENCODER_NONE` |
| Connector | Is a monitor present? Which modes does it have? | `detect`, `get_modes` |

Almost all the other callbacks point to helpers of the DRM core. This is normal: a good
driver contains only what is specific to its hardware.

## Life of a frame

![One frame in `vdisp_min`](img/vdisp-flow.svg)

Points that matter:

**`atomic_check` refuses, `atomic_update` obeys.** The check phase can return an error and
must not touch the hardware. The update phase cannot fail, because the state is already
swapped.

**Shadow planes.** The framebuffer is in ordinary, cacheable memory (GEM *shmem* helpers).
`DRM_GEM_SHADOW_PLANE_HELPER_FUNCS` maps it for the CPU before the update.

**Damage.** A slow link must not transfer the full frame each time. The compositor gives a
list of changed rectangles in the property `FB_DAMAGE_CLIPS`.
`drm_atomic_helper_damage_merged()` returns their bounding box, or the complete plane if
there is no information.

**Unplug.** `drm_dev_enter()` and `drm_dev_exit()` protect the access to the hardware. After
`drm_dev_unplug()`, `drm_dev_enter()` returns false. The structures stay in memory until the
last file is closed.

**Pacing.** A screen without a vblank interrupt completes a flip when the transfer is done.
The example sleeps 16 ms in the transfer to simulate the link; the test measured 51 to 55
flips per second. A driver with an interrupt calls `drm_crtc_handle_vblank()`, and the
helpers send the flip event at the right time.

**Hotplug.** On a connection change, call `drm_helper_hpd_irq_event()`. It calls `detect()`
and sends a uevent only if the status changed. It needs `drm_kms_helper_poll_init()`. A first
version of the driver called `drm_kms_helper_hotplug_event()`, which only sends the uevent:
sysfs continued to show the old status.

## Registration order

1. `devm_drm_dev_alloc()`: a reference-counted `drm_device` inside your structure.
2. `drmm_mode_config_init()`: limits, formats, callbacks.
3. Plane, CRTC, encoder, connector, then the links between them.
4. `drm_mode_config_reset()`: create the initial state.
5. `drm_dev_register()`: **last**. `/dev/dri/cardN` appears and clients can call at once.

## Test it

```sh
make -C examples/kernel                       # needs the kernel headers
sudo modprobe -a drm_shmem_helper drm_kms_helper
sudo insmod examples/kernel/vdisp_min.ko      # in a virtual machine
lab/run.sh lab/tests/drivers.sh display       # or: the complete test in the lab
```

Result of the lab test:

<!-- include-code: text results/vdisp_min.txt -->

In a graphical session, the compositor extends the desktop to the new screen when the module
loads. For a serious driver, also run the IGT GPU Tools: `kms_atomic`, `kms_flip`,
`kms_plane`, `core_hotunplug`.

## From the example to a product

| Need | Change |
|---|---|
| USB link | `usb_driver` instead of `platform_driver`; bulk OUT URBs in `vdisp_transfer()`; call `drm_dev_unplug()` in `disconnect()` |
| SPI panel | `spi_driver`; look at `drm_mipi_dbi` helpers; convert with `drm_fb_xrgb8888_to_rgb565()` |
| Compression | Encode the damage rectangle before the transfer |
| Real monitor | Read the EDID: `drm_edid_read_custom()`, `drm_edid_connector_update()`, `drm_edid_connector_add_modes()` |
| Several modes | Remove the `_fixed` helpers; check the pixel clock in `mode_valid` |
| Text console | `drm_client_setup()` (6.13 and later) or `drm_fbdev_shmem_setup()` |
| Backlight | `devm_backlight_device_register()` |
| Suspend | `drm_mode_config_helper_suspend()` and `_resume()` |
| Slow transfer | Do it in the commit work (as here), never in atomic context |

Upstream requirements: the atomic API only, no fbdev, no new user API without an open-source
user, and tests with IGT.

## Without a kernel module

A user-space alternative can be enough:

- **`evdi`** (out of tree, from DisplayLink): a virtual KMS device whose pixels go to a
  user-space program.
- **`vkms`** with a *writeback* connector: the composed frame returns to memory.
- **Compositor outputs**: `swaymsg create_output`, headless outputs of wlroots and Weston, virtual
  monitors of Mutter (`gnome-remote-desktop`), and then a capture through PipeWire.

## Complete source

<!-- include-code: c examples/kernel/vdisp_min.c -->
