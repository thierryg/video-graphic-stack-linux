// SPDX-License-Identifier: GPL-2.0-only
/*
 * panel_min.c - driver for a MIPI DSI panel (fictional, 800x1280, 4 lanes).
 *
 * A panel driver knows three things: the power sequence, the initialization
 * commands and the timings. The display controller does the rest.
 * Device tree: examples/devicetree/dsi-panel.dts. Compiled in the lab, but not run:
 * the virtual machine has no DSI host.
 */
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/regulator/consumer.h>
#include <video/mipi_display.h>
#include <drm/drm_connector.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

struct panel_min {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator *supply;
	struct gpio_desc *reset;
	enum drm_panel_orientation orientation;
};

static inline struct panel_min *to_panel_min(struct drm_panel *panel)
{
	return container_of(panel, struct panel_min, panel);
}

/* total 880 x 1324, 69.907 MHz: python/panel_timing.py 800 40 20 20 1280 30 4 10 */
static const struct drm_display_mode panel_min_mode = {
	.clock = 69907,
	.hdisplay = 800, .hsync_start = 840, .hsync_end = 860, .htotal = 880,
	.vdisplay = 1280, .vsync_start = 1310, .vsync_end = 1314, .vtotal = 1324,
	.width_mm = 107, .height_mm = 172,
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
};

/* prepare: power, reset, initialization. The link is on, but there is no video yet. */
static int panel_min_prepare(struct drm_panel *panel)
{
	struct panel_min *p = to_panel_min(panel);
	struct mipi_dsi_multi_context ctx = { .dsi = p->dsi };	/* keeps the first error */
	int ret = regulator_enable(p->supply);

	if (ret)
		return ret;
	msleep(20);				/* t1: supply stable to reset released */
	gpiod_set_value_cansleep(p->reset, 0);	/* logical value: 0 = not in reset */
	msleep(120);				/* t2: reset to first command */

	mipi_dsi_dcs_write_seq_multi(&ctx, 0xb0, 0x5a, 0x03);	/* vendor command: from the datasheet */
	mipi_dsi_dcs_set_pixel_format_multi(&ctx, MIPI_DCS_PIXEL_FMT_24BIT);
	mipi_dsi_dcs_exit_sleep_mode_multi(&ctx);
	mipi_dsi_msleep(&ctx, 120);		/* the DCS standard requires 120 ms here */
	mipi_dsi_dcs_set_display_on_multi(&ctx);
	mipi_dsi_msleep(&ctx, 20);
	if (ctx.accum_err) {
		gpiod_set_value_cansleep(p->reset, 1);
		regulator_disable(p->supply);
	}
	return ctx.accum_err;
}

/* The reverse order. The core turns the backlight off before. */
static int panel_min_unprepare(struct drm_panel *panel)
{
	struct panel_min *p = to_panel_min(panel);
	struct mipi_dsi_multi_context ctx = { .dsi = p->dsi };

	mipi_dsi_dcs_set_display_off_multi(&ctx);
	mipi_dsi_dcs_enter_sleep_mode_multi(&ctx);
	mipi_dsi_msleep(&ctx, 120);
	gpiod_set_value_cansleep(p->reset, 1);
	regulator_disable(p->supply);
	return 0;
}

static int panel_min_get_modes(struct drm_panel *panel, struct drm_connector *connector)
{
	struct drm_display_mode *mode = drm_mode_duplicate(connector->dev, &panel_min_mode);

	if (!mode)
		return -ENOMEM;
	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);
	connector->display_info.width_mm = mode->width_mm;	/* gives the density */
	connector->display_info.height_mm = mode->height_mm;
	connector->display_info.bpc = 8;
	return 1;						/* number of modes */
}

static enum drm_panel_orientation panel_min_get_orientation(struct drm_panel *panel)
{
	return to_panel_min(panel)->orientation;
}

static const struct drm_panel_funcs panel_min_funcs = {
	.prepare = panel_min_prepare,
	.unprepare = panel_min_unprepare,
	.get_modes = panel_min_get_modes,
	.get_orientation = panel_min_get_orientation,
};

static int panel_min_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct panel_min *p = devm_kzalloc(dev, sizeof(*p), GFP_KERNEL);
	int ret;

	if (!p)
		return -ENOMEM;
	p->dsi = dsi;
	p->supply = devm_regulator_get(dev, "power");
	if (IS_ERR(p->supply))
		return dev_err_probe(dev, PTR_ERR(p->supply), "no supply\n");
	p->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);	/* start in reset */
	if (IS_ERR(p->reset))
		return dev_err_probe(dev, PTR_ERR(p->reset), "no reset line\n");
	ret = of_drm_get_panel_orientation(dev->of_node, &p->orientation);
	if (ret)
		return ret;

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST | MIPI_DSI_MODE_LPM;
	mipi_dsi_set_drvdata(dsi, p);

	drm_panel_init(&p->panel, dev, &panel_min_funcs, DRM_MODE_CONNECTOR_DSI);
	p->panel.prepare_prev_first = true;	/* the DSI host must run before our commands */
	ret = drm_panel_of_backlight(&p->panel);
	if (ret)
		return dev_err_probe(dev, ret, "no backlight\n");
	drm_panel_add(&p->panel);
	ret = mipi_dsi_attach(dsi);		/* now the host can bind the display */
	if (ret)
		drm_panel_remove(&p->panel);
	return ret;
}

static void panel_min_remove(struct mipi_dsi_device *dsi)
{
	struct panel_min *p = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&p->panel);
}

static const struct of_device_id panel_min_of_match[] = {
	{ .compatible = "example,panel-800x1280" },
	{ }
};
MODULE_DEVICE_TABLE(of, panel_min_of_match);

static struct mipi_dsi_driver panel_min_driver = {
	.probe = panel_min_probe,
	.remove = panel_min_remove,
	.driver = { .name = "panel_min", .of_match_table = panel_min_of_match },
};
module_mipi_dsi_driver(panel_min_driver);

MODULE_DESCRIPTION("Minimal MIPI DSI panel driver");
MODULE_AUTHOR("Linux video and graphics stack book");
MODULE_LICENSE("GPL");
