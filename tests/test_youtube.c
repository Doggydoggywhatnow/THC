/* test_youtube.c: link parsing, the search address, MPV options and playlist entries for the YouTube portal. */
#include "test_util.h"
#include "youtube.h"

static bool link(const char *in, const char *want_id, int want_start)
{
    char url[64], id[YT_ID_LEN + 1];
    int start = -1;
    bool ok = youtube_parse_link(in, url, sizeof url, id, &start);
    if (!want_id) return !ok;
    char canon[80];
    snprintf(canon, sizeof canon, "https://www.youtube.com/watch?v=%s", want_id);
    return ok && !strcmp(id, want_id) && !strcmp(url, canon) && start == want_start;
}

int main(void)
{
    const char *I = "dQw4w9WgXcQ";
    /* every accepted form becomes the same canonical address */
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXcQ", I, 0));
    CHECK(link("http://youtube.com/watch?v=dQw4w9WgXcQ", I, 0));
    CHECK(link("youtube.com/watch?v=dQw4w9WgXcQ", I, 0));
    CHECK(link("  https://m.youtube.com/watch?v=dQw4w9WgXcQ  \n", I, 0));
    CHECK(link("https://music.youtube.com/watch?v=dQw4w9WgXcQ&si=abc", I, 0));
    CHECK(link("https://youtu.be/dQw4w9WgXcQ", I, 0));
    CHECK(link("https://youtu.be/dQw4w9WgXcQ?t=90", I, 90));
    CHECK(link("https://www.youtube.com/shorts/dQw4w9WgXcQ", I, 0));
    CHECK(link("https://www.youtube.com/embed/dQw4w9WgXcQ?start=15s", I, 15));
    CHECK(link("https://www.youtube.com/live/dQw4w9WgXcQ", I, 0));
    CHECK(link("HTTPS://WWW.YOUTUBE.COM/watch?v=dQw4w9WgXcQ#frag", I, 0));
    CHECK(link("https://www.youtube.com/watch?feature=share&v=dQw4w9WgXcQ&t=1h", I, 0));      /* 1h: not a plain number */
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=PLxyz&index=3", I, 0));       /* the list is dropped */
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=999999", I, 0));                 /* silly start: ignored */
    /* refused */
    CHECK(link("", NULL, 0) && link("   ", NULL, 0));
    CHECK(link("https://www.youtube.com/playlist?list=PLxyz", NULL, 0));
    CHECK(link("https://www.youtube.com/channel/UCxxxxxxxxxxxxxxxxxxxxxx", NULL, 0));
    CHECK(link("https://www.youtube.com/@someone", NULL, 0));
    CHECK(link("https://www.youtube.com/", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=short", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXc!", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXcQQ", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=%64Qw4w9WgXcQ", NULL, 0));
    CHECK(link("https://youtu.be/", NULL, 0));
    CHECK(link("https://vimeo.com/12345678901", NULL, 0));
    CHECK(link("https://youtube.com.evil.example/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://notyoutube.com/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://evil.example/https://www.youtube.com/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://user@www.youtube.com/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://www.youtube.com:8080/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9WgXcQ https://evil.example", NULL, 0));
    CHECK(link("file:///etc/passwd", NULL, 0));
    CHECK(link("ftp://www.youtube.com/watch?v=dQw4w9WgXcQ", NULL, 0));
    CHECK(link("javascript:alert(1)", NULL, 0));
    CHECK(link("ytdl://dQw4w9WgXcQ", NULL, 0));
    CHECK(link("-f best https://youtu.be/dQw4w9WgXcQ", NULL, 0));
    CHECK(link("https://www.youtube.com/watch?v=dQw4w9\xc3\xa9XcQ", NULL, 0));
    {
        char longl[3000];
        memset(longl, 'a', sizeof longl - 1);
        longl[sizeof longl - 1] = 0;
        CHECK(link(longl, NULL, 0));
        char u[64], id[YT_ID_LEN + 1];
        CHECK(!youtube_parse_link(NULL, u, sizeof u, id, NULL) && !youtube_parse_link("x", u, 10, id, NULL));
    }
    CHECK(youtube_valid_id("a_-Z09abcde") && !youtube_valid_id("a_-Z09abcd") && !youtube_valid_id("a_-Z09abcd!") && !youtube_valid_id(NULL));

    /* the search address: one argument, trimmed, never an option */
    char su[512];
    CHECK(youtube_search_url("  hello world  ", 10, su, sizeof su) && !strcmp(su, "ytdl://ytsearch10:hello world"));
    CHECK(youtube_search_url("--exec rm -rf /\n\t;$(x)", 5, su, sizeof su) && !strcmp(su, "ytdl://ytsearch5:--exec rm -rf /  ;$(x)"));
    CHECK(!youtube_search_url("", 10, su, sizeof su) && !youtube_search_url("   \n ", 10, su, sizeof su) && !youtube_search_url(NULL, 10, su, sizeof su));
    CHECK(!youtube_search_url("x", 0, su, sizeof su) && !youtube_search_url("x", YT_RESULTS_MAX + 1, su, sizeof su));
    CHECK(!youtube_search_url("x", 10, su, 10));
    {
        char q[400];
        memset(q, 'b', sizeof q - 1);
        q[sizeof q - 1] = 0;
        CHECK(youtube_search_url(q, 10, su, sizeof su) && strlen(su) == strlen("ytdl://ytsearch10:") + YT_QUERY_MAX);
        /* a cut inside a multi-byte character backs up to the character before it */
        memset(q, 'c', YT_QUERY_MAX - 1);
        strcpy(q + YT_QUERY_MAX - 1, "\xc3\xa9zzzz");
        CHECK(youtube_search_url(q, 10, su, sizeof su));
        CHECK(strlen(su) == strlen("ytdl://ytsearch10:") + YT_QUERY_MAX - 1);
        CHECK_STR(youtube_search_url("caf\xc3\xa9 \xf0\x9f\x98\x80", 3, su, sizeof su) ? su : "", "ytdl://ytsearch3:caf\xc3\xa9 \xf0\x9f\x98\x80");
    }

    /* MPV options */
    YtMpvOption o[24];
    int n = youtube_search_options(o, 24, NULL, NULL);
    bool exclude = false, wl = false, noscripts = false;
    for (int i = 0; i < n; i++) {
        if (!strcmp(o[i].name, "script-opts") && strstr(o[i].value, "ytdl_hook-exclude=%2%%.")) exclude = true;
        if (!strcmp(o[i].name, "stream-lavf-o") && strstr(o[i].value, "protocol_whitelist=file")) wl = true;
        if (!strcmp(o[i].name, "load-scripts") && !strcmp(o[i].value, "no")) noscripts = true;
        if (!strcmp(o[i].name, "script-opts")) CHECK(!o[i].late);              /* the hook reads these at load */
    }
    CHECK(n > 0 && exclude && wl && noscripts);
    n = youtube_search_options(o, 24, "/opt/my tools/yt-dlp,x=1", NULL);
    int sp = 0;
    for (int i = 0; i < n; i++)
        if (!strcmp(o[i].name, "script-opts")) { sp++; CHECK(strstr(o[i].value, "ytdl_hook-ytdl_path=%24%/opt/my tools/yt-dlp,x=1,ytdl_hook-exclude=%2%%.") != NULL); }
    CHECK(sp == 1);                                                            /* one script-opts, path and exclusion together */
    CHECK(youtube_search_options(o, 3, NULL, NULL) == 0);
    n = youtube_play_options(o, 24, NULL, "/data/ytdlp-cache");
    bool ytdl = false, fmt = false;
    for (int i = 0; i < n; i++) {
        if (!strcmp(o[i].name, "ytdl") && !strcmp(o[i].value, "yes")) ytdl = true;
        if (!strcmp(o[i].name, "ytdl-format")) fmt = true;
        if (!strcmp(o[i].name, "ytdl-raw-options")) CHECK(!strcmp(o[i].value, "ignore-config=,no-playlist=,cache-dir=%17%/data/ytdlp-cache"));
        CHECK(strcmp(o[i].name, "script-opts"));                                 /* none without a custom path */
    }
    CHECK(ytdl && fmt);
    n = youtube_play_options(o, 24, "/usr/local/bin/yt-dlp", NULL);
    int found = 0;
    for (int i = 0; i < n; i++) found += !strcmp(o[i].name, "script-opts") && strstr(o[i].value, "%21%/usr/local/bin/yt-dlp");
    CHECK(found == 1);

    /* playlist entries become results only when they are YouTube video links */
    YtResult r;
    CHECK(youtube_result_from_entry(&r, "First result", "https://www.youtube.com/watch?v=dQw4w9WgXcQ"));
    CHECK_STR(r.id, "dQw4w9WgXcQ");
    CHECK_STR(r.url, "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    CHECK_STR(r.title, "First result");
    CHECK(youtube_result_from_entry(&r, NULL, "ytdl://dQw4w9WgXcQ") && !strcmp(r.title, "(untitled)") && !strcmp(r.id, "dQw4w9WgXcQ"));
    CHECK(youtube_result_from_entry(&r, "T", "https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=PLabc") && !strstr(r.url, "list"));
    CHECK(!youtube_result_from_entry(&r, "x", "https://evil.example/watch?v=dQw4w9WgXcQ"));
    CHECK(!youtube_result_from_entry(&r, "x", "/home/user/video.mkv") && !youtube_result_from_entry(&r, "x", NULL));
    CHECK(!youtube_result_from_entry(&r, "x", "ytdl://ytsearch5:hello"));
    {
        char lt[600];
        memset(lt, 'd', sizeof lt - 1);
        lt[sizeof lt - 1] = 0;
        CHECK(youtube_result_from_entry(&r, lt, "https://youtu.be/dQw4w9WgXcQ") && strlen(r.title) == sizeof r.title - 1);
        CHECK(youtube_result_from_entry(&r, "a\nb\xc3\xa9", "https://youtu.be/dQw4w9WgXcQ") && !strcmp(r.title, "a b\xc3\xa9"));
    }
    TEST_DONE();
}
