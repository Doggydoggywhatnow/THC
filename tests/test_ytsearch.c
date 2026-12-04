/* test_ytsearch.c: a YouTube search through real libmpv and MPV's own ytdl hook, with a fake yt-dlp. Skipped where
 * libmpv or /bin/sh is missing. Checks that THC asks yt-dlp exactly once, with the query as one argument, and
 * that nothing from the results is opened. */
#include "mpv_dyn.h"
#include "test_util.h"
#include "ytsearch.h"

#include <SDL3/SDL.h>
#include <stdlib.h>

#ifndef THC_TEST_DATA
#error THC_TEST_DATA must be defined
#endif

static int run_search(const MpvApi *api, const char *query, const char *ytdlp, YtResult *out, int *count, char *err)
{
    YtSearch *s = ytsearch_start(api, query, 10, ytdlp, "thc_test_ytcache", err, 256);
    if (!s) return YTS_FAILED;
    int rc = YTS_PENDING;
    for (int i = 0; i < 400 && rc == YTS_PENDING; i++) {          /* up to 20 s */
        rc = ytsearch_poll(s, out, 10, count, err, 256);
        if (rc == YTS_PENDING) SDL_Delay(50);
    }
    ytsearch_free(s);
    return rc;
}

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
    const char *fake = THC_TEST_DATA "/fake-yt-dlp.sh";
    const char *log = "thc_test_ytdlp_calls.log";
    remove(log);
    remove("pwned");
    setenv("FAKE_YTDLP_LOG", log, 1);
    unsetenv("FAKE_YTDLP_MODE");
    YtResult r[10];
    int count = 0;
    char err[256] = "";

    /* a normal search: two YouTube results, the third (another host) is dropped */
    int rc = run_search(&api, "hello world", fake, r, &count, err);
    CHECK(rc == YTS_DONE);
    CHECK(count == 2);
    if (count == 2) {
        CHECK_STR(r[0].title, "First result");
        CHECK_STR(r[0].url, "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
        CHECK_STR(r[1].id, "aaaaaaaaaaa");
        CHECK(strstr(r[1].title, "\xc3\xa9") != NULL);
    }
    /* yt-dlp was run exactly once: the search. The first result was not resolved (no second call). */
    CHECK(lines_in(log) == 1);

    /* a hostile query is one argument after "--": it is not an option and no shell sees it */
    remove(log);
    rc = run_search(&api, "x\" ; $(touch pwned) --exec y", fake, r, &count, err);
    CHECK(rc == YTS_DONE);
    CHECK(lines_in(log) == 1);
    CHECK(fopen("pwned", "r") == NULL);
    {
        FILE *f = fopen(log, "r");
        char line[1024] = "";
        if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
        CHECK(strstr(line, "--ignore-config") != NULL);
        CHECK(strstr(line, "--cache-dir thc_test_ytcache") != NULL);          /* yt-dlp's cache stays in THC's folder */
        CHECK(strstr(line, "-- ytsearch10:x\" ; $(touch pwned) --exec y") != NULL);
    }

    /* an empty query never starts anything */
    remove(log);
    YtSearch *none = ytsearch_start(&api, "   ", 10, fake, NULL, err, sizeof err);
    CHECK(none == NULL && err[0] && lines_in(log) == 0);

    /* yt-dlp fails, or finds nothing: a clear failure, not a hang */
    setenv("FAKE_YTDLP_MODE", "fail", 1);
    CHECK(run_search(&api, "boom", fake, r, &count, err) == YTS_FAILED && err[0]);
    setenv("FAKE_YTDLP_MODE", "empty", 1);
    CHECK(run_search(&api, "nothing", fake, r, &count, err) == YTS_FAILED);
    unsetenv("FAKE_YTDLP_MODE");

    /* no yt-dlp at all */
    char *oldpath = getenv("PATH") ? strdup(getenv("PATH")) : NULL;
    setenv("PATH", "/nonexistent-dir", 1);
    CHECK(run_search(&api, "anything", NULL, r, &count, err) == YTS_FAILED && err[0]);
    CHECK(run_search(&api, "anything", "/nonexistent/yt-dlp", r, &count, err) == YTS_FAILED);
    if (oldpath) { setenv("PATH", oldpath, 1); free(oldpath); }

    remove(log);
    remove("pwned");
    mpv_dyn_unload(&api);
    TEST_DONE();
#endif
}
