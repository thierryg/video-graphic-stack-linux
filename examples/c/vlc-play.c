/* vlc-play.c - play any media (file, URL, camera, desktop) with libVLC 3 and
 * report events and statistics.
 *
 *   cc -O2 -Wall -Wextra -o vlc-play vlc-play.c $(pkg-config --cflags --libs libvlc)
 *   ./vlc-play movie.mkv
 *   ./vlc-play v4l2:///dev/video0 :v4l2-width=1280 :v4l2-height=720 :v4l2-chroma=MJPG
 *   ./vlc-play screen:// :screen-fps=15
 *   VLC_ARGS="--vout=dummy --aout=dummy" ./vlc-play test.mp4      (no display)
 */
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vlc/vlc.h>

static sem_t done;
static int failed;

/* Runs in a libVLC thread: record and signal only. Calling the player from
 * here (for example libvlc_media_player_stop) deadlocks. */
static void on_event(const libvlc_event_t *e, void *data)
{
	(void)data;
	printf("event: %s\n", libvlc_event_type_name(e->type));
	if (e->type == libvlc_MediaPlayerEncounteredError)
		failed = 1;
	if (e->type == libvlc_MediaPlayerEndReached || e->type == libvlc_MediaPlayerEncounteredError)
		sem_post(&done);
}

static void on_signal(int s)
{
	(void)s;
	sem_post(&done);	/* async-signal-safe */
}

int main(int argc, char **argv)
{
	const char *args[16] = { "--no-video-title-show", "--quiet" };
	int nargs = 2;

	if (argc < 2) {
		fprintf(stderr, "usage: %s MRL [:option=value ...]\n", argv[0]);
		return 2;
	}
	/* Global options are given once, when the instance is created. */
	char *env = getenv("VLC_ARGS") ? strdup(getenv("VLC_ARGS")) : NULL;

	for (char *t = env ? strtok(env, " ") : NULL; t && nargs < 16; t = strtok(NULL, " "))
		args[nargs++] = t;
	libvlc_instance_t *vlc = libvlc_new(nargs, args);

	if (!vlc) {
		fputs("libvlc_new failed: are the VLC plugins installed?\n", stderr);
		return 1;
	}
	printf("libVLC %s\n", libvlc_get_version());

	/* "scheme://" is a location; anything else is a local path. */
	libvlc_media_t *media = strstr(argv[1], "://") ? libvlc_media_new_location(vlc, argv[1])
						      : libvlc_media_new_path(vlc, argv[1]);
	if (!media)
		return 1;
	for (int i = 2; i < argc; i++)
		libvlc_media_add_option(media, argv[i]);	/* per-media options start with ':' */

	libvlc_media_player_t *mp = libvlc_media_player_new_from_media(media);
	libvlc_event_manager_t *em = libvlc_media_player_event_manager(mp);
	static const libvlc_event_type_t types[] = {
		libvlc_MediaPlayerOpening, libvlc_MediaPlayerPlaying, libvlc_MediaPlayerVout,
		libvlc_MediaPlayerEndReached, libvlc_MediaPlayerEncounteredError,
	};

	sem_init(&done, 0, 0);
	signal(SIGINT, on_signal);
	for (size_t i = 0; i < sizeof(types) / sizeof(*types); i++)
		libvlc_event_attach(em, types[i], on_event, NULL);
	if (libvlc_media_player_play(mp) < 0)
		return 1;

	struct timespec t;

	do {	/* print statistics every second until the end */
		libvlc_media_stats_t st;
		unsigned int w = 0, h = 0;

		clock_gettime(CLOCK_REALTIME, &t);
		t.tv_sec++;
		libvlc_video_get_size(mp, 0, &w, &h);
		if (libvlc_media_get_stats(media, &st))
			printf("%5.1f s  %ux%u  decoded %d  displayed %d  lost %d\n",
			       libvlc_media_player_get_time(mp) / 1000.0, w, h, st.i_decoded_video,
			       st.i_displayed_pictures, st.i_lost_pictures);
	} while (sem_timedwait(&done, &t));

	libvlc_media_player_stop(mp);
	libvlc_media_player_release(mp);
	libvlc_media_release(media);
	libvlc_release(vlc);
	free(env);
	return failed;
}
