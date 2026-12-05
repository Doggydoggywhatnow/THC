/* THC: a lightweight multimedia player for the music and videos you have. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdarg.h>
#include <string.h>

#include "app.h"
#include "backup.h"
#include "hotkeys.h"

/* ------------------------------------------------------------------------ */
/* History cache: library pages ask for many files every frame.              */
/* ------------------------------------------------------------------------ */

#define HCACHE 8192
typedef struct HSlot {
    Uint64 key;
    Uint64 ver;
    bool found;
    HistoryEntry e;
} HSlot;
static HSlot g_hcache[HCACHE];
static Uint64 g_hver = 1;

static Uint64 hash64(const char *s, Sint64 size)
{
    Uint64 h = 1469598103934665603ull;
    while (*s) { h ^= (Uint8)*s++; h *= 1099511628211ull; }
    h ^= (Uint64)size;
    h *= 1099511628211ull;
    return h ? h : 1;
}

bool app_history(App *a, const FsNode *file, HistoryEntry *e)
{
    char rel[THC_PATH_MAX];
    fs_relpath(file, rel, sizeof rel);
    Uint64 k = hash64(rel, file->size);
    HSlot *s = &g_hcache[k & (HCACHE - 1)];
    if (s->key != k || s->ver != g_hver) {
        s->key = k;
        s->ver = g_hver;
        s->found = history_get(a->hist, rel, file->size, &s->e);
    }
    *e = s->e;
    return s->found;
}

void app_history_changed(void) { g_hver++; }
Uint64 app_history_version(void) { return g_hver; }

/* ------------------------------------------------------------------------ */

void app_toast(App *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    SDL_vsnprintf(a->toast, sizeof a->toast, fmt, ap);
    va_end(ap);
    a->toast_until = a->ui.time + 3.5;
}

bool app_mpv_ready(App *a)
{
    if (!a->mpv_tried) {
        a->mpv_tried = true;
        a->have_mpv = mpv_dyn_load(&a->mpv, a->set.libmpv_path);
        SDL_Log(a->have_mpv ? "THC: libmpv loaded" : "libmpv not found: video playback is disabled");
    }
    return a->have_mpv;
}

void app_confirm(App *a, int action, int arg, const char *title, const char *body, const char *yes)
{
    a->confirm.open = true;
    a->confirm.fresh = true;
    a->confirm.action = action;
    a->confirm.arg = arg;
    SDL_strlcpy(a->confirm.title, title, sizeof a->confirm.title);
    SDL_strlcpy(a->confirm.body, body, sizeof a->confirm.body);
    SDL_strlcpy(a->confirm.yes, yes, sizeof a->confirm.yes);
    SDL_strlcpy(a->confirm.no, "Cancel", sizeof a->confirm.no);
}

void app_youtube_ask(App *a)
{
    app_confirm(a, CONFIRM_YOUTUBE, 0, "Allow YouTube to use the network?",
                "THC will run yt-dlp through MPV, which contacts YouTube. YouTube sees your IP address and what you search for and watch. "
                "THC itself makes no connection, saves nothing and uses no account. If \"Block network in MPV\" is on, it is lifted only "
                "while a YouTube video plays. You can turn this off again in Settings, Network.",
                "Allow YouTube");
    SDL_strlcpy(a->confirm.no, "Not now", sizeof a->confirm.no);
}

static void SDLCALL export_chosen(void *ud, const char *const *list, int filter)
{
    (void)filter;
    App *a = ud;
    if (!list || !list[0]) return;
    FILE *f = fopen(list[0], "wb");
    bool json = SDL_strstr(list[0], ".csv") == NULL;
    bool ok = f && history_export(a->hist, f, json, -1);
    if (f) fclose(f);
    SDL_Log("history export to %s: %s", list[0], ok ? "ok" : "failed");
}

void app_export_history(App *a, bool json)
{
    static const SDL_DialogFileFilter jf[] = { { "JSON", "json" } }, cf[] = { { "CSV", "csv" } };
    SDL_ShowSaveFileDialog(export_chosen, a, a->win, json ? jf : cf, 1, json ? "thc-history.json" : "thc-history.csv");
    app_toast(a, "Choose where to save your history. THC writes only that file.");
}

void queue_confirmed_clear(App *a, int queue);   /* player.c */

static bool g_nsfw_confirmed;     /* the user said yes to "open the NSFW portal?" for this visit */

static void run_confirmed(App *a)
{
    switch (a->confirm.action) {
    case CONFIRM_CLEAR_HISTORY:
        if (a->confirm.arg < 0) {
            history_clear(a->hist);
        } else {
            history_clear_kind(a->hist, a->confirm.arg);
        }
        if (a->confirm.arg < 0 || a->confirm.arg == KIND_VIDEO) video_clear_watch_later(a->mpv_dir);
        app_history_changed();
        app_toast(a, "History cleared");
        break;
    case CONFIRM_CLEAR_QUEUE:
        queue_confirmed_clear(a, a->confirm.arg);
        break;
    case CONFIRM_DELETE_SHOT: screenshots_confirmed_delete(a); break;
    case CONFIRM_OPEN_NSFW: g_nsfw_confirmed = true; app_go(a, SCREEN_NSFW); break;
    case CONFIRM_YOUTUBE:
        a->set.youtube_allowed = true;
        app_save_settings(a);
        app_toast(a, "YouTube is allowed. Turn it off in Settings, Network.");
        break;
    case CONFIRM_RESTORE: {
        BackupOptions opt = { a->bk_history, a->bk_screens };
        char err[256] = "";
        if (backup_stage_restore(a->data_dir, a->restore_folder, &opt, err, sizeof err))
            app_toast(a, "Restore ready. It is applied when THC starts next.");
        else
            app_toast(a, "%s", err);
        break;
    }
    }
}

void app_save_settings(App *a)
{
    if (!settings_save(&a->set, a->settings_path)) SDL_Log("could not save %s", a->settings_path);
}

void app_apply_appearance(App *a)
{
    if (a->set.theme == THEME_SYSTEM) a->dark = SDL_GetSystemTheme() != SDL_SYSTEM_THEME_LIGHT;
    else a->dark = a->set.theme == THEME_DARK;
    a->ui.text_scale = a->set.text_scale;
    a->ui.ui_scale = a->set.ui_scale;
    a->ui.reduced_motion = a->set.reduced_motion;
}

static int portal_of(Screen s)
{
    switch (s) {
    case SCREEN_MUSIC: return PORTAL_MUSIC;
    case SCREEN_BOOKS: return PORTAL_BOOKS;
    case SCREEN_NSFW: return PORTAL_NSFW;
    case SCREEN_YOUTUBE: return PORTAL_YOUTUBE;
    case SCREEN_SETTINGS: case SCREEN_SETUP: return PORTAL_NEUTRAL;
    default: return PORTAL_VIDEO;
    }
}

void app_go(App *a, Screen s)
{
    if (a->screen == s) {
        /* pressing the current tab again goes back to the portal's start */
        if (s == SCREEN_VIDEO) nav_reset(&a->vnav);
        if (s == SCREEN_MUSIC) nav_reset(&a->mnav);
        if (s == SCREEN_BOOKS) nav_reset(&a->bnav);
        return;
    }
    if (s == SCREEN_NSFW) {
        if (!app_nsfw_tab_visible(a)) return;                 /* off or hidden: there is no such place */
        if (a->set.nsfw_confirm_before_open && !g_nsfw_confirmed) {
            app_confirm(a, CONFIRM_OPEN_NSFW, 0, "Open the NSFW portal?", "It shows items you marked NSFW.", "Open");
            return;
        }
    }
    if ((a->screen == SCREEN_MUSIC && a->set.search_clear_on_leave) || a->screen == SCREEN_NSFW || s == SCREEN_NSFW)
        music_search_clear();                                 /* a search never carries over into or out of the NSFW portal */
    if (a->screen == SCREEN_NSFW) g_nsfw_confirmed = false;
    if (s >= SCREEN_VIDEO && s <= SCREEN_SHOTS) {
        a->last_portal = s;
        a->set.last_portal = s - SCREEN_VIDEO;
    }
    a->screen = s;
    a->ui.focus = 0;
    if (s == SCREEN_YOUTUBE && !a->set.youtube_allowed) app_youtube_ask(a);     /* the prompt comes before any use */
}

char *app_full_path(const App *a, int root, const FsNode *n, char *buf, size_t cap)
{
    char rel[THC_PATH_MAX];
    fs_relpath(n, rel, sizeof rel);
    const char *base = a->lib.path[root];
    size_t bl = strlen(base);
    bool sep = bl > 0 && (base[bl - 1] == '/' || base[bl - 1] == '\\');
#ifdef _WIN32
    for (char *p = rel; *p; p++) if (*p == '/') *p = '\\';
    SDL_snprintf(buf, cap, "%s%s%s", base, sep ? "" : "\\", rel);
#else
    SDL_snprintf(buf, cap, "%s%s%s", base, sep ? "" : "/", rel);
#endif
    return buf;
}

void app_rescan(App *a)
{
    scan_start(a);
}

void app_rebuild_library(App *a)
{
    LibraryRoot roots[1 + SECTION_COUNT];
    int n = 0;
    roots[n++] = (LibraryRoot){ a->lib.root[ROOT_VIDEO], ROOT_VIDEO, -1 };
    for (int i = 0; i < SECTION_COUNT; i++)
        roots[n++] = (LibraryRoot){ a->lib.root[ROOT_SECTION0 + i], ROOT_SECTION0 + i, i };
    library_clear(&a->vlib);
    library_build(&a->vlib, roots, n, &a->set);
    /* the NSFW portal's own video library, from the NSFW-only trees */
    LibraryRoot nroots[1 + SECTION_COUNT];
    int nn = 0;
    nroots[nn++] = (LibraryRoot){ a->nlib.root[ROOT_VIDEO], ROOT_VIDEO, -1 };
    for (int i = 0; i < SECTION_COUNT; i++)
        nroots[nn++] = (LibraryRoot){ a->nlib.root[ROOT_SECTION0 + i], ROOT_SECTION0 + i, i };
    /* the NSFW folder's videos are movies and shows of its own root (#34) */
    LibraryRoot nroots2[2 + SECTION_COUNT];
    memcpy(nroots2, nroots, sizeof(LibraryRoot) * (size_t)nn);
    if (a->nlib.root[ROOT_NSFW]) nroots2[nn++] = (LibraryRoot){ a->nlib.root[ROOT_NSFW], ROOT_NSFW, -1 };
    library_clear(&a->nvlib);
    library_build(&a->nvlib, nroots2, nn, &a->set);
}

/* ------------------------------------------------------------------------ */
/* Folder picker                                                              */
/* ------------------------------------------------------------------------ */

static void SDLCALL folder_chosen(void *ud, const char *const *list, int filter)
{
    (void)filter;
    App *a = ud;
    if (!list || !list[0]) return;
    SDL_LockMutex(a->dlg_mutex);
    SDL_strlcpy(a->dlg_path, list[0], sizeof a->dlg_path);
    a->dlg_ready = true;
    SDL_UnlockMutex(a->dlg_mutex);
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = a->mpv_event;
    SDL_PushEvent(&ev);
}

void app_pick_folder(App *a, int target, const char *current)
{
    a->dlg_target = target;
    SDL_ShowOpenFolderDialog(folder_chosen, a, a->win, current && *current ? current : NULL, false);
}

static char *folder_setting(App *a, int target)
{
    switch (target) {
    case 0: return a->set.music_dir;
    case 1: return a->set.video_dir;
    case 2: return a->set.books_dir;
    default:
        if (target >= 3 && target < 3 + SECTION_COUNT) return a->set.section_dir[target - 3];
        if (target == 3 + SECTION_COUNT) return a->set.nsfw_dir;      /* the NSFW folder (#34) */
        return NULL;
    }
}

void app_pick_backup_folder(App *a, bool restore)
{
    a->dlg_target = restore ? DLG_RESTORE : DLG_BACKUP;
    SDL_ShowOpenFolderDialog(folder_chosen, a, a->win, NULL, false);
    app_toast(a, restore ? "Choose a THC backup folder. THC only reads it." : "Choose where to put the backup.");
}

void app_nsfw_export_tags(App *a)
{
    if (!a->nsfw_unlocked) return;                        /* the list names what is marked: the lock must be open */
    a->dlg_target = DLG_NSFW_EXPORT;
    static const SDL_DialogFileFilter tf[] = { { "Text", "txt" } };
    SDL_ShowSaveFileDialog(folder_chosen, a, a->win, tf, 1, "thc-nsfw-marks.txt");
}

void app_nsfw_import_tags(App *a)
{
    if (!a->nsfw_unlocked) return;
    a->dlg_target = DLG_NSFW_IMPORT;
    static const SDL_DialogFileFilter tf[] = { { "Text", "txt" } };
    SDL_ShowOpenFileDialog(folder_chosen, a, a->win, tf, 1, NULL, false);
}

static void nsfw_list_dialog_done(App *a)
{
    if (a->dlg_target == DLG_NSFW_EXPORT) {
        FILE *f = fopen(a->dlg_path, "wb");
        int n = f ? nsfw_export(a->nsfw, f) : -1;
        if (f) fclose(f);
        app_toast(a, n >= 0 ? "Marks exported" : "Could not write the file");
    } else {
        FILE *f = fopen(a->dlg_path, "rb");
        int n = f ? nsfw_import(a->nsfw, a->hist, f) : -1;
        if (f) fclose(f);
        if (n >= 0) { a->nsfw_refresh = true; app_toast(a, "Imported %d mark%s", n, n == 1 ? "" : "s"); }
        else app_toast(a, "Could not read the file");
    }
}

static void backup_dialog_done(App *a)
{
    if (a->dlg_target == DLG_NSFW_EXPORT || a->dlg_target == DLG_NSFW_IMPORT) {
        nsfw_list_dialog_done(a);
        return;
    }
    BackupOptions opt = { a->bk_history, a->bk_screens };
    char err[256] = "", out[THC_PATH_MAX];
    if (a->dlg_target == DLG_BACKUP) {
        if (backup_create(a->data_dir, a->hist, a->dlg_path, &opt, THC_VERSION, out, sizeof out, err, sizeof err))
            app_toast(a, "Backup saved");
        else
            app_toast(a, "%s", err);
        return;
    }
    BackupInfo info;
    if (!backup_inspect(a->dlg_path, THC_VERSION, &info, err, sizeof err)) {
        app_toast(a, "%s", err);
        return;
    }
    SDL_strlcpy(a->restore_folder, a->dlg_path, sizeof a->restore_folder);
    char body[320];
    SDL_snprintf(body, sizeof body,
                 "Backup from THC %s: settings%s%s%s. %sYour current files are saved in a pre-restore folder first. "
                 "The restore is applied the next time THC starts.",
                 info.version[0] ? info.version : "(unknown)", info.has_mpv ? ", MPV setup" : "",
                 info.has_history && a->bk_history ? ", history" : "",
                 info.has_screenshots && a->bk_screens ? ", screenshots" : "",
                 info.newer ? "It is from a newer THC: THC restores what it understands. " : "");
    app_confirm(a, CONFIRM_RESTORE, 0, "Restore this backup?", body, "Restore");
}

static void poll_dialog(App *a)
{
    SDL_LockMutex(a->dlg_mutex);
    if (a->dlg_ready && a->dlg_target >= DLG_BACKUP) {
        a->dlg_ready = false;
        SDL_UnlockMutex(a->dlg_mutex);
        backup_dialog_done(a);
        return;
    }
    if (a->dlg_ready) {
        char *dst = folder_setting(a, a->dlg_target);
        if (dst) SDL_strlcpy(dst, a->dlg_path, THC_PATH_MAX);
        a->dlg_ready = false;
        if (a->set.setup_done) {
            app_save_settings(a);
            app_rescan(a);
        }
    }
    SDL_UnlockMutex(a->dlg_mutex);
}

/* ------------------------------------------------------------------------ */
/* Video playback                                                             */
/* ------------------------------------------------------------------------ */

/* The "now playing in mpv" pill shown while a video plays. */
static void video_pill(App *a)
{
    if (!a->video.active) return;
    Ui *ui = &a->ui;
    const Theme *t = &ui->th;
    float h = dp(ui, 56);
    float w = SDL_min(ui->w - dp(ui, 48), dp(ui, 560));
    SDL_FRect r = { (ui->w - w) / 2, ui->h - music_bar_height(a) - h - dp(ui, 24), w, h };
    ui_shadow(ui, r, h / 2, dp(ui, 28), t->shadow);
    ui_fill(ui, r, t->surface_hi, h / 2);
    if (t->high_contrast) ui_stroke(ui, r, t->border, h / 2, dp(ui, 2));
    float is = dp(ui, 28);
    ui_circle(ui, r.x + h / 2, r.y + h / 2, is / 2 + dp(ui, 4), t->accent);
    ui_icon(ui, a->video.paused ? ICON_PAUSE : ICON_PLAY,
            (SDL_FRect){ r.x + h / 2 - is * 0.35f, r.y + h / 2 - is * 0.35f, is * 0.7f, is * 0.7f }, t->on_accent);
    float x = r.x + h + dp(ui, 4);
    float bw = dp(ui, 84);
    char tm[64], p[32], d[32];
    fmt_time(a->video.pos, p, sizeof p);
    fmt_time(a->video.duration, d, sizeof d);
    SDL_snprintf(tm, sizeof tm, "Playing in mpv  \xC2\xB7  %s / %s", p, d);
    ui_text_fit(ui, FONT_BOLD, TS_BODY, x, r.y + dp(ui, 8), r.w - (x - r.x) - bw - dp(ui, 16), t->text, a->play_title);
    ui_text_fit(ui, FONT_REGULAR, TS_SMALL, x, r.y + dp(ui, 8) + ui_line_h(ui, TS_BODY), r.w - (x - r.x) - bw - dp(ui, 16),
                t->text_dim, tm);
    float frac = a->video.duration > 0 ? (float)(a->video.pos / a->video.duration) : 0;
    ui_progress(ui, (SDL_FRect){ r.x + h / 2, r.y + h - dp(ui, 4), r.w - h, dp(ui, 3) }, frac, t->accent);
    ui->layer = 1;
    if (ui_button(ui, ui_id("video-stop"), (SDL_FRect){ r.x + r.w - bw - dp(ui, 8), r.y + dp(ui, 8), bw, h - dp(ui, 16) },
                  "Stop", ICON_NONE, false)) {
        player_close_video(a);
    }
    ui->layer = 0;
}

/* ------------------------------------------------------------------------ */
/* Hotkeys                                                                    */
/* ------------------------------------------------------------------------ */

static void toggle_theme(App *a)
{
    a->set.theme = a->dark ? THEME_LIGHT : THEME_DARK;
    app_apply_appearance(a);
    app_save_settings(a);
}

static void change_text(App *a, float d)
{
    a->set.text_scale = SDL_clamp(a->set.text_scale + d, 0.75f, 2.0f);
    app_apply_appearance(a);
    app_save_settings(a);
    app_toast(a, "Text size %d%%", (int)(a->set.text_scale * 100 + 0.5f));
}

static bool handle_hotkey(App *a, const SDL_KeyboardEvent *k)
{
    for (int i = 0; i < ACT_COUNT; i++) {
        if (!hotkey_matches(a->set.hotkey[i], k->key, k->mod)) continue;
        switch ((Action)i) {
        case ACT_PORTAL_VIDEO: app_go(a, SCREEN_VIDEO); return true;
        case ACT_PORTAL_MUSIC: app_go(a, SCREEN_MUSIC); return true;
        case ACT_PORTAL_BOOKS: app_go(a, SCREEN_BOOKS); return true;
        case ACT_PORTAL_SHOTS: app_go(a, SCREEN_SHOTS); return true;
        case ACT_NSFW_MARK:
        case ACT_NSFW_PANIC:
        case ACT_NSFW_TAB: return app_nsfw_hotkey(a, (Action)i);
        case ACT_SETTINGS: app_go(a, SCREEN_SETTINGS); return true;
        case ACT_TOGGLE_THEME: toggle_theme(a); return true;
        case ACT_SEARCH:
            app_go(a, SCREEN_MUSIC);
            nav_reset(&a->mnav);
            music_search_focus(a);
            return true;
        case ACT_ONTOP: player_cycle_ontop(a); return true;
        case ACT_RESCAN: app_rescan(a); app_toast(a, "Rescanning your library"); return true;
        case ACT_TEXT_BIGGER: change_text(a, 0.1f); return true;
        case ACT_TEXT_SMALLER: change_text(a, -0.1f); return true;
        case ACT_TOGGLE_WATCHED: {
            const FsNode *f = a->focus_file;
            if (!f || f->dir || f->kind != MK_VIDEO) return false;
            HistoryEntry e;
            bool w = app_history(a, f, &e) && e.watched;
            char rel[THC_PATH_MAX];
            if (app_history_ok_node(a, KIND_VIDEO, f)) {
                history_set_watched(a->hist, fs_relpath(f, rel, sizeof rel), f->size, !w);
                app_history_changed();
            }
            app_toast(a, w ? "Marked as not watched" : "Marked as watched");
            return true;
        }
        case ACT_FULLSCREEN: {
            bool fs = (SDL_GetWindowFlags(a->win) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(a->win, !fs);
            return true;
        }
        default:
            if (music_hotkey(a, (Action)i)) return true;
            if (queue_hotkey(a, (Action)i)) return true;
            break;
        }
    }
    return false;
}

static void go_back(App *a)
{
    switch (a->screen) {
    case SCREEN_VIDEO: nav_pop(a, &a->vnav); break;
    case SCREEN_MUSIC: nav_pop(a, &a->mnav); break;
    case SCREEN_BOOKS: nav_pop(a, &a->bnav); break;
    case SCREEN_SHOTS: screenshots_back(); break;
    case SCREEN_NSFW: {
        if (a->nsfw_sub == 3) { screenshots_back_nsfw(); break; }
        if (a->nsfw_sub == 4) { nsfw_folders_back(a); break; }
        PortalNav *nav = a->nsfw_sub == 0 ? &a->nvnav : a->nsfw_sub == 1 ? &a->nmnav : &a->nbnav;
        app_nsfw_view_enter(a);
        nav_pop(a, nav == &a->nvnav ? &a->vnav : nav == &a->nmnav ? &a->mnav : &a->bnav);
        app_nsfw_view_leave(a);
        break;
    }
    case SCREEN_SETTINGS: app_go(a, a->last_portal ? a->last_portal : SCREEN_VIDEO); break;
    default: break;
    }
}

/* ------------------------------------------------------------------------ */

static void debug_script(App *a, Uint64 frame_no);

static void frame(App *a)
{
    Ui *ui = &a->ui;
    ui->th = theme_make(portal_of(a->screen), a->dark, a->set.high_contrast, a->set.accent);
    ui->modal_layer = (a->confirm.open || queue_menu_open()) ? UI_MODAL_LAYER : 0;
    app_nsfw_frame(a);
    if (a->screen == SCREEN_NSFW && !app_nsfw_tab_visible(a)) app_go(a, a->last_portal ? a->last_portal : SCREEN_VIDEO);
    if (a->screen == SCREEN_YOUTUBE && !a->set.youtube_tab) app_go(a, a->last_portal ? a->last_portal : SCREEN_VIDEO);
    ui_begin(ui);
    a->focus_file = NULL;
    art_frame(a);
    SDL_SetRenderDrawColor(a->ren, ui->th.bg.r, ui->th.bg.g, ui->th.bg.b, 255);
    SDL_RenderClear(a->ren);
    chrome_background(a);

    if (a->screen == SCREEN_SETUP) {
        screen_setup(a);
    } else {
        float top = dp(ui, TOPBAR_DP);
        float bottom = music_bar_height(a);
        float panel = queue_panel_width(a);
        SDL_FRect area = { 0, top, (float)ui->w - panel, ui->h - top - bottom };
        switch (a->screen) {
        case SCREEN_VIDEO: portal_video(a, area); break;
        case SCREEN_MUSIC: portal_music(a, area); break;
        case SCREEN_BOOKS: portal_books(a, area); break;
        case SCREEN_SHOTS: portal_screenshots(a, area); break;
        case SCREEN_NSFW: portal_nsfw(a, area); break;
        case SCREEN_YOUTUBE: portal_youtube(a, area); break;
        case SCREEN_SETTINGS: screen_settings(a, area); break;
        default: break;
        }
        chrome_topbar(a);
        if (panel > 0) queue_panel(a, (SDL_FRect){ ui->w - panel, top, panel, ui->h - top - bottom });
        music_bar(a);
        video_pill(a);
    }
    chrome_toast(a);
    queue_menu_draw(a);
    if (a->confirm.open) {
        int r = ui_confirm_dialog(ui, a->confirm.title, a->confirm.body, a->confirm.yes, a->confirm.no, a->confirm.fresh);
        a->confirm.fresh = false;
        if (r) {
            a->confirm.open = false;
            if (r == 1) run_confirmed(a);
        }
    }
    ui_end(ui);
    debug_script(a, ui->frame);
    SDL_RenderPresent(a->ren);

    if (ui->text_active && !SDL_TextInputActive(a->win)) SDL_StartTextInput(a->win);
    else if (!ui->text_active && SDL_TextInputActive(a->win)) SDL_StopTextInput(a->win);
}

/* Developer aid: THC_KEYS="Down,Down,Return" types keys after start-up and
 * THC_SCREENSHOT=out.bmp saves the window once they are done, then quits.
 * Used to check the UI in CI-like headless runs. */
static void debug_script(App *a, Uint64 frame_no)
{
    static const char *keys;
    static const char *shot;
    static bool init;
    static Uint64 next = 20;
    static bool pending_click;
    static float click_x, click_y;
    static int click_button = SDL_BUTTON_LEFT;
    if (!init) {
        init = true;
        keys = SDL_getenv("THC_KEYS");
        shot = SDL_getenv("THC_SCREENSHOT");
    }
    if (!keys && !shot) return;
    a->ui.needs_redraw = true;
    if (frame_no < next) return;
    if (pending_click) {
        SDL_Event ev;
        SDL_zero(ev);
        pending_click = false;
        ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.button = (Uint8)click_button;
        ev.button.x = click_x;
        ev.button.y = click_y;
        ev.button.down = true;
        SDL_PushEvent(&ev);
        ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.down = false;
        SDL_PushEvent(&ev);
        next = frame_no + 8;
        return;
    }
    if (keys && *keys) {
        char name[32];
        size_t n = strcspn(keys, ",");
        SDL_strlcpy(name, keys, SDL_min(n + 1, sizeof name));
        keys += n + (keys[n] == ',');
        SDL_Event ev;
        SDL_zero(ev);
        if (!SDL_strncmp(name, "text:", 5)) {
            ev.type = SDL_EVENT_TEXT_INPUT;
            ev.text.text = SDL_strdup(name + 5);
            SDL_PushEvent(&ev);
            next = frame_no + 8;
            return;
        }
        if (!SDL_strncmp(name, "wait", 4)) {
            next = frame_no + 60;
            return;
        }
        if (!SDL_strncmp(name, "click:", 6) || !SDL_strncmp(name, "rclick:", 7)) {
            float x = 0, y = 0;
            click_button = name[0] == 'r' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            SDL_sscanf(name + (name[0] == 'r' ? 7 : 6), "%f:%f", &x, &y);
            ev.type = SDL_EVENT_MOUSE_MOTION;
            ev.motion.x = x;
            ev.motion.y = y;
            SDL_PushEvent(&ev);
            next = frame_no + 4;
            pending_click = true;
            click_x = x;
            click_y = y;
            return;
        }
        if (0) {
            float x = 0, y = 0;
            ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            ev.button.button = SDL_BUTTON_LEFT;
            ev.button.x = x;
            ev.button.y = y;
            ev.button.down = true;
            SDL_PushEvent(&ev);
            ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
            ev.button.down = false;
            SDL_PushEvent(&ev);
        } else {
            SDL_Keymod mod = 0;
            const char *k = name;
            for (bool more = true; more;) {        /* "Ctrl+Shift+H": any number of modifier prefixes */
                more = false;
                if (!SDL_strncmp(k, "Shift+", 6)) { mod |= SDL_KMOD_LSHIFT; k += 6; more = true; }
                if (!SDL_strncmp(k, "Ctrl+", 5)) { mod |= SDL_KMOD_LCTRL; k += 5; more = true; }
            }
            ev.type = SDL_EVENT_KEY_DOWN;
            ev.key.key = SDL_GetKeyFromName(k);
            ev.key.mod = mod;
            ev.key.down = true;
            SDL_PushEvent(&ev);
        }
        next = frame_no + 8;
        return;
    }
    if (shot) {
        SDL_Surface *s = SDL_RenderReadPixels(a->ren, NULL);
        if (s) {
            SDL_SaveBMP(s, shot);
            SDL_DestroySurface(s);
        }
    }
    a->running = false;
}

/* History asks whether a path is still in the library before it lets a "moved" file take a row (#24).
 * While a scan runs, or before the first one, nothing can be said, so the answer is "yes, it exists". */
static bool history_exists_check(void *ud, const char *rel)
{
    App *a = ud;
    if (a->scanning) return true;
    bool any = false;
    for (int r = 0; r < ROOT_COUNT; r++) {            /* the whole scan, NSFW items included */
        if (!a->full.root[r]) continue;
        any = true;
        if (fs_find(a->full.root[r], rel)) return true;
    }
    return !any;
}

static void handle_event(App *a, SDL_Event *ev)
{
    Ui *ui = &a->ui;
    if (ev->type == SDL_EVENT_QUIT) {
        a->running = false;
        return;
    }
    if (ev->type == SDL_EVENT_SYSTEM_THEME_CHANGED) {
        app_apply_appearance(a);
        return;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_WHEEL ||
        ev->type == SDL_EVENT_TEXT_INPUT)
        a->last_input = ui->time;                      /* activity, for the NSFW auto-relock */
    bool used = ui_event(ui, ev);
    if (ev->type == SDL_EVENT_KEY_DOWN && !used) {
        SDL_Keycode k = ev->key.key;
        if (music_media_key(a, k)) return;
        if (a->confirm.open) {
            if (k == SDLK_ESCAPE) a->confirm.open = false;
            return;
        }
        if (queue_menu_open()) {
            if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) queue_menu_close();
            else if (k != SDLK_RETURN && k != SDLK_UP && k != SDLK_DOWN && k != SDLK_TAB) return;
            if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) return;
        }
        if (ui->text_active) {
            if (k == SDLK_ESCAPE) ui->focus = 0;
            return;
        }
        if (a->screen == SCREEN_SETTINGS && settings_capture_key(a, &ev->key)) return;
        if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE || k == SDLK_AC_BACK) {
            go_back(a);
            return;
        }
        if (a->screen != SCREEN_SETUP) handle_hotkey(a, &ev->key);
    }
    if (ui->key_back) {
        ui->key_back = false;
        go_back(a);
    }
}

int main(int argc, char **argv)
{
    perf_init();                          /* THC_PERF: the time to the first frame counts from here */
    (void)argc;
    (void)argv;
    static App app;
    App *a = &app;
    SDL_SetAppMetadata("THC", THC_VERSION, "org.thc.player");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }

    /* Data lives in the OS standard data directory. */
    char *pref = SDL_GetPrefPath("THC", "THC");
    SDL_strlcpy(a->data_dir, pref ? pref : "./", sizeof a->data_dir);
    SDL_free(pref);
    {   /* a restore chosen last time is applied now, before anything is opened */
        char rerr[256] = "";
        if (backup_apply_staged(a->data_dir, rerr, sizeof rerr)) SDL_Log("a restore was applied");
        else if (rerr[0]) SDL_Log("restore: %s", rerr);
    }
    SDL_snprintf(a->mpv_dir, sizeof a->mpv_dir, "%smpv", a->data_dir);
    SDL_CreateDirectory(a->mpv_dir);
    SDL_snprintf(a->settings_path, sizeof a->settings_path, "%ssettings.ini", a->data_dir);
    settings_defaults(&a->set);
    settings_load(&a->set, a->settings_path);

    char db[THC_PATH_MAX + 16], err[256];
    SDL_snprintf(db, sizeof db, "%shistory.db", a->data_dir);
    a->hist = history_open(db, err, sizeof err);
    if (!a->hist) SDL_Log("history database: %s", err);
    history_set_exists_check(a->hist, history_exists_check, a);
    app_nsfw_init(a);

    /* libmpv is not loaded here: app_mpv_ready() does it when something first needs it (#29) */
    a->mpv_event = SDL_RegisterEvents(1);
    a->dlg_mutex = SDL_CreateMutex();

    a->win = SDL_CreateWindow("THC", 1280, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!a->win) {
        SDL_Log("window: %s", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(a->win, 640, 480);
    a->ren = SDL_CreateRenderer(a->win, NULL);
    if (!a->ren) {
        SDL_Log("renderer: %s", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(a->ren, 1);
    if (!ui_init(&a->ui, a->win, a->ren, a->set.font_path)) {
        SDL_Log("ui init failed");
        return 1;
    }
    app_apply_appearance(a);
    music_init(a);

    if (!a->set.setup_done) {
        a->screen = SCREEN_SETUP;
    } else {
        a->screen = (Screen)(SCREEN_VIDEO + a->set.last_portal);
        a->last_portal = a->screen;
        app_rescan(a);
    }

    a->running = true;
    while (a->running) {
        SDL_Event ev;
        bool busy = a->ui.needs_redraw || a->video.active || a->scanning || a->toast[0] || music_busy(a) || youtube_busy();
        if (!busy) {
            if (SDL_WaitEventTimeout(&ev, 1000)) handle_event(a, &ev);
        }
        while (SDL_PollEvent(&ev)) handle_event(a, &ev);
        poll_dialog(a);
        queue_poll(a);
        if (scan_poll(a)) {
            a->focus_file = NULL;
            app_rebuild_library(a);
            static bool restored;
            if (!restored) { restored = true; queue_backlog_restore(a); }
            tagcache_start(a);
            app_history_changed();
        }
        music_pump(a);
        youtube_pump(a);
        perf_step(a);
        frame(a);
        perf_after_frame();
    }

    youtube_shutdown();
    music_shutdown(a);
    tagcache_shutdown();
    thumbs_shutdown();
    app_nsfw_cleanup(a);                 /* NSFW thumbnails and screenshots do not outlive the session (setting) */
    app_save_settings(a);
    if (a->scan_thread) SDL_WaitThread(a->scan_thread, NULL);
    library_clear(&a->vlib);
    library_clear(&a->nvlib);
    app_free_library(a);
    app_nsfw_shutdown(a);
    history_close(a->hist);
    art_clear();
    ui_shutdown(&a->ui);
    mpv_dyn_unload(&a->mpv);
    SDL_DestroyRenderer(a->ren);
    SDL_DestroyWindow(a->win);
    SDL_DestroyMutex(a->dlg_mutex);
    SDL_Quit();
    return 0;
}
