/* test_youtube_play.c: playing a YouTube link through MPV's own yt-dlp hook (0.4.0), with a fake yt-dlp. Needs libmpv
 * and /bin/sh; skipped otherwise. Checks that one playback may use yt-dlp even with "Block network in MPV" on, that only a
 * canonical YouTube address is accepted, and that ordinary URLs stay blocked. */
#include "mpv_dyn.h"
#include "test_util.h"
#include "video.h"

#include <SDL3/SDL.h>
#include <stdlib.h>

#ifndef THC_TEST_DATA
#error THC_TEST_DATA must be defined
#endif

static int lines_in(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int n = 0, c;
    while ((c = fgetc(f)) != EOF) n += c == '\n';
    fclose(f);
    return n;
}

int main(void)
{
#ifdef _WIN32
    printf("SKIP: the fake yt-dlp is a shell script\n");
    return 77;
#else
    MpvApi api;
    memset(&api, 0, sizeof api);
    if (!mpv_dyn_load(&api, NULL)) {
        printf("SKIP: libmpv not found\n");
        return 77;
    }
    const char *dir = "ytplay_cfg";
    const char *log = "thc_test_ytplay_calls.log";
    SDL_CreateDirectory(dir);
    FILE *cf = fopen("ytplay_cfg/mpv.conf", "wb");
    if (cf) { fputs("ao=null\nvo=null\n", cf); fclose(cf); }
    remove(log);
    setenv("FAKE_YTDLP_LOG", log, 1);
    setenv("FAKE_YTDLP_MEDIA", THC_TEST_DATA "/tone.mp3", 1);
    unsetenv("FAKE_YTDLP_MODE");
    const char *fake = THC_TEST_DATA "/fake-yt-dlp.sh";
    const char *good = "https://www.youtube.com/watch?v=dQw4w9WgXcQ";

    /* "Block network in MPV" is ON, and this playback still reaches yt-dlp: the exemption is for YouTube only */
    VideoSession s;
    VideoOptions o;
    SDL_zero(o);
    o.config_dir = dir;
    o.audio_only = true;
    o.block_network = true;
    o.youtube = true;
    o.ytdlp_path = fake;
    o.ytdl_cache_dir = "thc_test_ytplay_cache";
    CHECK(video_play(&s, &api, good, &o));
    CHECK(!s.block_network);
    {
        char *v = api.get_property_string(s.h, "ytdl");                /* MPV's own yt-dlp hook is on */
        CHECK(v && !strcmp(v, "yes"));
        if (v) api.free(v);
        v = api.get_property_string(s.h, "stream-lavf-o");              /* and the network lock-down is not applied here */
        CHECK(!v || !strstr(v, "protocol_whitelist"));
        if (v) api.free(v);
    }
    /* wait for the hook to run yt-dlp; the fake names a local file, which MPV's hook rightly refuses as an unsafe address,
     * so the video itself does not play here: what matters is what was asked of yt-dlp, and when */
    for (int i = 0; i < 200 && s.h && lines_in(log) == 0; i++) {
        video_pump(&s);
        SDL_Delay(50);
    }
    CHECK(lines_in(log) >= 1);      /* yt-dlp was asked, first of all, for this video (a second line would be MPV retrying the fake's local file) */
    {
        FILE *f = fopen(log, "r");
        char line[1024] = "";
        if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
        CHECK(strstr(line, "-- https://www.youtube.com/watch?v=dQw4w9WgXcQ") != NULL);
        CHECK(strstr(line, "--no-playlist") != NULL && strstr(line, "--ignore-config") != NULL);
        CHECK(strstr(line, "thc_test_ytplay_cache") != NULL);
    }
    if (s.h) video_stop(&s);

    /* only a canonical address is accepted when the YouTube exemption is on: nothing else is handed to MPV */
    const char *bad[] = {
        "https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=PLabc",   /* not canonical: THC rebuilds it first */
        "http://www.youtube.com/watch?v=dQw4w9WgXcQ",
        "https://youtu.be/dQw4w9WgXcQ",
        "https://evil.example/video.mp4",
        "https://www.youtube.com.evil.example/watch?v=dQw4w9WgXcQ",
        "ytdl://dQw4w9WgXcQ",
        "file:///etc/passwd",
        THC_TEST_DATA "/tone.mp3",
        "",
    };
    remove(log);
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        VideoSession b;
        CHECK(!video_play(&b, &api, bad[i], &o));
        CHECK(b.error[0] != 0 && b.h == NULL);
    }
    CHECK(lines_in(log) == 0);

    /* an ordinary URL stays blocked when "Block network in MPV" is on, and yt-dlp is never started for it */
    VideoOptions plain = o;
    plain.youtube = false;
    VideoSession p;
    CHECK(!video_play(&p, &api, good, &plain));
    CHECK(strstr(p.error, "does not open network addresses") != NULL);
    CHECK(lines_in(log) == 0);

    remove(log);
    mpv_dyn_unload(&api);
    TEST_DONE();
#endif
}
