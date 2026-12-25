/* drm-enum.c - walk the KMS objects: connector -> encoder -> CRTC -> planes.
 *
 *   cc -O2 -Wall -Wextra -o drm-enum drm-enum.c $(pkg-config --cflags --libs libdrm)
 *   ./drm-enum
 *
 * Read-only: it needs access to /dev/dri/card*, but not DRM master.
 */
#include <drm_fourcc.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static uint64_t prop_value(int fd, uint32_t id, uint32_t type, const char *name)
{
	drmModeObjectProperties *props = drmModeObjectGetProperties(fd, id, type);
	uint64_t v = UINT64_MAX;

	for (uint32_t i = 0; props && i < props->count_props; i++) {
		drmModePropertyRes *p = drmModeGetProperty(fd, props->props[i]);

		if (p && !strcmp(p->name, name))
			v = props->prop_values[i];
		drmModeFreeProperty(p);
	}
	drmModeFreeObjectProperties(props);
	return v;
}

static void connectors(int fd, drmModeRes *res)
{
	for (int i = 0; i < res->count_connectors; i++) {
		/* The "Current" variant does not force a slow EDID probe. */
		drmModeConnector *c = drmModeGetConnectorCurrent(fd, res->connectors[i]);

		if (!c)
			continue;
		const char *t = drmModeGetConnectorTypeName(c->connector_type);

		printf("  connector %u %s-%u: %s, %ux%u mm, %d modes", c->connector_id,
		       t ? t : "Unknown", c->connector_type_id,
		       c->connection == DRM_MODE_CONNECTED ? "connected" :
		       c->connection == DRM_MODE_DISCONNECTED ? "disconnected" : "unknown",
		       c->mmWidth, c->mmHeight, c->count_modes);
		drmModeEncoder *e = c->encoder_id ? drmModeGetEncoder(fd, c->encoder_id) : NULL;

		if (e)
			printf(", encoder %u -> CRTC %u", e->encoder_id, e->crtc_id);
		putchar('\n');
		drmModeFreeEncoder(e);
		for (int m = 0; m < c->count_modes && m < 5; m++) {
			drmModeModeInfo *k = &c->modes[m];
			/* clock is in kHz: refresh = clock / (htotal * vtotal) */
			double hz = k->clock * 1000.0 / (k->htotal * k->vtotal);

			printf("      %-12s %7.3f Hz  %3u.%03u MHz%s\n", k->name, hz,
			       k->clock / 1000, k->clock % 1000,
			       k->type & DRM_MODE_TYPE_PREFERRED ? "  preferred" : "");
		}
		if (c->count_modes > 5)
			printf("      ... %d more\n", c->count_modes - 5);
		drmModeFreeConnector(c);
	}
}

static void crtcs(int fd, drmModeRes *res)
{
	for (int i = 0; i < res->count_crtcs; i++) {
		drmModeCrtc *c = drmModeGetCrtc(fd, res->crtcs[i]);

		if (c && c->mode_valid)
			printf("  CRTC %u (pipe %d): %s at +%u+%u, framebuffer %u\n", c->crtc_id, i,
			       c->mode.name, c->x, c->y, c->buffer_id);
		else if (c)
			printf("  CRTC %u (pipe %d): off\n", c->crtc_id, i);
		drmModeFreeCrtc(c);
	}
}

static void planes(int fd)
{
	static const char *const kind[] = { "overlay", "primary", "cursor" };
	drmModePlaneRes *pr = drmModeGetPlaneResources(fd);

	for (uint32_t i = 0; pr && i < pr->count_planes; i++) {
		drmModePlane *p = drmModeGetPlane(fd, pr->planes[i]);

		if (!p)
			continue;
		uint64_t t = prop_value(fd, p->plane_id, DRM_MODE_OBJECT_PLANE, "type");

		printf("  plane %u: %s, possible CRTC mask 0x%x, formats:", p->plane_id,
		       t < 3 ? kind[t] : "?", p->possible_crtcs);
		for (uint32_t f = 0; f < p->count_formats && f < 8; f++)
			printf(" %.4s", (char *)&p->formats[f]);
		puts(p->count_formats > 8 ? " ..." : "");
		drmModeFreePlane(p);
	}
	drmModeFreePlaneResources(pr);
}

int main(void)
{
	drmDevicePtr devs[16];
	int n = drmGetDevices2(0, devs, 16);

	for (int i = 0; i < n; i++) {
		if (!(devs[i]->available_nodes & (1 << DRM_NODE_PRIMARY)))
			continue;
		const char *node = devs[i]->nodes[DRM_NODE_PRIMARY];
		int fd = open(node, O_RDWR | O_CLOEXEC);

		if (fd < 0) {
			perror(node);
			continue;
		}
		drmVersion *v = drmGetVersion(fd);

		if (v)
			printf("%s: driver %s %d.%d.%d (%s)\n", node, v->name, v->version_major,
			       v->version_minor, v->version_patchlevel, v->desc);
		drmFreeVersion(v);
		if (devs[i]->available_nodes & (1 << DRM_NODE_RENDER))
			printf("  render node: %s\n", devs[i]->nodes[DRM_NODE_RENDER]);
		drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
		drmModeRes *res = drmModeGetResources(fd);

		if (res) {
			connectors(fd, res);
			crtcs(fd, res);
			planes(fd);
			drmModeFreeResources(res);
		} else {
			puts("  no KMS resources (render-only device)");
		}
		close(fd);
	}
	if (n > 0)
		drmFreeDevices(devs, n);
	return n > 0 ? 0 : 1;
}
