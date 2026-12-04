/* youtube.h: the core of the YouTube portal (0.4.0, docs/0.4.0.md). No SDL, no networking, no process code: link
 * parsing, the yt-dlp argument list, and reading yt-dlp's JSON. THC's own program never opens a connection; yt-dlp and
 * MPV do, and only after the user said yes. Everything here is tested on its own. */
#ifndef THC_YOUTUBE_H
#define THC_YOUTUBE_H

#include <stdbool.h>
#include <stddef.h>

#define YT_ID_LEN 11
#define YT_QUERY_MAX 200
#define YT_RESULTS_MAX 50

/* A pasted link -> the video id and the canonical address "https://www.youtube.com/watch?v=<id>".
 * Accepts youtube.com, www., m., music.youtube.com (/watch?v=, /shorts/, /embed/, /live/) and youtu.be/<id>, with or
 * without http(s)://. Everything else is refused: other hosts, look-alike hosts, user names or ports in the address,
 * playlists and channels, other schemes. `list=` and tracking parameters are dropped. `start` (may be NULL) gets a
 * numeric t= / start= in seconds (0..86400), else 0. `id` needs YT_ID_LEN + 1 bytes. */
bool youtube_parse_link(const char *input, char *url, size_t url_cap, char *id, int *start);
/* Is this a valid video id (11 characters of A-Z a-z 0-9 _ -)? */
bool youtube_valid_id(const char *id);

/* ---- searching and playing through MPV's own yt-dlp support ----
 * THC never starts yt-dlp and never parses its output. MPV's ytdl hook does both: a hidden, window-less MPV session
 * opens "ytdl://ytsearch<N>:<query>", the hook runs yt-dlp (the query is one argument after "--", never an option)
 * and the results appear as MPV's playlist (title and address per entry). Playing a result or a pasted link is the
 * same hook, in the normal video window. Every MPV ytdl option (ytdl-format, ytdl-raw-options, script-opts, a
 * ytdl_path in THC's mpv.conf) keeps working. */

/* "ytdl://ytsearch<n>:<query>". The query is trimmed, control characters become spaces and it is cut at YT_QUERY_MAX
 * bytes on a character boundary. Returns false for an empty query or n outside 1..YT_RESULTS_MAX. */
bool youtube_search_url(const char *query, int n, char *out, size_t cap);

/* One MPV option for a session: set before initialize (`late` false) or as a property afterwards, where it wins over
 * mpv.conf (`late` true). */
typedef struct YtMpvOption { const char *name; char value[1100]; bool late; } YtMpvOption;
/* Options for the hidden search session (loaded with `config=no`: THC's mpv.conf cannot undo the lock-down): no window, no audio, no pictures; the hook may reach the network only for the
 * search itself (the playlist entries are not resolved: they are excluded from the hook and MPV's own network protocols
 * are blocked). `ytdlp_path` (may be NULL or empty) is the user's yt-dlp; `cache_dir` (may be NULL) is where yt-dlp keeps its cache, so it stays in THC's own folder. Returns the count. */
int youtube_search_options(YtMpvOption *out, int max, const char *ytdlp_path, const char *cache_dir);
/* Options for playing a video: MPV's yt-dlp hook on, a format cap, raw options that keep playlists out. */
int youtube_play_options(YtMpvOption *out, int max, const char *ytdlp_path, const char *cache_dir);

/* One search result, from an entry of MPV's playlist. */
typedef struct YtResult {
    char id[YT_ID_LEN + 1];
    char url[64];             /* canonical https://www.youtube.com/watch?v=<id> */
    char title[200];
} YtResult;
/* Accept a playlist entry (its title, may be NULL, and its filename). Only entries that are YouTube video links become
 * results; the address is rebuilt from the id, so nothing else is ever handed to MPV. */
bool youtube_result_from_entry(YtResult *r, const char *title, const char *filename);

#endif
