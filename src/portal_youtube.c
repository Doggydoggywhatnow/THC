/* portal_youtube.c: the YouTube portal (0.4.0, docs/0.4.0.md). Search and pasted links only, no feed, comments,
 * pictures or history. Nothing here touches the network until the user said yes (youtube_allowed); the network use
 * itself is MPV's own yt-dlp support (ytsearch.c, and the video window). */
#include "app.h"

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
    ui_text_center(ui, FONT_REGULAR, TS_BODY, area, ui->th.text_dim, "YouTube is allowed.", true);
}
