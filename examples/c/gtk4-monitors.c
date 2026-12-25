/* gtk4-monitors.c - GTK 4 application: one row per monitor, updated on hotplug.
 *
 *   cc -O2 -Wall -Wextra -o gtk4-monitors gtk4-monitors.c $(pkg-config --cflags --libs gtk4)
 */
#include <gtk/gtk.h>

static void refresh(GListModel *monitors, guint pos, guint removed, guint added, gpointer box)
{
	GtkWidget *child;

	(void)pos, (void)removed, (void)added;
	while ((child = gtk_widget_get_first_child(box)))
		gtk_box_remove(box, child);
	for (guint i = 0; i < g_list_model_get_n_items(monitors); i++) {
		GdkMonitor *m = g_list_model_get_item(monitors, i);
		GdkRectangle g;

		gdk_monitor_get_geometry(m, &g);	/* logical pixels, not device pixels */
		char *s = g_strdup_printf("%s: %dx%d+%d+%d @ %.2f Hz, scale %d, %d x %d mm",
			gdk_monitor_get_connector(m) ? gdk_monitor_get_connector(m) : "?",
			g.width, g.height, g.x, g.y, gdk_monitor_get_refresh_rate(m) / 1000.0,
			gdk_monitor_get_scale_factor(m), gdk_monitor_get_width_mm(m),
			gdk_monitor_get_height_mm(m));
		g_print("%s\n", s);
		gtk_box_append(box, gtk_label_new(s));
		g_free(s);
		g_object_unref(m);
	}
}

static void activate(GtkApplication *app, gpointer data)
{
	GtkWidget *win = gtk_application_window_new(app);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	GListModel *monitors = gdk_display_get_monitors(gtk_widget_get_display(win));

	(void)data;
	g_print("GDK backend: %s\n", G_OBJECT_TYPE_NAME(gtk_widget_get_display(win)));
	gtk_window_set_title(GTK_WINDOW(win), "Monitors");
	gtk_window_set_child(GTK_WINDOW(win), box);
	g_signal_connect(monitors, "items-changed", G_CALLBACK(refresh), box);
	refresh(monitors, 0, 0, 0, box);
	gtk_window_present(GTK_WINDOW(win));
	if (g_getenv("DEMO_QUIT"))	/* used by the automated test */
		g_timeout_add_once(500, (GSourceOnceFunc)g_application_quit, app);
}

int main(int argc, char **argv)
{
	GtkApplication *app = gtk_application_new("org.example.monitors", G_APPLICATION_DEFAULT_FLAGS);

	g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
	int rc = g_application_run(G_APPLICATION(app), argc, argv);

	g_object_unref(app);
	return rc;
}
