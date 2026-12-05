/* app.h: THC's application state, shared by the screens. */
#ifndef THC_APP_H
#define THC_APP_H

#include <SDL3/SDL.h>

#include "fstree.h"
#include "history.h"
#include "library.h"
#include "mpv_dyn.h"
#include "nsfw.h"
#include "settings.h"
#include "tags.h"
#include "ui.h"
#include "video.h"

typedef enum Screen {
    SCREEN_SETUP = 0,
    SCREEN_VIDEO,
    SCREEN_MUSIC,
    SCREEN_BOOKS,
    SCREEN_SHOTS,
    SCREEN_NSFW,
    SCREEN_SETTINGS,
    SCREEN_YOUTUBE            /* 0.4.0: after SCREEN_SETTINGS so saved screen numbers keep their meaning */
} Screen;

/* Library roots, as scanned from disk. */
/* ROOT_NSFW (#34) is the chosen NSFW folder. It is last, so the bits of `nsfw_roots` keep their meaning. */
enum { ROOT_VIDEO = 0, ROOT_MUSIC, ROOT_BOOKS, ROOT_SECTION0, ROOT_NSFW = ROOT_SECTION0 + SECTION_COUNT, ROOT_COUNT };

typedef struct Library {
    FsNode *root[ROOT_COUNT];      /* NULL if the folder is not set */
    char path[ROOT_COUNT][THC_PATH_MAX];
} Library;

/* Navigation inside a portal: a stack of folder paths (relative). */
#define NAV_DEPTH 16
typedef struct PortalNav {
    int depth;
    int kind[NAV_DEPTH];           /* portal-specific page kind */
    int arg[NAV_DEPTH];            /* e.g. section index, season tab */
    int root[NAV_DEPTH];
    char rel[NAV_DEPTH][THC_PATH_MAX];
    Uint32 focus[NAV_DEPTH];       /* focus to restore when going back */
} PortalNav;

typedef struct App {
    SDL_Window *win;
    SDL_Renderer *ren;
    Ui ui;
    bool running;

    Settings set;
    char data_dir[THC_PATH_MAX];
    char mpv_dir[THC_PATH_MAX];
    char settings_path[THC_PATH_MAX];
    bool dark;                     /* resolved light/dark */

    History *hist;
    MpvApi mpv;
    bool have_mpv;                 /* libmpv is loaded (see app_mpv_ready: it loads on first need, not at start-up) */
    bool mpv_tried;                /* a load was attempted */
    Uint32 mpv_event;

    /* video playback */
    VideoSession video;
    char play_key[THC_PATH_MAX];   /* history key of the playing file */
    int play_root;
    Sint64 play_size;
    char play_title[256];

    /* library */
    Library lib;                   /* what the normal portals see: NSFW items are filtered out */
    Library full;                  /* the whole scan, as it is on disk */
    Library nlib;                  /* only the NSFW items (empty while the portal is off) */
    bool lib_filtered;             /* lib and nlib are filtered copies (else lib shares full's trees) */
    VideoLibrary nvlib;            /* shows and movies parsed from nlib */
    NsfwIndex *nsfw;               /* the tags */
    bool nsfw_view;                /* lib, vlib, the navigation stacks and lib_version are swapped with the NSFW ones */
    double last_input;             /* when the user last did anything (for the NSFW auto-relock) */
    bool nsfw_unlocked;            /* the NSFW portal is open (no PIN, or the PIN was entered) */
    int nsfw_sub;                  /* 0 video, 1 music, 2 audiobooks, 3 screenshots, 4 folders (#34) */
    char nfold_rel[THC_PATH_MAX];  /* the Folders view: the open group, relative to the NSFW folder ("" = the top) */
    bool nfold_unsorted;           /* ...showing the loose files of that folder instead of its groups */
    Uint64 nlib_version;
    bool nsfw_refresh;             /* a tag changed: refilter before the next frame */
    struct { bool active; int root, scope, prev; char rel[THC_PATH_MAX]; int64_t size; double until; } undo;
    SDL_Thread *scan_thread;
    SDL_AtomicInt scan_done;
    Library *scan_result;
    bool scanning;
    Uint64 lib_version;            /* bumps on every new scan */
    VideoLibrary vlib;             /* shows and movies parsed from the scan */

    /* the media item under focus or the mouse (for the "toggle watched" key) */
    const FsNode *focus_file;
    int focus_root;

    /* screens */
    Screen screen;
    Screen last_portal;
    PortalNav vnav, mnav, bnav;
    PortalNav nvnav, nmnav, nbnav;     /* the NSFW portal's own navigation */
    int setup_step;

    /* folder picker results (dialogs call back on another thread) */
    SDL_Mutex *dlg_mutex;
    char dlg_path[THC_PATH_MAX];
    char restore_folder[THC_PATH_MAX];   /* the backup the user chose to restore */
    bool bk_history, bk_screens;         /* what to include in a backup / restore */
    int dlg_target;                /* which setting to fill */
    bool dlg_ready;

    bool queue_open;               /* the queue panel is showing */

    /* a modal confirmation window (clear history, clear queue) */
    struct { bool open, fresh; int action, arg; char title[96], body[640], yes[48], no[48]; } confirm;

    /* small notification at the bottom */
    char toast[256];
    double toast_until;
} App;

/* main.c */
void app_toast(App *a, const char *fmt, ...);
void app_export_history(App *a, bool json);
enum { CONFIRM_CLEAR_HISTORY = 1, CONFIRM_CLEAR_QUEUE, CONFIRM_RESTORE, CONFIRM_DELETE_SHOT, CONFIRM_OPEN_NSFW, CONFIRM_YOUTUBE };
/* The YouTube prompt (0.4.0): asks whether the YouTube portal may use the network. Nothing is contacted before a yes. */
/* libmpv is loaded the first time something needs it (a video, a book, thumbnails, YouTube, the Settings status), not at
 * start-up: loading it pulls in FFmpeg and friends, about 35 MB that a music-only session never uses (#29). Returns
 * whether it is available. */
bool app_mpv_ready(App *a);
void app_youtube_ask(App *a);
void portal_youtube(App *a, SDL_FRect area);
void app_youtube_play(App *a, const char *url, const char *title);   /* a canonical YouTube address; never queued, never recorded */
bool youtube_busy(void);
void youtube_pump(App *a);
void youtube_shutdown(void);
bool screenshots_back(void);
bool nsfw_folders_back(App *a);          /* one level up in the Folders view; false at the top */
bool screenshots_back_nsfw(void);
void screenshots_confirmed_delete(App *a);
enum { DLG_BACKUP = 100, DLG_RESTORE, DLG_NSFW_EXPORT, DLG_NSFW_IMPORT };   /* folder dialogs that are not a library folder */
void app_pick_backup_folder(App *a, bool restore);
void app_confirm(App *a, int action, int arg, const char *title, const char *body, const char *yes);
void app_save_settings(App *a);
void app_apply_appearance(App *a);
void app_play_video(App *a, int root, const FsNode *file);
void app_rescan(App *a);
void app_go(App *a, Screen s);
void app_pick_folder(App *a, int target, const char *current);
char *app_full_path(const App *a, int root, const FsNode *n, char *buf, size_t cap);
/* Look up history for a file node. */
bool app_history(App *a, const FsNode *file, HistoryEntry *e);

void app_history_changed(void);
Uint64 app_history_version(void);   /* bumps whenever history changes (for caches) */

/* player.c: the player: both queues, the backends, the bottom bar */
#include "queue.h"
Queue *player_queue(int id);
int player_active_queue(void);
void player_play_index(App *a, int qid, int idx);
void player_play_items(App *a, int qid, const QueueItemBuf *items, int n, int start_index);
void player_play_now(App *a, const QueueItemBuf *it);
void player_next(App *a);
void player_prev(App *a);
void player_toggle_pause(App *a);
void player_stop(App *a);
void player_seek_relative(App *a, double seconds);
void player_set_volume(App *a, int percent);
void player_close_video(App *a);
void player_clear_queue(App *a, int qid);
bool player_has_item(const App *a);
bool player_current_is_nsfw(App *a);
bool player_item_masked(App *a, const QueueItem *it);
const QueueItem *player_display_item(App *a, const QueueItem *it, QueueItem *scratch);
void player_purge_nsfw(App *a, bool stop);
bool player_is_paused(const App *a);
double player_position(const App *a);
double player_duration(const App *a);
const QueueItem *player_current(void);
void qitem_from_node(App *a, QueueItemBuf *it, int root, const FsNode *f, const char *sub, const char *art);
int player_items_for(App *a, int root, const FsNode *dir, QueueItemBuf *out, int max);
int music_tracks(const App *a, int root, const FsNode *dir, const FsNode **out, int max);
void music_init(App *a);
void music_shutdown(App *a);
void music_pump(App *a);
bool music_busy(App *a);
float music_bar_height(App *a);
void music_bar(App *a);
bool music_hotkey(App *a, Action act);
bool music_media_key(App *a, SDL_Keycode k);
void player_cycle_ontop(App *a);
void music_play_folder(App *a, int root, const FsNode *dir, int track_index);
bool music_is_current(App *a, const FsNode *track);
/* Playable files of a folder in play order: by disc and track number from their tags when
 * every file has one, else by file name. Returns the count. */
int music_tracks(const App *a, int root, const FsNode *dir, const FsNode **out, int max);

/* Where to open a context menu for an item: the mouse, or the item's middle when using the keyboard. */
static inline void ctx_pos(const Ui *ui, SDL_FRect r, float *x, float *y)
{
    if (ui->keyboard_mode) { *x = r.x + r.w / 2; *y = r.y + r.h / 2; }
    else { *x = ui->mx; *y = ui->my; }
}

/* portal_music.c: search */
void music_search_focus(App *a);
void music_search_clear(void);

/* screen_queue.c: the queue panel, the right-click menu, adding, export/import, backlog */
float queue_panel_width(App *a);
void queue_panel(App *a, SDL_FRect rect);
void queue_menu_draw(App *a);
bool queue_menu_open(void);
void queue_menu_close(void);
void queue_menu_item(App *a, float x, float y, int root, const FsNode *f);
void queue_menu_dir(App *a, float x, float y, int root, const FsNode *dir);
void queue_menu_show(App *a, float x, float y, const char *show_key, int season);
bool queue_hotkey(App *a, Action act);
void queue_add_dir(App *a, int root, const FsNode *dir, bool next);
void queue_add_show(App *a, const char *show_key, int season, bool unwatched_only);
void queue_add_file(App *a, int root, const FsNode *f, bool next);
void queue_poll(App *a);
void queue_backlog_save(App *a);
void queue_backlog_restore(App *a);
void portal_video_open_show(App *a, const char *show_key);

/* screen_settings.c */
bool settings_capture_key(App *a, const SDL_KeyboardEvent *k);

/* scan.c */
void scan_start(App *a);
bool scan_poll(App *a);  /* true when a new library was installed */
void library_free(Library *lib);

/* tagcache.c: audio tags (title, artist, album, track, embedded art) read in the
 * background after each scan. tag_get returns NULL until a file has been read,
 * or if it has no tags. */
void tagcache_start(App *a);
void tagcache_shutdown(void);
const TagInfo *tag_get(const App *a, int root, const FsNode *file);
int tagcache_total(void);
int tagcache_done(void);   /* files read so far (the search index rebuilds as this grows) */
/* "tag:<path>" key for art_get, if the file has an embedded cover. */
bool tag_art_key(const App *a, int root, const FsNode *file, char *buf, size_t cap);

/* thumbs.c: video thumbnails. thumb_get fills `out` with an image path (a picture next to the
 * video, or a frame generated in the background into THC's cache) and returns true; false means
 * none yet, so draw the placeholder. Generation needs libmpv and can be turned off in settings. */
bool thumb_get(App *a, int root, const FsNode *file, char *out, size_t cap);
bool thumb_generate(const MpvApi *api, const char *video, const char *out);
void thumbs_clear(App *a);
void thumbs_shutdown(void);

/* art.c */
SDL_Texture *art_get(App *a, const char *path);
void art_frame(App *a);
void art_clear(void);

/* chrome.c */
#define TOPBAR_DP 72
void chrome_background(App *a);
void chrome_topbar(App *a);
void chrome_toast(App *a);
/* A poster/cover card. Draws art or a generated gradient. */
void draw_cover(App *a, SDL_FRect r, const char *title, const char *art_path, float radius, UiIcon icon);
/* Art or a generated gradient, without text. */
void draw_art(App *a, SDL_FRect r, const char *seed, const char *art_path, float radius);
/* Section title with an optional "N items" note. */
void draw_heading(App *a, float x, float y, const char *title, const char *note);
/* Empty-state panel. */
void draw_empty(App *a, SDL_FRect r, UiIcon icon, const char *title, const char *body,
                const char *button, bool *pressed);
void fmt_time(double secs, char *buf, size_t cap);

/* screens */
void screen_setup(App *a);
void portal_video(App *a, SDL_FRect area);
void portal_music(App *a, SDL_FRect area);
void portal_screenshots(App *a, SDL_FRect area);
void portal_screenshots_nsfw(App *a, SDL_FRect area);
int screenshots_nsfw_count(App *a);
void portal_books(App *a, SDL_FRect area);
void screen_settings(App *a, SDL_FRect area);

/* portal navigation helpers */
void nav_reset(PortalNav *n);
void nav_push(App *a, PortalNav *n, int root, const char *rel);
void nav_push_kind(App *a, PortalNav *n, int kind, int arg, int root, const char *rel);
void app_rebuild_library(App *a);
/* perf.c: the THC_PERF timing run (docs/performance.md) */
bool perf_enabled(void);
void perf_init(void);
void perf_step(App *a);
void perf_after_frame(void);
/* nsfw_app.c */
void app_nsfw_init(App *a);
void app_nsfw_sync(App *a);               /* settings -> index config */
void app_nsfw_apply(App *a);              /* refilter lib and nlib from full */
void app_library_changed(App *a);         /* after a scan or a tag change: rebuild everything that reads the library */
void app_free_library(App *a);
/* #28: inside the NSFW portal only: put the reason an item is NSFW in front of `meta` ("Marked \xC2\xB7 2 seasons") and show it
 * as a tooltip while `hover`. Does nothing anywhere else. `meta` may be NULL. */
void app_nsfw_why(App *a, int root, const FsNode *n, bool hover, SDL_FRect anchor, char *meta, size_t cap);
bool app_nsfw_hidden(App *a, int root, const FsNode *n);   /* the shared check, on a node of a->full */
void app_nsfw_shutdown(App *a);
void app_nsfw_cleanup(App *a);
bool app_history_ok(App *a, int kind, int root, const char *rel, int64_t size);   /* may this item be recorded? */
int app_root_of(const App *a, const FsNode *n);
bool app_history_ok_node(App *a, int kind, const FsNode *n);
bool app_nsfw_tab_visible(const App *a);
void app_nsfw_view_enter(App *a);         /* swap in the NSFW trees and navigation: the portal screens then show NSFW items */
void app_nsfw_view_leave(App *a);
void app_nsfw_mark(App *a, int root, int scope, const char *rel, int64_t size, bool nsfw);
void app_nsfw_unmark(App *a, int root, int scope, const char *rel, int64_t size);   /* drop the item's own mark */
void app_nsfw_undo(App *a);
void app_nsfw_set_tab_hidden(App *a, bool hidden);
bool app_nsfw_hotkey(App *a, Action act);
void app_nsfw_frame(App *a);              /* once per frame, before drawing: refilter if a tag changed */
void app_nsfw_lock(App *a);
void app_nsfw_export_tags(App *a);
void app_nsfw_import_tags(App *a);
void app_nsfw_panic(App *a);
void portal_nsfw(App *a, SDL_FRect area);
void chrome_nsfw_tab_menu(App *a, float x, float y);   /* right-click menu on the NSFW tab */
bool nav_pop(App *a, PortalNav *n);
FsNode *nav_node(App *a, const PortalNav *n);

#endif
