/* ytsearch.h: a YouTube search through MPV's own yt-dlp support (docs/0.4.0.md). A hidden, window-less libmpv session
 * opens "ytdl://ytsearch<N>:<query>"; MPV's ytdl hook runs yt-dlp and the results arrive as MPV's playlist. THC starts
 * no process and parses no JSON. Poll it from the UI loop; free it when done or cancelled. */
#ifndef THC_YTSEARCH_H
#define THC_YTSEARCH_H

#include "mpv_dyn.h"
#include "youtube.h"

typedef struct YtSearch YtSearch;
enum { YTS_PENDING = 0, YTS_DONE = 1, YTS_FAILED = -1 };

/* Start a search. Returns NULL (with `err` filled) if the query is empty or libmpv cannot start. This only starts it:
 * the network is touched by yt-dlp, inside MPV, after this returns. The caller must have the user's consent. */
YtSearch *ytsearch_start(const MpvApi *api, const char *query, int n, const char *ytdlp_path, const char *cache_dir,
                         char *err, size_t err_cap);
/* YTS_PENDING while MPV works. YTS_DONE: `out` holds *count results (possibly 0 is reported as FAILED instead).
 * YTS_FAILED: yt-dlp is missing, offline, out of date, or found nothing; `err` says so in plain words. */
int ytsearch_poll(YtSearch *s, YtResult *out, int max, int *count, char *err, size_t err_cap);
/* Stop and free. May block while yt-dlp is still running, so call it from a worker thread when cancelling. */
void ytsearch_free(YtSearch *s);

#endif
