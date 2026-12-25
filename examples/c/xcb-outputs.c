/* xcb-outputs.c - list outputs through the X11 RandR extension, then open a
 * window that prints its events.
 *
 *   cc -O2 -Wall -Wextra -o xcb-outputs xcb-outputs.c $(pkg-config --cflags --libs xcb xcb-randr)
 *   ./xcb-outputs            list only
 *   ./xcb-outputs --window   list, then show a window until a key press
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/randr.h>
#include <xcb/xcb.h>

static double refresh(const xcb_randr_mode_info_t *m)
{
	double total = (double)m->htotal * m->vtotal;

	return total > 0 ? m->dot_clock / total : 0;
}

static void list_outputs(xcb_connection_t *c, xcb_window_t root)
{
	xcb_randr_get_screen_resources_current_reply_t *res =
		xcb_randr_get_screen_resources_current_reply(
			c, xcb_randr_get_screen_resources_current(c, root), NULL);

	if (!res)
		return;
	xcb_randr_output_t *outs = xcb_randr_get_screen_resources_current_outputs(res);
	xcb_randr_mode_info_t *modes = xcb_randr_get_screen_resources_current_modes(res);

	for (int i = 0; i < res->num_outputs; i++) {
		xcb_randr_get_output_info_reply_t *o = xcb_randr_get_output_info_reply(
			c, xcb_randr_get_output_info(c, outs[i], res->config_timestamp), NULL);

		if (!o)
			continue;
		printf("%-10.*s %s", xcb_randr_get_output_info_name_length(o),
		       (char *)xcb_randr_get_output_info_name(o),
		       o->connection == XCB_RANDR_CONNECTION_CONNECTED ? "connected" : "disconnected");
		if (o->crtc) {
			xcb_randr_get_crtc_info_reply_t *k = xcb_randr_get_crtc_info_reply(
				c, xcb_randr_get_crtc_info(c, o->crtc, res->config_timestamp), NULL);

			for (int m = 0; k && m < res->num_modes; m++)
				if (modes[m].id == k->mode)
					printf(" %ux%u+%d+%d @ %.2f Hz, %u x %u mm", k->width, k->height,
					       k->x, k->y, refresh(&modes[m]), o->mm_width, o->mm_height);
			free(k);
		}
		putchar('\n');
		free(o);
	}
	free(res);
}

static void run_window(xcb_connection_t *c, xcb_screen_t *s)
{
	xcb_window_t w = xcb_generate_id(c);
	uint32_t val[] = { s->white_pixel, XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_KEY_PRESS |
					   XCB_EVENT_MASK_STRUCTURE_NOTIFY };
	static const char title[] = "Hello from XCB";
	xcb_generic_event_t *e;

	xcb_create_window(c, XCB_COPY_FROM_PARENT, w, s->root, 0, 0, 480, 270, 0,
			  XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual,
			  XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, val);
	xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
			    sizeof(title) - 1, title);
	xcb_gcontext_t gc = xcb_generate_id(c);
	uint32_t color = 0x2060c0;

	xcb_create_gc(c, gc, w, XCB_GC_FOREGROUND, &color);
	xcb_map_window(c, w);
	xcb_flush(c);			/* requests are buffered until a flush */
	while ((e = xcb_wait_for_event(c))) {
		int type = e->response_type & 0x7f;

		free(e);
		if (type == XCB_EXPOSE) {
			xcb_rectangle_t r = { 40, 40, 400, 190 };

			xcb_poly_fill_rectangle(c, w, gc, 1, &r);
			xcb_flush(c);
			puts("Expose: the server asks for a redraw");
		} else if (type == XCB_CONFIGURE_NOTIFY) {
			puts("ConfigureNotify: moved or resized");
		} else if (type == XCB_KEY_PRESS) {
			break;
		}
	}
}

int main(int argc, char **argv)
{
	int n;
	xcb_connection_t *c = xcb_connect(NULL, &n);

	if (xcb_connection_has_error(c)) {
		fputs("cannot connect to the X server: check DISPLAY\n", stderr);
		return 1;
	}
	xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));

	while (n--)
		xcb_screen_next(&it);
	printf("screen %ux%u, depth %u\n", it.data->width_in_pixels, it.data->height_in_pixels,
	       it.data->root_depth);
	list_outputs(c, it.data->root);
	if (argc > 1 && !strcmp(argv[1], "--window"))
		run_window(c, it.data);
	xcb_disconnect(c);
	return 0;
}
