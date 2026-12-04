/* ytsearch.c: search YouTube through a hidden libmpv session and MPV's own ytdl hook (docs/0.4.0.md). */
#include "ytsearch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct YtSearch {
    const MpvApi *api;
    mpv_handle *h;
    char url[YT_QUERY_MAX + 40];
    bool failed;
};

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
}

YtSearch *ytsearch_start(const MpvApi *api, const char *query, int n, const char *ytdlp_path, const char *cache_dir,
                         char *err, size_t err_cap)
{
    char url[YT_QUERY_MAX + 40];
    if (!youtube_search_url(query, n, url, sizeof url)) {
        set_err(err, err_cap, "Type something to search for");
        return NULL;
    }
    if (!api || !api->lib) {
        set_err(err, err_cap, "libmpv is not available, and the YouTube portal needs it");
        return NULL;
    }
    mpv_handle *h = api->create();
    if (!h) {
        set_err(err, err_cap, "Could not start MPV");
        return NULL;
    }
    /* hermetic: no mpv.conf, no scripts, no window; only the hook's one yt-dlp search can touch the network */
    api->set_option_string(h, "config", "no");
    YtMpvOption opts[24];
    int no = youtube_search_options(opts, 24, ytdlp_path, cache_dir);
    for (int i = 0; i < no; i++) api->set_option_string(h, opts[i].name, opts[i].value);
    if (api->initialize(h) < 0) {
        api->terminate_destroy(h);
        set_err(err, err_cap, "Could not start MPV");
        return NULL;
    }
    YtSearch *s = calloc(1, sizeof *s);
    if (!s) {
        api->terminate_destroy(h);
        return NULL;
    }
    s->api = api;
    s->h = h;
    snprintf(s->url, sizeof s->url, "%s", url);
    const char *cmd[] = { "loadfile", s->url, "replace", NULL };
    if (api->command(h, cmd) < 0) {
        ytsearch_free(s);
        set_err(err, err_cap, "MPV could not start the search");
        return NULL;
    }
    return s;
}

int ytsearch_poll(YtSearch *s, YtResult *out, int max, int *count, char *err, size_t err_cap)
{
    const MpvApi *api = s->api;
    *count = 0;
    for (;;) {
        mpv_event *e = api->wait_event(s->h, 0);
        if (e->event_id == MPV_EVENT_NONE) break;
        if (e->event_id == MPV_EVENT_END_FILE) {
            mpv_event_end_file *ef = e->data;
            if (ef && ef->reason == MPV_END_FILE_REASON_ERROR) s->failed = true;
        }
        if (e->event_id == MPV_EVENT_SHUTDOWN) s->failed = true;
    }
    /* the hook replaces the "ytdl://" entry with one entry per result */
    char *cs = api->get_property_string(s->h, "playlist-count");
    int pc = cs ? atoi(cs) : 0;
    if (cs) api->free(cs);
    bool expanded = false;
    if (pc >= 1) {
        char *f0 = api->get_property_string(s->h, "playlist/0/filename");
        expanded = f0 && strncmp(f0, "ytdl://ytsearch", 15) != 0;
        if (f0) api->free(f0);
    }
    if (expanded) {
        int n = 0;
        for (int i = 0; i < pc && n < max; i++) {
            char name[48];
            snprintf(name, sizeof name, "playlist/%d/filename", i);
            char *f = api->get_property_string(s->h, name);
            snprintf(name, sizeof name, "playlist/%d/title", i);
            char *t = api->get_property_string(s->h, name);
            YtResult r;
            if (f && youtube_result_from_entry(&r, t, f)) out[n++] = r;
            if (f) api->free(f);
            if (t) api->free(t);
        }
        /* stop here: nothing in the list is opened (the hook skips the entries, the protocols are off) */
        const char *stop[] = { "stop", "keep-playlist", NULL };
        api->command(s->h, stop);
        *count = n;
        if (n == 0) {
            set_err(err, err_cap, "Nothing found");
            return YTS_FAILED;
        }
        return YTS_DONE;
    }
    if (s->failed) {
        set_err(err, err_cap, "The search failed. yt-dlp may be missing, out of date, or YouTube could not be reached");
        return YTS_FAILED;
    }
    return YTS_PENDING;
}

void ytsearch_free(YtSearch *s)
{
    if (!s) return;
    if (s->h) s->api->terminate_destroy(s->h);
    free(s);
}
