/* youtube.c: link parsing and MPV options for the YouTube portal (docs/0.4.0.md). */
#include "youtube.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- links ------------------------------------------------------------- */

bool youtube_valid_id(const char *id)
{
    if (!id || strlen(id) != YT_ID_LEN) return false;
    for (int i = 0; i < YT_ID_LEN; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!(isalnum(c) || c == '_' || c == '-')) return false;
    }
    return true;
}

static bool host_is(const char *h, size_t n, const char *want)
{
    if (n != strlen(want)) return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)h[i]) != want[i]) return false;
    return true;
}

static bool starts_with_nocase(const char *s, const char *prefix)
{
    for (; *prefix; s++, prefix++)
        if (tolower((unsigned char)*s) != *prefix) return false;
    return true;
}

/* the value of `key` in a query string ("a=1&v=xyz&b=2"); false if missing or too long */
static bool query_value(const char *q, const char *key, char *out, size_t cap)
{
    size_t kl = strlen(key);
    while (q && *q) {
        const char *end = strchr(q, '&');
        size_t len = end ? (size_t)(end - q) : strlen(q);
        if (len > kl && !strncmp(q, key, kl) && q[kl] == '=') {
            size_t vl = len - kl - 1;
            if (vl >= cap) return false;
            memcpy(out, q + kl + 1, vl);
            out[vl] = 0;
            return true;
        }
        if (!end) break;
        q = end + 1;
    }
    return false;
}

static int parse_start(const char *q)
{
    char v[32];
    if (!query_value(q, "t", v, sizeof v) && !query_value(q, "start", v, sizeof v)) return 0;
    size_t n = strlen(v);
    if (n && v[n - 1] == 's') v[--n] = 0;
    if (!n || n > 6) return 0;
    long x = 0;
    for (size_t i = 0; i < n; i++) {
        if (!isdigit((unsigned char)v[i])) return 0;
        x = x * 10 + (v[i] - '0');
    }
    return x <= 86400 ? (int)x : 0;
}

/* "<id>" or "<id>/..." at the start of s */
static bool id_segment(const char *s, char *id)
{
    size_t n = strcspn(s, "/");
    if (n != YT_ID_LEN) return false;
    memcpy(id, s, n);
    id[n] = 0;
    return youtube_valid_id(id);
}

bool youtube_parse_link(const char *input, char *url, size_t url_cap, char *id, int *start)
{
    if (start) *start = 0;
    if (!input || !url || !id || url_cap < 48) return false;
    while (isspace((unsigned char)*input)) input++;
    size_t len = strlen(input);
    while (len && isspace((unsigned char)input[len - 1])) len--;
    if (!len || len > 2048) return false;
    char buf[2049];
    memcpy(buf, input, len);
    buf[len] = 0;
    for (size_t i = 0; i < len; i++)
        if ((unsigned char)buf[i] <= 0x20 || (unsigned char)buf[i] >= 0x7f || buf[i] == '\\') return false;   /* spaces, controls, non-ASCII */

    const char *p = buf;
    if (starts_with_nocase(p, "https://")) p += 8;
    else if (starts_with_nocase(p, "http://")) p += 7;
    else if (strstr(p, "://")) return false;                               /* another scheme */
    size_t hl = strcspn(p, "/?#");
    if (memchr(p, '@', hl) || memchr(p, ':', hl)) return false;           /* no user names, no ports, no "javascript:" */
    const char *rest = p + hl;

    char path[2049], q[2049];
    q[0] = 0;
    size_t pl = strcspn(rest, "?#");
    if (pl >= sizeof path) return false;
    memcpy(path, rest, pl);
    path[pl] = 0;
    const char *qs = rest + pl;
    if (*qs == '?') {
        qs++;
        size_t ql = strcspn(qs, "#");
        memcpy(q, qs, ql);
        q[ql] = 0;
    }

    char vid[YT_ID_LEN + 1];
    if (host_is(p, hl, "youtu.be")) {
        if (path[0] != '/' || !id_segment(path + 1, vid)) return false;
    } else if (host_is(p, hl, "youtube.com") || host_is(p, hl, "www.youtube.com") || host_is(p, hl, "m.youtube.com") ||
               host_is(p, hl, "music.youtube.com")) {
        if (!strcmp(path, "/watch") || !strcmp(path, "/watch/")) {
            char v[64];
            if (!query_value(q, "v", v, sizeof v) || strlen(v) != YT_ID_LEN) return false;
            memcpy(vid, v, YT_ID_LEN + 1);
            if (!youtube_valid_id(vid)) return false;
        } else if (!strncmp(path, "/shorts/", 8) || !strncmp(path, "/embed/", 7) || !strncmp(path, "/live/", 6)) {
            const char *seg = path + (path[1] == 's' ? 8 : path[1] == 'e' ? 7 : 6);
            if (!id_segment(seg, vid)) return false;
        } else {
            return false;                                                  /* playlists, channels, the home page, ... */
        }
    } else {
        return false;
    }
    memcpy(id, vid, YT_ID_LEN + 1);
    snprintf(url, url_cap, "https://www.youtube.com/watch?v=%s", vid);
    if (start) *start = parse_start(q);
    return true;
}

/* ---- searching and playing through MPV ------------------------------- */

bool youtube_search_url(const char *query, int n, char *out, size_t cap)
{
    if (!query || !out || n < 1 || n > YT_RESULTS_MAX || cap < YT_QUERY_MAX + 32) return false;
    char q[YT_QUERY_MAX + 1];
    size_t ql = 0;
    while (query[ql] && ql < YT_QUERY_MAX) {
        unsigned char c = (unsigned char)query[ql];
        q[ql++] = (char)(c < 0x20 || c == 0x7f ? ' ' : c);
    }
    /* the cut may have split a UTF-8 character: back up to its first byte */
    if (query[ql] && ((unsigned char)query[ql] & 0xC0) == 0x80)
        while (ql && ((unsigned char)query[ql] & 0xC0) == 0x80) ql--;
    size_t a = 0, b = ql;
    while (a < b && q[a] == ' ') a++;
    while (b > a && q[b - 1] == ' ') b--;
    if (a == b) return false;
    q[b] = 0;
    snprintf(out, cap, "ytdl://ytsearch%d:%s", n, q + a);
    return true;
}

static void add_opt(YtMpvOption *o, int *n, const char *name, const char *value, bool late)
{
    o[*n].name = name;
    snprintf(o[*n].value, sizeof o[0].value, "%s", value);
    o[*n].late = late;
    (*n)++;
}

/* (the hook reads its options when it loads, so script-opts are never set late) */
/* the hook's own option for a yt-dlp of the user's choice; "%<bytes>%" lets the path hold commas and equals signs */
static void add_ytdl_path(YtMpvOption *o, int *n, const char *path)
{
    if (!path || !*path || strlen(path) > 900) return;
    o[*n].name = "script-opts";
    snprintf(o[*n].value, sizeof o[0].value, "ytdl_hook-ytdl_path=%%%d%%%s", (int)strlen(path), path);
    o[*n].late = false;                                    /* the hook reads its options when it loads */
    (*n)++;
}

/* the raw options yt-dlp gets: no config file, no playlists, and its cache in THC's folder ("%<bytes>%" keeps a path whole) */
static void raw_options(char *out, size_t cap, const char *cache_dir)
{
    snprintf(out, cap, "ignore-config=,no-playlist=");
    if (cache_dir && *cache_dir && strlen(cache_dir) < 800) {
        size_t l = strlen(out);
        snprintf(out + l, cap - l, ",cache-dir=%%%d%%%s", (int)strlen(cache_dir), cache_dir);
    }
}

int youtube_search_options(YtMpvOption *o, int max, const char *ytdlp_path, const char *cache_dir)
{
    int n = 0;
    if (max < 12) return 0;
    add_opt(o, &n, "idle", "yes", false);
    add_opt(o, &n, "terminal", "no", false);
    add_opt(o, &n, "force-window", "no", false);
    add_opt(o, &n, "vo", "null", true);
    add_opt(o, &n, "ao", "null", true);
    add_opt(o, &n, "vid", "no", true);
    add_opt(o, &n, "aid", "no", true);
    add_opt(o, &n, "sid", "no", true);
    add_opt(o, &n, "osc", "no", false);
    add_opt(o, &n, "input-default-bindings", "no", false);
    add_opt(o, &n, "load-scripts", "no", false);          /* no user scripts in the hidden session */
    add_opt(o, &n, "ytdl", "yes", true);
    char raw[1100];
    raw_options(raw, sizeof raw, cache_dir);
    add_opt(o, &n, "ytdl-raw-options", raw, true);
    /* the search is a "ytdl://" address, which the hook always handles; the entries it returns are https addresses,
     * which "exclude" keeps away from the hook (every address, as a Lua pattern), and MPV's own network protocols are
     * switched off, so the only network use is the one yt-dlp search */
    add_opt(o, &n, "stream-lavf-o", "protocol_whitelist=file,crypto,data", true);
    add_opt(o, &n, "demuxer-lavf-o", "protocol_whitelist=file,crypto,data", true);
    /* script-opts: the exclusion (and the user's yt-dlp, if set) */
    int before = n;
    add_ytdl_path(o, &n, ytdlp_path);
    if (n > before) {
        size_t l = strlen(o[before].value);
        snprintf(o[before].value + l, sizeof o[before].value - l, ",ytdl_hook-exclude=%%2%%%%.");
    } else {
        add_opt(o, &n, "script-opts", "ytdl_hook-exclude=%2%%.", false);
    }
    return n;
}

int youtube_play_options(YtMpvOption *o, int max, const char *ytdlp_path, const char *cache_dir)
{
    int n = 0;
    if (max < 6) return 0;
    char raw[1100];
    raw_options(raw, sizeof raw, cache_dir);
    add_opt(o, &n, "ytdl", "yes", true);
    add_opt(o, &n, "ytdl-format", "bestvideo[height<=1080]+bestaudio/best[height<=1080]/best", false);
    add_opt(o, &n, "ytdl-raw-options", raw, false);     /* a default: mpv.conf may change it */
    add_ytdl_path(o, &n, ytdlp_path);
    return n;
}

bool youtube_result_from_entry(YtResult *r, const char *title, const char *filename)
{
    memset(r, 0, sizeof *r);
    int start;
    char url[64];
    if (!filename) return false;
    const char *f = filename;
    /* the hook may hand back "ytdl://<id>" for a flat entry */
    char tmp[96];
    if (!strncmp(f, "ytdl://", 7) && strlen(f + 7) == YT_ID_LEN) {
        snprintf(tmp, sizeof tmp, "https://www.youtube.com/watch?v=%s", f + 7);
        f = tmp;
    }
    if (!youtube_parse_link(f, url, sizeof url, r->id, &start)) return false;
    snprintf(r->url, sizeof r->url, "%s", url);
    const char *t = title && *title ? title : "(untitled)";
    size_t o = 0;
    while (*t && o + 1 < sizeof r->title) {
        unsigned char c = (unsigned char)*t;
        size_t cl = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (o + cl >= sizeof r->title) break;
        for (size_t k = 0; k < cl && t[k]; k++) r->title[o++] = (char)(c < 0x20 && k == 0 ? ' ' : t[k]);
        t += cl;
    }
    r->title[o] = 0;
    return true;
}
