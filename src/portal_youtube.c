/* portal_youtube.c: the YouTube portal (0.4.0, docs/0.4.0.md). Search and pasted links only: no feed, comments,
 * pictures or history. Nothing here touches the network until the user said yes (youtube_allowed); the network use
 * itself is MPV's own yt-dlp support (ytsearch.c for the list, the video window for playing). Playback is its own
 * small session, outside the queue, the history and the playback bar, so nothing about it is stored anywhere. */
#include "app.h"
#include "screenshots.h"
#include "ytsearch.h"

#define RESULTS 20
#define SEARCH_TIMEOUT_MS 30000

static char g_query[256];
static YtSearch *g_search;
static Uint64 g_search_t0;
static YtResult g_res[RESULTS];
static int g_nres;
static char g_msg[300];
static bool g_searched;
static VideoSession g_vid;

/* ---- finding yt-dlp (only to say so kindly: MPV does the real lookup) ---- */

static bool file_exists(const char *p)
{
    SDL_PathInfo pi;
    return SDL_GetPathInfo(p, &pi) && pi.type == SDL_PATHTYPE_FILE;
}

static bool ytdlp_found(const App *a)
{
    if (a->set.ytdlp_path[0]) return file_exists(a->set.ytdlp_path);
    const char *path = SDL_getenv("PATH");
    if (!path) return false;
#ifdef _WIN32
    const char sep = ';';
    static const char *const names[] = { "yt-dlp.exe", "youtube-dl.exe", NULL };
#else
    const char sep = ':';
    static const char *const names[] = { "yt-dlp", "youtube-dl", NULL };
#endif
    while (*path) {
        const char *end = SDL_strchr(path, sep);
        size_t len = end ? (size_t)(end - path) : SDL_strlen(path);
        if (len > 0 && len < THC_PATH_MAX - 40) {
            for (int i = 0; names[i]; i++) {
                char full[THC_PATH_MAX];
                SDL_snprintf(full, sizeof full, "%.*s/%s", (int)len, path, names[i]);
                if (file_exists(full)) return true;
            }
        }
        if (!end) break;
        path = end + 1;
    }
    return false;
}

/* ---- the search ---- */

static int SDLCALL free_search_thread(void *p)
{
    ytsearch_free(p);                   /* may wait for a running yt-dlp: never on the UI thread */
    return 0;
}

static void cancel_search(void)
{
    if (!g_search) return;
    SDL_Thread *t = SDL_CreateThread(free_search_thread, "thc-ytfree", g_search);
    if (t) SDL_DetachThread(t);
    else ytsearch_free(g_search);
    g_search = NULL;
}

static void start_search(App *a)
{
    cancel_search();
    g_nres = 0;
    g_msg[0] = 0;
    g_searched = true;
    if (!a->set.youtube_allowed) {
        app_youtube_ask(a);
        return;
    }
    if (!app_mpv_ready(a)) {
        SDL_strlcpy(g_msg, "libmpv was not found. The YouTube portal needs MPV (libmpv) and yt-dlp.", sizeof g_msg);
        return;
    }
    if (!ytdlp_found(a)) {
        SDL_strlcpy(g_msg,
                    "yt-dlp was not found. Install it (pip install yt-dlp, your package manager, or yt-dlp's release page), "
                    "or set its path in Settings, Network, then search again.",
                    sizeof g_msg);
        return;
    }
    char cache[THC_PATH_MAX];
    SDL_snprintf(cache, sizeof cache, "%sytdlp-cache", a->data_dir);
    SDL_CreateDirectory(cache);
    g_search = ytsearch_start(&a->mpv, g_query, RESULTS, a->set.ytdlp_path, cache, g_msg, sizeof g_msg);
    g_search_t0 = SDL_GetTicks();
}

/* ---- playing: its own MPV window, outside the queue and the history ---- */

static void stop_playback(void)
{
    if (g_vid.h) video_stop(&g_vid);
}

void app_youtube_play(App *a, const char *url, const char *title)
{
    (void)title;
    if (!a->set.youtube_allowed) {
        app_youtube_ask(a);
        return;
    }
    if (!app_mpv_ready(a)) {
        app_toast(a, "libmpv was not found. Install mpv (libmpv) to play videos.");
        return;
    }
    if (!ytdlp_found(a)) {
        SDL_strlcpy(g_msg, "yt-dlp was not found. Install it, or set its path in Settings, Network.", sizeof g_msg);
        return;
    }
    stop_playback();
    player_stop(a);                      /* a local video or song pauses; YouTube never joins a queue */
    player_close_video(a);
    char cache[THC_PATH_MAX], shots[THC_PATH_MAX];
    SDL_snprintf(cache, sizeof cache, "%sytdlp-cache", a->data_dir);
    SDL_CreateDirectory(cache);
    screenshot_dir_resolve(a->data_dir, a->set.screenshot_dir, shots, sizeof shots);
    VideoOptions o;
    SDL_zero(o);
    o.config_dir = a->mpv_dir;
    o.wake_event = a->mpv_event;
    o.block_network = a->set.mpv_block_network;      /* ignored for this one playback: video.c lifts it for YouTube only */
    o.screenshot_dir = shots;
    o.screenshot_format = screenshot_format_name(a->set.screenshot_format);
    o.screenshot_template = screenshot_template(a->set.screenshot_template);
    o.youtube = true;
    o.ytdlp_path = a->set.ytdlp_path;
    o.ytdl_cache_dir = cache;
    if (!video_play(&g_vid, &a->mpv, url, &o)) {
        app_toast(a, "%s", g_vid.error[0] ? g_vid.error : "Could not start the video");
        return;
    }
    video_set_volume(&g_vid, a->set.volume);
}

/* ---- called from the main loop ---- */

bool youtube_busy(void)
{
    return g_search != NULL || g_vid.h != NULL;
}

void youtube_pump(App *a)
{
    if (!a->set.youtube_allowed) {                   /* turned off in Settings: everything stops at once */
        cancel_search();
        stop_playback();
        return;
    }
    if (g_search) {
        int rc = ytsearch_poll(g_search, g_res, RESULTS, &g_nres, g_msg, sizeof g_msg);
        if (rc != YTS_PENDING) {
            ytsearch_free(g_search);                 /* it has stopped: nothing is running, so this returns at once */
            g_search = NULL;
            a->ui.needs_redraw = true;
        } else if (SDL_GetTicks() - g_search_t0 > SEARCH_TIMEOUT_MS) {
            cancel_search();
            SDL_strlcpy(g_msg, "The search took too long. Check your connection and that yt-dlp is up to date.", sizeof g_msg);
        }
    }
    if (g_vid.h) {
        int f = video_pump(&g_vid);
        if (f & VIDEO_EV_ENDED) {
            if (g_vid.failed && g_vid.pos <= 0)
                app_toast(a, "YouTube could not play that. yt-dlp may be out of date, or the video is unavailable.");
            a->ui.needs_redraw = true;
        }
    }
}

void youtube_shutdown(void)
{
    if (g_search) {
        ytsearch_free(g_search);
        g_search = NULL;
    }
    stop_playback();
}

/* ---- the screen ---- */

/* Before consent: what this portal is and a button that asks. No search field, no request. */
static void ask_screen(App *a, SDL_FRect area)
{
    Ui *ui = &a->ui;
    const Theme *t = &ui->th;
    float w = SDL_min(dp(ui, 560), area.w - dp(ui, 48));
    float x = area.x + (area.w - w) / 2;
    float y = area.y + dp(ui, 90);
    float is = dp(ui, 72);
    ui_icon(ui, ICON_PLAY, (SDL_FRect){ x + (w - is) / 2, y, is, is }, t->accent);
    y += is + dp(ui, 18);
    ui_text_center(ui, FONT_BOLD, TS_H2, (SDL_FRect){ x, y, w, ui_line_h(ui, TS_H2) }, t->text, "YouTube", true);
    y += ui_line_h(ui, TS_H2) + dp(ui, 12);
    y += ui_text_wrap(ui, FONT_REGULAR, TS_BODY, x, y, w, t->text_dim,
                      "Search for a video or paste a link, and play it. No feed, no comments, no account, no recommendations. "
                      "It uses yt-dlp through MPV, so it needs the network, and nothing is contacted until you allow it.", 6);
    y += dp(ui, 22);
    float bw = dp(ui, 260);
    if (ui_button(ui, ui_id("yt-ask"), (SDL_FRect){ x + (w - bw) / 2, y, bw, dp(ui, 52) }, "Allow YouTube...", ICON_NONE, true))
        app_youtube_ask(a);
}

void portal_youtube(App *a, SDL_FRect area)
{
    if (!a->set.youtube_allowed) {
        ask_screen(a, area);
        return;
    }
    Ui *ui = &a->ui;
    const Theme *t = &ui->th;
    float pad = SDL_max(dp(ui, 32), (area.w - dp(ui, 900)) / 2);
    float w = area.w - 2 * pad;
    float y = area.y + dp(ui, 28);
    bool pending = g_search != NULL;

    /* a pasted link plays; anything else is a search */
    char link[64], id[YT_ID_LEN + 1];
    bool is_link = youtube_parse_link(g_query, link, sizeof link, id, NULL);

    float bh = dp(ui, 52), bw = dp(ui, is_link ? 190 : 140);
    SDL_FRect field = { area.x + pad, y, w - bw - dp(ui, 12), bh };
    Uint32 fid = ui_id("yt-query");
    if (ui->focus == 0) ui_focus(ui, fid);
    bool enter = ui_textfield(ui, fid, field, g_query, sizeof g_query, "Search YouTube, or paste a video link");
    bool go = ui_button(ui, ui_id("yt-go"), (SDL_FRect){ area.x + pad + w - bw, y, bw, bh },
                        pending ? "Cancel" : is_link ? "Play this link" : "Search", ICON_NONE, true);
    if (pending && go) {
        cancel_search();
        g_msg[0] = 0;
        g_searched = false;
    } else if (go || enter) {
        if (is_link) app_youtube_play(a, link, NULL);
        else if (g_query[0]) start_search(a);
    }
    y += bh + dp(ui, 14);

    float lh = ui_line_h(ui, TS_BODY);
    if (pending) {
        ui_text_fit(ui, FONT_REGULAR, TS_BODY, area.x + pad, y, w, t->text_dim, "Searching...");
        ui->needs_redraw = true;
    } else if (g_msg[0]) {
        y += ui_text_wrap(ui, FONT_REGULAR, TS_BODY, area.x + pad, y, w, t->text_dim, g_msg, 4);
    } else if (!g_searched) {
        y += ui_text_wrap(ui, FONT_REGULAR, TS_BODY, area.x + pad, y, w, t->text_dim,
                          "Type a search and press Enter, or paste a YouTube video link. Results are plain text: no pictures, "
                          "no recommendations, no comments, and nothing is saved.", 3);
    } else if (g_nres == 0) {
        ui_text_fit(ui, FONT_REGULAR, TS_BODY, area.x + pad, y, w, t->text_dim, "Nothing found.");
    }
    y += lh + dp(ui, 10);

    /* results: a title, and the video id quietly beneath */
    if (g_nres > 0) {
        SDL_FRect view = { area.x, y, area.w, area.y + area.h - y };
        float off = ui_scroll_begin(ui, ui_id("yt-scroll"), view, false);
        float cy = y - off;
        float rh = dp(ui, 64), gap = dp(ui, 8);
        for (int i = 0; i < g_nres; i++) {
            SDL_FRect r = { area.x + pad, cy, w, rh };
            Uint32 rid = ui_idi("yt-res", i);
            UiItemState st = ui_item(ui, rid, r);
            if (ui_visible(ui, r)) {
                float hv = ui_anim_id(ui, rid, (st.hover || st.focused) ? 1.0f : 0.0f, 16);
                ui_fill(ui, r, color_mix(t->surface, t->surface_hi, hv), dp(ui, 12));
                if (t->high_contrast) ui_stroke(ui, r, t->border, dp(ui, 12), dp(ui, 1));
                float is = dp(ui, 22);
                ui_icon(ui, ICON_PLAY, (SDL_FRect){ r.x + dp(ui, 18), r.y + (r.h - is) / 2, is, is }, hv > 0.5f ? t->accent : t->text_dim);
                float tx = r.x + dp(ui, 56);
                ui_text_fit(ui, FONT_BOLD, TS_BODY, tx, r.y + dp(ui, 10), r.w - dp(ui, 74), t->text, g_res[i].title);
                ui_text_fit(ui, FONT_REGULAR, TS_SMALL, tx, r.y + dp(ui, 10) + ui_line_h(ui, TS_BODY), r.w - dp(ui, 74), t->text_dim,
                            g_res[i].id);
                if (st.focused) ui_focus_ring(ui, r, dp(ui, 12));
            }
            if (st.activated) app_youtube_play(a, g_res[i].url, g_res[i].title);
            cy += rh + gap;
        }
        ui_scroll_end(ui, cy + off - y);
    }
}
