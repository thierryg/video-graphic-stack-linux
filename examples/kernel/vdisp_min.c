// SPDX-License-Identifier: GPL-2.0-only
/*
 * vdisp_min.c - a DRM/KMS driver for a new kind of output: an 800x480 screen
 * behind a transport of your own (USB, SPI, network, FPGA...). Compositors,
 * X.Org and any KMS client use it as a normal monitor.
 *
 * The transport is simulated: vdisp_transfer() copies the damaged lines to a
 * buffer that /dev/vdisp0 exposes. Replace that function to drive hardware.
 *
 *   cat /dev/vdisp0                         one frame per read, XRGB8888
 *   echo 0 > /sys/devices/platform/vdisp_min/plugged      hotplug simulation
 */
#include <linux/delay.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/version.h>
#include <linux/vmalloc.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_damage_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_encoder.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_gem_shmem_helper.h>
#include <drm/drm_managed.h>
#include <drm/drm_modes.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>
#include <drm/drm_vblank.h>

#define VD_W 800
#define VD_H 480
#define VD_STRIDE (VD_W * 4)
#define VD_SIZE (VD_STRIDE * VD_H)

struct vdisp {
	struct drm_device drm;		/* reference-counted, freed by the DRM core */
	struct drm_plane plane;
	struct drm_crtc crtc;
	struct drm_encoder encoder;
	struct drm_connector connector;
	bool plugged;

	struct miscdevice misc;		/* the simulated screen */
	struct mutex lock;		/* protects panel and frames */
	u8 *panel;
	u64 frames;
};

#define to_vdisp(d) container_of(d, struct vdisp, drm)

/* 60 Hz, 800x480 pixels, 154 x 86 mm */
static const struct drm_display_mode vdisp_mode = { DRM_MODE_INIT(60, VD_W, VD_H, 154, 86) };

/* ------------------------------------------------ the transport (yours) */

static void vdisp_transfer(struct vdisp *vd, const void *src, unsigned int pitch,
			   const struct drm_rect *r)
{
	size_t len = drm_rect_width(r) * 4;
	int y;

	mutex_lock(&vd->lock);
	for (y = r->y1; y < r->y2; y++)
		memcpy(vd->panel + y * VD_STRIDE + r->x1 * 4, src + y * pitch + r->x1 * 4, len);
	vd->frames++;
	mutex_unlock(&vd->lock);
	/* A real link takes time: this is what paces the page flips. */
	usleep_range(16000, 16600);
}

/* ------------------------------------------------ plane: pixels */

static int vdisp_plane_check(struct drm_plane *plane, struct drm_atomic_state *state)
{
	struct drm_plane_state *ps = drm_atomic_get_new_plane_state(state, plane);
	struct drm_crtc_state *cs = NULL;

	if (ps->crtc)
		cs = drm_atomic_get_new_crtc_state(state, ps->crtc);
	/* No scaling and no positioning: the plane must cover the screen. */
	return drm_atomic_helper_check_plane_state(ps, cs, DRM_PLANE_NO_SCALING,
						   DRM_PLANE_NO_SCALING, false, false);
}

static void vdisp_plane_update(struct drm_plane *plane, struct drm_atomic_state *state)
{
	struct drm_plane_state *old = drm_atomic_get_old_plane_state(state, plane);
	struct drm_plane_state *new = drm_atomic_get_new_plane_state(state, plane);
	struct drm_shadow_plane_state *shadow = to_drm_shadow_plane_state(new);
	struct drm_rect damage;
	int idx;

	if (!new->fb || !drm_atomic_helper_damage_merged(old, new, &damage))
		return;			/* nothing changed on the screen */
	if (!drm_dev_enter(plane->dev, &idx))
		return;			/* the device was unplugged */
	if (!drm_gem_fb_begin_cpu_access(new->fb, DMA_FROM_DEVICE)) {
		vdisp_transfer(to_vdisp(plane->dev), shadow->data[0].vaddr, new->fb->pitches[0],
			       &damage);
		drm_gem_fb_end_cpu_access(new->fb, DMA_FROM_DEVICE);
	}
	drm_dev_exit(idx);
}

static const struct drm_plane_helper_funcs vdisp_plane_helpers = {
	DRM_GEM_SHADOW_PLANE_HELPER_FUNCS,	/* maps the framebuffer for the CPU */
	.atomic_check = vdisp_plane_check,
	.atomic_update = vdisp_plane_update,
};

static const struct drm_plane_funcs vdisp_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	DRM_GEM_SHADOW_PLANE_FUNCS,
};

static const u32 vdisp_formats[] = { DRM_FORMAT_XRGB8888 };

/* ------------------------------------------------ CRTC: on, off, timing */

static enum drm_mode_status vdisp_mode_valid(struct drm_crtc *crtc,
					     const struct drm_display_mode *mode)
{
	return drm_crtc_helper_mode_valid_fixed(crtc, mode, &vdisp_mode);
}

static void vdisp_crtc_enable(struct drm_crtc *crtc, struct drm_atomic_state *state)
{
	drm_info(crtc->dev, "screen on\n");	/* power up the panel, send the init sequence */
}

static void vdisp_crtc_disable(struct drm_crtc *crtc, struct drm_atomic_state *state)
{
	drm_info(crtc->dev, "screen off\n");
}

static const struct drm_crtc_helper_funcs vdisp_crtc_helpers = {
	.mode_valid = vdisp_mode_valid,
	.atomic_check = drm_crtc_helper_atomic_check,
	.atomic_enable = vdisp_crtc_enable,
	.atomic_disable = vdisp_crtc_disable,
};

static const struct drm_crtc_funcs vdisp_crtc_funcs = {
	.reset = drm_atomic_helper_crtc_reset,
	.destroy = drm_crtc_cleanup,
	.set_config = drm_atomic_helper_set_config,
	.page_flip = drm_atomic_helper_page_flip,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
};

/* ------------------------------------------------ connector: the monitor */

static int vdisp_get_modes(struct drm_connector *connector)
{
	/* A monitor with an EDID would use drm_edid_read_custom() here. */
	return drm_connector_helper_get_modes_fixed(connector, &vdisp_mode);
}

static enum drm_connector_status vdisp_detect(struct drm_connector *connector, bool force)
{
	return READ_ONCE(to_vdisp(connector->dev)->plugged) ? connector_status_connected
							     : connector_status_disconnected;
}

static const struct drm_connector_helper_funcs vdisp_connector_helpers = {
	.get_modes = vdisp_get_modes,
};

static const struct drm_connector_funcs vdisp_connector_funcs = {
	.detect = vdisp_detect,
	.fill_modes = drm_helper_probe_single_connector_modes,
	.reset = drm_atomic_helper_connector_reset,
	.destroy = drm_connector_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
};

/* ------------------------------------------------ DRM driver */

static const struct drm_mode_config_funcs vdisp_mode_funcs = {
	.fb_create = drm_gem_fb_create_with_dirty,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

DEFINE_DRM_GEM_FOPS(vdisp_fops);

static const struct drm_driver vdisp_driver = {
	.driver_features = DRIVER_GEM | DRIVER_MODESET | DRIVER_ATOMIC,
	.fops = &vdisp_fops,
	DRM_GEM_SHMEM_DRIVER_OPS,		/* buffers in system memory */
	.name = "vdisp_min",
	.desc = "Minimal virtual display",
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 14, 0)
	.date = "20261225",
#endif
	.major = 1,
};

/* ------------------------------------------------ simulated screen: /dev/vdisp0 */

static ssize_t vdisp_read(struct file *f, char __user *buf, size_t n, loff_t *pos)
{
	struct vdisp *vd = container_of(f->private_data, struct vdisp, misc);
	ssize_t ret;

	mutex_lock(&vd->lock);
	ret = simple_read_from_buffer(buf, n, pos, vd->panel, VD_SIZE);
	mutex_unlock(&vd->lock);
	return ret;
}

static const struct file_operations vdisp_screen_fops = {
	.owner = THIS_MODULE,
	.read = vdisp_read,
	.llseek = default_llseek,
};

static ssize_t plugged_store(struct device *dev, struct device_attribute *attr, const char *buf,
			     size_t n)
{
	struct vdisp *vd = dev_get_drvdata(dev);
	bool on;

	if (kstrtobool(buf, &on))
		return -EINVAL;
	WRITE_ONCE(vd->plugged, on);
	drm_helper_hpd_irq_event(&vd->drm);	/* calls detect(), then sends a uevent if it changed */
	return n;
}
static DEVICE_ATTR_WO(plugged);

static ssize_t frames_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%llu\n", ((struct vdisp *)dev_get_drvdata(dev))->frames);
}
static DEVICE_ATTR_RO(frames);

static struct attribute *vdisp_attrs[] = { &dev_attr_plugged.attr, &dev_attr_frames.attr, NULL };
ATTRIBUTE_GROUPS(vdisp);

/* ------------------------------------------------ probe and remove */

static void vdisp_free_panel(struct drm_device *drm, void *p)
{
	vfree(p);
}

static int vdisp_probe(struct platform_device *pdev)
{
	struct drm_device *drm;
	struct vdisp *vd;
	int ret;

	vd = devm_drm_dev_alloc(&pdev->dev, &vdisp_driver, struct vdisp, drm);
	if (IS_ERR(vd))
		return PTR_ERR(vd);
	drm = &vd->drm;
	vd->plugged = true;
	mutex_init(&vd->lock);
	vd->panel = vzalloc(VD_SIZE);
	if (!vd->panel)
		return -ENOMEM;
	ret = drmm_add_action_or_reset(drm, vdisp_free_panel, vd->panel);
	if (ret)
		return ret;

	ret = drmm_mode_config_init(drm);
	if (ret)
		return ret;
	drm->mode_config.funcs = &vdisp_mode_funcs;
	drm->mode_config.min_width = drm->mode_config.max_width = VD_W;
	drm->mode_config.min_height = drm->mode_config.max_height = VD_H;
	drm->mode_config.preferred_depth = 24;

	/* Build the pipeline: plane -> CRTC -> encoder -> connector. */
	ret = drm_universal_plane_init(drm, &vd->plane, 0, &vdisp_plane_funcs, vdisp_formats,
				       ARRAY_SIZE(vdisp_formats), NULL, DRM_PLANE_TYPE_PRIMARY, NULL);
	if (ret)
		return ret;
	drm_plane_helper_add(&vd->plane, &vdisp_plane_helpers);
	drm_plane_enable_fb_damage_clips(&vd->plane);
	ret = drm_crtc_init_with_planes(drm, &vd->crtc, &vd->plane, NULL, &vdisp_crtc_funcs, NULL);
	if (ret)
		return ret;
	drm_crtc_helper_add(&vd->crtc, &vdisp_crtc_helpers);
	ret = drm_simple_encoder_init(drm, &vd->encoder, DRM_MODE_ENCODER_NONE);
	if (ret)
		return ret;
	vd->encoder.possible_crtcs = drm_crtc_mask(&vd->crtc);
	ret = drm_connector_init(drm, &vd->connector, &vdisp_connector_funcs, DRM_MODE_CONNECTOR_USB);
	if (ret)
		return ret;
	drm_connector_helper_add(&vd->connector, &vdisp_connector_helpers);
	vd->connector.polled = DRM_CONNECTOR_POLL_HPD;
	ret = drm_connector_attach_encoder(&vd->connector, &vd->encoder);
	if (ret)
		return ret;
	drm_mode_config_reset(drm);
	drm_kms_helper_poll_init(drm);		/* required by drm_helper_hpd_irq_event() */

	vd->misc = (struct miscdevice) {
		.minor = MISC_DYNAMIC_MINOR, .name = "vdisp0", .fops = &vdisp_screen_fops,
		.parent = &pdev->dev, .mode = 0440,
	};
	ret = misc_register(&vd->misc);
	if (ret)
		goto err_poll;
	platform_set_drvdata(pdev, vd);
	ret = drm_dev_register(drm, 0);		/* last: /dev/dri/cardN appears here */
	if (ret)
		goto err_misc;
	return 0;

err_misc:
	misc_deregister(&vd->misc);
err_poll:
	drm_kms_helper_poll_fini(drm);
	return ret;
}

static void vdisp_remove(struct platform_device *pdev)
{
	struct vdisp *vd = platform_get_drvdata(pdev);

	drm_kms_helper_poll_fini(&vd->drm);
	drm_dev_unplug(&vd->drm);		/* clients may still hold the node open */
	drm_atomic_helper_shutdown(&vd->drm);
	misc_deregister(&vd->misc);
}

static struct platform_driver vdisp_platform_driver = {
	.probe = vdisp_probe,
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 11, 0)
	.remove_new = vdisp_remove,
#else
	.remove = vdisp_remove,
#endif
	.driver = { .name = "vdisp_min", .dev_groups = vdisp_groups },
};

static struct platform_device *vdisp_pdev;

static int __init vdisp_init(void)
{
	int ret = platform_driver_register(&vdisp_platform_driver);

	if (ret)
		return ret;
	/* Real hardware is described by USB IDs, PCI IDs or the device tree. */
	vdisp_pdev = platform_device_register_simple("vdisp_min", PLATFORM_DEVID_NONE, NULL, 0);
	if (IS_ERR(vdisp_pdev)) {
		platform_driver_unregister(&vdisp_platform_driver);
		return PTR_ERR(vdisp_pdev);
	}
	return 0;
}

static void __exit vdisp_exit(void)
{
	platform_device_unregister(vdisp_pdev);
	platform_driver_unregister(&vdisp_platform_driver);
}

module_init(vdisp_init);
module_exit(vdisp_exit);
MODULE_DESCRIPTION("Minimal DRM/KMS driver for a new output type");
MODULE_AUTHOR("Linux video and graphics stack book");
MODULE_LICENSE("GPL");
