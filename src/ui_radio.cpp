/*
 * RadioPS5 - radio station browser (generic + MSN/Yahoo messenger layouts)
 * and the FM tuner.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstdio>
#include <cstring>

#include "mathx.hpp"
#include "ui.hpp"
#include "ui_ids.hpp"

namespace rps
{
namespace
{
const char *kCats[7] = {"Favorites", "Top stations", "Most voted", "Genres", "Local", "Search results",
                        "Recently played"};
const int kCatGlyph[7] = {G_STAR, G_RADIO, G_HEART, G_MUSIC, G_GLOBE, G_SEARCH, G_NOTE};
const char *kGenres[] = {"pop",   "rock",     "jazz",   "classical", "dance",  "electronic", "hiphop",
                         "country", "metal",  "80s",    "90s",       "chillout", "news",     "talk",
                         "oldies", "reggae",  "latin",  "ambient",   "blues",  "soul",       "lounge",
                         "indie",  "christmas", "lofi", "anime",     "kpop"};
constexpr int kGenreCount = static_cast<int>(sizeof(kGenres) / sizeof(kGenres[0]));
constexpr int kRowH = 40;

const char *host_of(const char *url, char *out, int cap) noexcept
{
    const char *p = std::strstr(url, "://");
    p = p ? p + 3 : url;
    int n = 0;
    while (*p && *p != '/' && *p != ':' && n < cap - 1)
        out[n++] = *p++;
    out[n] = '\0';
    return out;
}
} // namespace

// ------------------------------------------------------------------ logic

Vec<Station> &App::visible_stations() noexcept
{
    if (radio_cat_ == 0)
        return favorites_;
    if (radio_cat_ == 6)
        return recent_;
    return listing_;
}

void App::radio_category(int cat) noexcept
{
    radio_cat_ = cat;
    station_list_.sel = 0;
    station_list_.scroll = 0;
    switch (cat)
    {
    case 1:
        browser_.request(Browse::Top, "", cfg_.mp3_only);
        break;
    case 2:
        browser_.request(Browse::Voted, "", cfg_.mp3_only);
        break;
    case 3:
        browser_.request(Browse::Genre, kGenres[genre_sel_ % kGenreCount], cfg_.mp3_only);
        break;
    case 4:
        browser_.request(Browse::Country, cfg_.country, cfg_.mp3_only);
        break;
    case 5:
        if (radio_query_[0])
            browser_.request(Browse::Search, radio_query_, cfg_.mp3_only);
        break;
    default:
        break;
    }
}

bool App::is_favorite(const char *url) const noexcept
{
    for (std::size_t i = 0; i < favorites_.size(); ++i)
        if (std::strcmp(favorites_[i].url, url) == 0)
            return true;
    return false;
}

void App::toggle_favorite(const Station &s) noexcept
{
    for (std::size_t i = 0; i < favorites_.size(); ++i)
        if (std::strcmp(favorites_[i].url, s.url) == 0)
        {
            favorites_.remove_at(i);
            stations_save("favorites.tsv", favorites_);
            std::snprintf(osd_text_, sizeof(osd_text_), "Removed from favorites");
            osd_until_ = ticks_ + 1500;
            dial_.clear();
            return;
        }
    favorites_.push_back(s);
    stations_save("favorites.tsv", favorites_);
    std::snprintf(osd_text_, sizeof(osd_text_), "Added to favorites");
    osd_until_ = ticks_ + 1500;
    dial_.clear();
}

void App::play_station(const Station &s) noexcept
{
    current_ = s;
    has_current_ = true;
    playing_local_ = -1;
    track_log_.clear();
    last_title_[0] = '\0';
    if ((cfg_.bg_always || bg_on()) && page_ != PG_FM)
    {
        bg_.set_notify(cfg_.bg_notify);
        bg_.set_volume(player_.volume());
        bg_.play_url(s.url, s.name);
        player_.stop();
    }
    else
    {
        if (bg_on())
            bg_.stop(); // never two streams at once
        player_.play_stream(s.url, s.name);
    }
    browser_.count_click(s.uuid);
    // Recently played: move to front, cap 30.
    for (std::size_t i = 0; i < recent_.size(); ++i)
        if (std::strcmp(recent_[i].url, s.url) == 0)
        {
            recent_.remove_at(i);
            break;
        }
    Vec<Station> tmp;
    tmp.push_back(s);
    for (std::size_t i = 0; i < recent_.size() && tmp.size() < 30; ++i)
        tmp.push_back(recent_[i]);
    recent_.clear();
    for (std::size_t i = 0; i < tmp.size(); ++i)
        recent_.push_back(tmp[i]);
    stations_save("recent.tsv", recent_);
}

void App::step_station(int delta) noexcept
{
    Vec<Station> &v = visible_stations();
    if (!v.size())
        return;
    int idx = -1;
    if (has_current_)
        for (std::size_t i = 0; i < v.size(); ++i)
            if (std::strcmp(v[i].url, current_.url) == 0)
                idx = static_cast<int>(i);
    idx = idx < 0 ? 0 : (idx + delta + static_cast<int>(v.size())) % static_cast<int>(v.size());
    station_list_.sel = idx;
    play_station(v[idx]);
}

// ------------------------------------------------------------------ generic layout

void App::draw_radio(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    bool zune = th_->chrome == CH_ZUNE;
    int pad = 14;
    // Sidebar.
    Rect side{c.x + pad, c.y + pad, 300, c.h - 2 * pad};
    panel(d, side, th_->chrome == CH_ITUNES ? "LIBRARY" : "Browse");
    Rect cats{side.x + 6, side.y + 40, side.w - 12, 7 * 42};
    add_item(ID_R_CAT, cats, FK_LIST);
    bool cf = focused(ID_R_CAT);
    cat_list_.sel = clampi(cat_list_.sel, 0, 6);
    for (int i = 0; i < 7; ++i)
    {
        Rect row{cats.x, cats.y + i * 42, cats.w, 40};
        bool active = i == radio_cat_;
        bool hl = cf && i == cat_list_.sel;
        if (active || hl)
            d.round_vgrad(row, 5, lighten(p.sel, 40), p.sel, hl ? 255 : 150);
        if (hl)
            focus_ring(d, row, 5);
        std::uint32_t tc = (active || hl) && !th_->dark ? p.sel_text : (active || hl ? p.sel_text : p.text);
        glyph(d, row.x + 22, row.y + 20, 20, kCatGlyph[i], (active || hl) ? tc : p.accent);
        d.text(row.x + 44, row.y + 10, kCats[i], tc, active ? F_BOLD : F_BODY);
        if (i == 0)
        {
            char n[8];
            std::snprintf(n, sizeof(n), "%u", static_cast<unsigned>(favorites_.size()));
            d.text(row.x + row.w - 12 - Draw::text_width(n, F_SMALL), row.y + 12, n, p.text_dim, F_SMALL);
        }
        if (i == 4)
            d.text(row.x + row.w - 12 - Draw::text_width(cfg_.country, F_SMALL), row.y + 12, cfg_.country, p.text_dim, F_SMALL);
    }
    // Genre list.
    Rect gl{side.x + 6, cats.y + cats.h + 44, side.w - 12, side.y + side.h - (cats.y + cats.h + 44) - 8};
    d.text(gl.x + 8, gl.y - 30, "Genres", p.text_head, F_BOLD);
    d.hline(gl.x, gl.y - 4, gl.w, p.panel_line);
    add_item(ID_R_GENRES, gl, FK_LIST);
    bool gf = focused(ID_R_GENRES);
    int gvis = gl.h / 34;
    ListState gs;
    gs.sel = genre_sel_;
    gs.scroll = 0;
    gs.clamp(kGenreCount, gvis);
    for (int i = 0; i < gvis && gs.scroll + i < kGenreCount; ++i)
    {
        int gi = gs.scroll + i;
        Rect row{gl.x, gl.y + i * 34, gl.w - 10, 32};
        bool active = radio_cat_ == 3 && gi == genre_sel_;
        if (active || (gf && gi == genre_sel_))
            d.round_vgrad(row, 4, lighten(p.sel, 40), p.sel, gf ? 255 : 140);
        d.text(row.x + 14, row.y + 6, kGenres[gi], active || (gf && gi == genre_sel_) ? p.sel_text : p.text, F_BODY);
    }
    if (gf)
        focus_ring(d, gl, 4);
    scrollbar(d, Rect{gl.x + gl.w - 8, gl.y, 8, gl.h}, kGenreCount, gvis, gs.scroll);

    // Right column: now playing + controls.
    int rw = 470;
    Rect right{c.x + c.w - pad - rw, c.y + pad, rw, c.h - 2 * pad};
    Rect np{right.x, right.y, right.w, 360};
    now_playing_box(d, np, false);
    int by = np.y + np.h + 16;
    int bx = right.x + (right.w - (5 * 74 - 10)) / 2;
    PlayState ps = np_state();
    icon_button(d, ID_R_PREV, Rect{bx, by, 64, 64}, G_PREV);
    icon_button(d, ID_R_PLAY, Rect{bx + 74, by, 64, 64},
                ps == PlayState::Playing || ps == PlayState::Buffering ? G_PAUSE : G_PLAY, true);
    icon_button(d, ID_R_STOP, Rect{bx + 148, by, 64, 64}, G_STOP);
    icon_button(d, ID_R_NEXT, Rect{bx + 222, by, 64, 64}, G_NEXT);
    icon_button(d, ID_R_FAV, Rect{bx + 296, by, 64, 64},
                has_current_ && is_favorite(current_.url) ? G_STAR : G_STAR_EMPTY);
    int vy = by + 84;
    icon_button(d, ID_R_VOLDN, Rect{right.x, vy, 52, 52}, G_VOL);
    progress(d, Rect{right.x + 64, vy + 18, right.w - 128, 16}, player_.muted() ? 0 : player_.volume(), p.accent);
    button(d, ID_R_VOLUP, Rect{right.x + right.w - 52, vy, 52, 52}, "+");
    char vol[32];
    std::snprintf(vol, sizeof(vol), "Volume %d%%  (L2/R2)", player_.volume());
    d.text(right.x + 64, vy + 38, vol, p.text_dim, F_SMALL);
    // Hand off to the background player so music continues in games.
    char bgl[64];
    std::snprintf(bgl, sizeof(bgl), "%s", bg_on() ? "Background player: on" : bg_.launching() ? "Starting background player..." : "Keep playing in games");
    button(d, ID_R_BG, Rect{right.x, vy + 66, right.w, 48}, bgl, bg_on());
    // Station details.
    Rect info{right.x, vy + 126, right.w, right.y + right.h - (vy + 126)};
    panel(d, info, "Station info");
    if (has_current_)
    {
        char host[128], line[256];
        int y = info.y + 44;
        std::snprintf(line, sizeof(line), "Country: %s", current_.country[0] ? current_.country : "-");
        d.text_fit(info.x + 14, y, line, info.w - 28, p.text, F_BODY);
        std::snprintf(line, sizeof(line), "Tags: %s", current_.tags[0] ? current_.tags : "-");
        d.text_fit(info.x + 14, y + 28, line, info.w - 28, p.text, F_BODY);
        std::snprintf(line, sizeof(line), "Server: %s", host_of(current_.url, host, sizeof(host)));
        d.text_fit(info.x + 14, y + 56, line, info.w - 28, p.text_dim, F_SMALL);
    }
    else
        d.text_fit(info.x + 14, info.y + 44, "Cross on a station to tune in. Square adds it to favorites.",
                   info.w - 28, p.text_dim, F_SMALL);

    // Centre: search + table.
    Rect mid{side.x + side.w + pad, c.y + pad, right.x - pad - (side.x + side.w + pad), c.h - 2 * pad};
    field(d, ID_R_SEARCH, Rect{mid.x, mid.y, mid.w - 140, 44}, radio_query_, "Search 50,000+ stations (Triangle)");
    button(d, ID_R_SEARCHBTN, Rect{mid.x + mid.w - 130, mid.y, 130, 44}, "Search", true);
    Rect table{mid.x, mid.y + 56, mid.w, mid.h - 56 - 30};
    int rad = zune || th_->chrome == CH_WINAMP ? 0 : 6;
    d.round_fill(table, rad, p.list);
    d.round_frame(table, rad, p.panel_line);
    const char *cols[5] = {"", "Station", "Country", "Genre / tags", "kbps"};
    int w0 = 44, w4 = 70, w2 = 150;
    int w1 = (table.w - w0 - w2 - w4) * 55 / 100;
    int w3 = table.w - w0 - w1 - w2 - w4;
    int widths[5] = {w0, w1, w2, w3, w4};
    header_row(d, Rect{table.x + 1, table.y + 1, table.w - 2, 34}, cols, widths, 5);
    Rect rows{table.x + 1, table.y + 36, table.w - 12, table.h - 38};
    add_item(ID_R_LIST, rows, FK_LIST);
    bool lf = focused(ID_R_LIST);
    Vec<Station> &v = visible_stations();
    int visible = rows.h / kRowH;
    station_list_.clamp(static_cast<int>(v.size()), visible);
    for (int i = 0; i < visible && station_list_.scroll + i < static_cast<int>(v.size()); ++i)
    {
        int idx = station_list_.scroll + i;
        const Station &s = v[idx];
        Rect row{rows.x, rows.y + i * kRowH, rows.w, kRowH};
        bool sel = idx == station_list_.sel;
        bool playing = has_current_ && std::strcmp(s.url, current_.url) == 0;
        std::uint32_t bg = (idx & 1) ? p.list_alt : p.list;
        if (sel)
            bg = lf ? p.sel : mix(p.list, p.sel, 110);
        d.fill(row, bg);
        std::uint32_t tc = sel && lf ? p.sel_text : p.text;
        std::uint32_t dc = sel && lf ? mix(p.sel_text, p.sel, 80) : p.text_dim;
        int x = row.x;
        if (playing)
            glyph(d, x + 22, row.y + 20, 18, np_state() == PlayState::Playing ? G_NOTE : G_PAUSE, sel && lf ? tc : p.accent);
        else if (is_favorite(s.url))
            glyph(d, x + 22, row.y + 20, 18, G_STAR, hex(0xf2b01e));
        x += w0;
        d.text_fit(x + 10, row.y + 9, s.name, w1 - 16, tc, playing ? F_BOLD : F_BODY);
        x += w1;
        d.text_fit(x + 10, row.y + 11, s.country[0] ? s.country : s.cc, w2 - 16, dc, F_SMALL);
        x += w2;
        d.text_fit(x + 10, row.y + 11, s.tags, w3 - 16, dc, F_SMALL);
        x += w3;
        if (s.bitrate)
        {
            char br[12];
            std::snprintf(br, sizeof(br), "%d", s.bitrate);
            d.text(x + 10, row.y + 11, br, dc, F_SMALL);
        }
    }
    if (!v.size())
    {
        const char *msg = radio_cat_ == 0 ? "No favorites yet - press Square on any station to add it."
                          : radio_cat_ == 6 ? "Stations you play will show up here."
                          : browser_.state() == FetchState::Loading ? "Loading stations from radio-browser.info..."
                          : browser_.state() == FetchState::Failed ? browser_.status() : "No stations found.";
        d.text_center(Rect{rows.x, rows.y, rows.w, 120}, msg, p.text_dim, F_BODY);
    }
    if (lf)
        focus_ring(d, table, rad);
    scrollbar(d, Rect{table.x + table.w - 11, table.y + 36, 10, table.h - 38}, static_cast<int>(v.size()), visible,
              station_list_.scroll);
    char status[200];
    std::snprintf(status, sizeof(status), "%s  -  %s%s", kCats[radio_cat_], browser_.status(),
                  cfg_.mp3_only ? "  -  MP3 streams" : "");
    d.text_fit(mid.x + 4, mid.y + mid.h - 24, status, mid.w - 8, p.text_dim, F_SMALL);
    d.text(mid.x + mid.w - Draw::text_width("Square: favorite   Triangle: search", F_SMALL), mid.y + mid.h - 24,
           "Square: favorite   Triangle: search", p.text_dim, F_SMALL);
}

// ------------------------------------------------------------------ messenger layout

void App::draw_radio_messenger(Draw &d, const Rect &c, bool yahoo) noexcept
{
    const Palette &p = pal_;
    char st[160], title[256], err[160];
    np_info(st, sizeof(st), title, sizeof(title), err, sizeof(err));
    PlayState ps = np_state();

    // ---- contact list column ----
    Rect left{c.x + 10, c.y + 10, 600, c.h - 20};
    if (yahoo)
    {
        d.round_vgrad(left, 6, lighten(p.title_top, 210), p.panel);
        d.round_frame(left, 6, p.panel_line);
    }
    else
    {
        d.round_fill(left, 6, p.body);
        d.round_frame(left, 6, p.panel_line);
    }
    Rect pic{left.x + 14, left.y + 14, 96, 96};
    d.round_fill(Rect{pic.x - 4, pic.y - 4, pic.w + 8, pic.h + 8}, 10,
                 ps == PlayState::Playing ? p.accent2 : (ps == PlayState::Error ? hex(0xd04040) : hex(0xb0b8c4)));
    avatar(d, pic, has_current_ ? current_.name : (slsk_.username()[0] ? slsk_.username() : "RadioPS5"), 8);
    const char *display = slsk_.username()[0] ? slsk_.username() : "RadioPS5 Listener";
    int nx = d.text(pic.x + pic.w + 18, pic.y + 4, display, p.text, F_TITLE);
    const char *status = ps == PlayState::Playing ? "(Listening)" : ps == PlayState::Buffering || ps == PlayState::Connecting ? "(Tuning in)" : "(Online)";
    d.text(nx + 8, pic.y + 12, status, p.text_dim, F_SMALL);
    char pm[300];
    std::snprintf(pm, sizeof(pm), "%s", title[0] ? title : (st[0] ? st : "<Share a quick message>"));
    d.text_fit(pic.x + pic.w + 18, pic.y + 44, pm, left.w - pic.w - 50, p.text_dim, F_BODY);
    d.text_fit(pic.x + pic.w + 18, pic.y + 72, st[0] ? st : "Not tuned in", left.w - pic.w - 50, p.accent, F_SMALL);

    // Find-a-station box.
    field(d, ID_R_SEARCH, Rect{left.x + 14, pic.y + pic.h + 18, left.w - 28, 40}, radio_query_,
          "Find a station... (Triangle)");
    // Category tabs.
    int ty = pic.y + pic.h + 70;
    const int tabs[6] = {0, 1, 2, 4, 6, 3};
    const char *tab_names[6] = {"Favorites", "Top", "Voted", "Local", "Recent", "Genre"};
    int tw = (left.w - 28 - 5 * 6) / 6;
    for (int i = 0; i < 6; ++i)
    {
        Rect t{left.x + 14 + i * (tw + 6), ty, tw, 34};
        bool active = radio_cat_ == tabs[i];
        bool f = focused(ID_R_CATBTN + tabs[i]);
        add_item(ID_R_CATBTN + tabs[i], t, FK_BUTTON);
        d.round_vgrad(t, 5, active ? lighten(p.accent, 60) : lighten(p.button, 30), active ? p.accent : p.button);
        d.round_frame(t, 5, active ? darken(p.accent, 60) : p.field_border);
        d.text_center(t, tab_names[i], active ? rgb(255, 255, 255) : p.button_text, F_SMALL);
        if (f)
            focus_ring(d, t, 5);
    }
    // Contacts.
    Rect list{left.x + 8, ty + 46, left.w - 16, left.y + left.h - (ty + 46) - 8};
    add_item(ID_R_LIST, list, FK_LIST);
    bool lf = focused(ID_R_LIST);
    Vec<Station> &v = visible_stations();
    char group[96];
    std::snprintf(group, sizeof(group), "%s (%u)", kCats[radio_cat_], static_cast<unsigned>(v.size()));
    glyph(d, list.x + 14, list.y + 15, 10, G_DOWN, p.text_head);
    d.text(list.x + 28, list.y + 4, group, p.text_head, F_BOLD);
    int rh = 52;
    int visible = (list.h - 34) / rh;
    station_list_.clamp(static_cast<int>(v.size()), visible);
    for (int i = 0; i < visible && station_list_.scroll + i < static_cast<int>(v.size()); ++i)
    {
        int idx = station_list_.scroll + i;
        const Station &s = v[idx];
        Rect row{list.x, list.y + 32 + i * rh, list.w - 12, rh - 2};
        bool sel = idx == station_list_.sel;
        bool playing = has_current_ && std::strcmp(s.url, current_.url) == 0;
        if (sel)
        {
            d.round_vgrad(row, 4, lighten(p.sel, 50), p.sel, lf ? 255 : 130);
            d.round_frame(row, 4, lf ? p.accent : p.panel_line, lf ? 255 : 120);
        }
        // Status bubble (WLM) / smiley (Yahoo).
        std::uint32_t sc = playing ? (ps == PlayState::Error ? hex(0xd04040) : p.accent2) : (is_favorite(s.url) ? hex(0xf0b030) : hex(0xa9b2bd));
        if (yahoo)
        {
            d.disc(row.x + 22, row.y + rh / 2 - 1, 11, playing ? hex(0xffd21f) : hex(0xd8d0e0));
            d.disc(row.x + 18, row.y + rh / 2 - 4, 2, hex(0x5a3a00));
            d.disc(row.x + 26, row.y + rh / 2 - 4, 2, hex(0x5a3a00));
            d.line(static_cast<float>(row.x + 16), static_cast<float>(row.y + rh / 2 + 3), static_cast<float>(row.x + 28),
                   static_cast<float>(row.y + rh / 2 + 3), 1.6f, hex(0x5a3a00));
        }
        else
        {
            d.disc(row.x + 22, row.y + rh / 2 - 1, 10, darken(sc, 60));
            d.disc(row.x + 22, row.y + rh / 2 - 1, 8, sc);
            d.disc(row.x + 20, row.y + rh / 2 - 4, 4, rgb(255, 255, 255), 120);
        }
        std::uint32_t tc = sel && lf ? p.sel_text : p.text;
        int ex = d.text_fit(row.x + 44, row.y + 4, s.name, row.w - 60, tc, playing ? F_BOLD : F_BODY);
        (void)ex;
        char sub[200];
        std::snprintf(sub, sizeof(sub), "%s%s%s", s.tags[0] ? s.tags : "radio", s.country[0] ? " - " : "", s.country);
        d.text_fit(row.x + 44, row.y + 27, sub, row.w - 60, sel && lf ? mix(tc, p.sel, 80) : p.text_dim, F_SMALL);
    }
    if (!v.size())
        d.text_fit(list.x + 16, list.y + 44,
                   browser_.state() == FetchState::Loading ? "Signing in to the station directory..." : "No contacts here yet.",
                   list.w - 30, p.text_dim, F_BODY);
    scrollbar(d, Rect{list.x + list.w - 10, list.y + 32, 8, list.h - 34}, static_cast<int>(v.size()), visible,
              station_list_.scroll);

    // ---- conversation window ----
    Rect conv{left.x + left.w + 12, c.y + 10, c.x + c.w - 10 - (left.x + left.w + 12), c.h - 20};
    d.round_fill(conv, 6, p.body);
    d.round_frame(conv, 6, p.panel_line);
    Rect top{conv.x + 1, conv.y + 1, conv.w - 2, 74};
    d.round_vgrad(top, 6, yahoo ? lighten(p.title_top, 150) : lighten(p.title_top, 40), p.panel);
    d.text(top.x + 16, top.y + 10, "To:", p.text_dim, F_BODY);
    d.text_fit(top.x + 56, top.y + 8, st[0] ? st : "a station", top.w - 300, p.text, F_TITLE);
    char host[128];
    d.text_fit(top.x + 56, top.y + 42, has_current_ ? host_of(current_.url, host, sizeof(host)) : "Pick a contact to start listening",
               top.w - 300, p.text_dim, F_SMALL);
    // Display pictures column (right): station + live visualizer.
    int dpw = 220;
    Rect dp1{conv.x + conv.w - dpw - 14, conv.y + 92, dpw, dpw};
    d.round_fill(Rect{dp1.x - 3, dp1.y - 3, dp1.w + 6, dp1.h + 6}, 8, p.panel_line);
    avatar(d, dp1, st[0] ? st : "Radio", 8);
    Rect dp2{dp1.x, dp1.y + dpw + 24, dpw, dpw};
    d.round_fill(Rect{dp2.x - 3, dp2.y - 3, dp2.w + 6, dp2.h + 6}, 8, p.panel_line);
    d.round_fill(dp2, 8, yahoo ? hex(0x2a0f3a) : hex(0x0e1e33));
    mini_vis(d, dp2.inset(10), cfg_.vis_mode == VIS_SCOPE ? VIS_SCOPE : VIS_SPECTRUM);
    d.text_center(Rect{dp2.x, dp2.y + dp2.h + 6, dp2.w, 22}, "Live visualizer", p.text_dim, F_SMALL);

    // Message area.
    Rect msgs{conv.x + 14, conv.y + 92, dp1.x - 28 - conv.x, conv.h - 92 - 170};
    if (yahoo)
    {
        // IMVironment: pink backdrop with floating hearts.
        d.round_vgrad(msgs, 4, hex(0xfbd3d9), hex(0xf6b9c3));
        for (int i = 0; i < 9; ++i)
        {
            int hx = msgs.x + 40 + (i * 157) % (msgs.w - 80);
            int hy = msgs.y + msgs.h - static_cast<int>((ticks_ / 30 + i * 97) % static_cast<unsigned>(msgs.h));
            glyph(d, hx, hy, 18 + (i % 3) * 8, G_HEART, hex(0xf27e94));
        }
    }
    else
        d.fill(msgs, p.list);
    d.frame(msgs, p.panel_line);
    Rect old = d.clip();
    d.set_clip(Rect{msgs.x + 2, msgs.y + 2, msgs.w - 4, msgs.h - 4});
    int y = msgs.y + 10;
    d.text(msgs.x + 12, y, "Never give out your password or credit card number in an instant message conversation.",
           p.text_dim, F_SMALL);
    y += 26;
    d.hline(msgs.x + 12, y, 80, p.panel_line);
    y += 12;
    int lines = (msgs.y + msgs.h - y) / 50;
    int start = static_cast<int>(track_log_.size()) - lines;
    if (start < 0)
        start = 0;
    for (int i = start; i < static_cast<int>(track_log_.size()); ++i)
    {
        char says[200];
        std::snprintf(says, sizeof(says), "%s says (%s):", st[0] ? st : "Station", track_log_[i].time);
        d.text_fit(msgs.x + 12, y, says, msgs.w - 24, yahoo ? hex(0x7a1f8c) : p.text_dim, F_SMALL);
        d.text_fit(msgs.x + 28, y + 20, track_log_[i].text, msgs.w - 40, yahoo ? hex(0x2a0a30) : p.text, F_BOLD);
        y += 50;
    }
    if (track_log_.size() == 0)
    {
        const char *hint = ps == PlayState::Error ? err
                           : ps == PlayState::Playing ? "Now playing - song titles appear here as the station sends them."
                           : "Press Cross on a contact to tune in. Square adds a favorite.";
        d.text_fit(msgs.x + 12, y, hint, msgs.w - 24, ps == PlayState::Error ? hex(0xc03030) : p.text, F_BODY);
    }
    d.set_clip(old);

    // Toolbar (emoticons -> transport controls) + input row.
    int tby = msgs.y + msgs.h + 10;
    int bx = msgs.x;
    icon_button(d, ID_R_PREV, Rect{bx, tby, 44, 44}, G_PREV);
    icon_button(d, ID_R_PLAY, Rect{bx + 52, tby, 44, 44}, ps == PlayState::Playing || ps == PlayState::Buffering ? G_PAUSE : G_PLAY, true);
    icon_button(d, ID_R_STOP, Rect{bx + 104, tby, 44, 44}, G_STOP);
    icon_button(d, ID_R_NEXT, Rect{bx + 156, tby, 44, 44}, G_NEXT);
    icon_button(d, ID_R_FAV, Rect{bx + 208, tby, 44, 44}, has_current_ && is_favorite(current_.url) ? G_STAR : G_STAR_EMPTY);
    icon_button(d, ID_R_VOLDN, Rect{bx + 272, tby, 44, 44}, G_VOL);
    progress(d, Rect{bx + 324, tby + 15, 200, 14}, player_.muted() ? 0 : player_.volume(), p.accent);
    button(d, ID_R_VOLUP, Rect{bx + 532, tby, 44, 44}, "+");
    Rect input{msgs.x, tby + 56, msgs.w - 120, 90};
    d.round_fill(input, 4, p.field);
    d.round_frame(input, 4, p.field_border);
    d.text_fit(input.x + 12, input.y + 10, "Type a station name with Triangle, then Send to tune in the selected contact.",
               input.w - 24, p.text_dim, F_SMALL);
    if (radio_query_[0])
        d.text_fit(input.x + 12, input.y + 40, radio_query_, input.w - 24, p.text, F_BODY);
    button(d, ID_R_SEND, Rect{input.x + input.w + 12, input.y + 20, 106, 50}, "Send", true);
}

// ------------------------------------------------------------------ FM tuner

void App::fm_build_dial() noexcept
{
    dial_.clear();
    // Local stations come from the country listing.
    if (radio_cat_ != 4 && browser_.state() != FetchState::Loading)
        radio_category(4);
    Vec<Station> src;
    for (std::size_t i = 0; i < favorites_.size(); ++i)
        src.push_back(favorites_[i]);
    if (radio_cat_ == 4)
        for (std::size_t i = 0; i < listing_.size(); ++i)
        {
            bool dup = false;
            for (std::size_t k = 0; k < src.size(); ++k)
                if (std::strcmp(src[k].url, listing_[i].url) == 0)
                    dup = true;
            if (!dup)
                src.push_back(listing_[i]);
        }
    // US-style odd-decimal channels, 0.4 MHz apart.
    int freq = 881;
    for (std::size_t i = 0; i < src.size() && freq <= 1079; ++i)
    {
        DialStation &ds = dial_.push_blank();
        ds.freq10 = freq;
        ds.st = src[i];
        freq += 4;
    }
}

void App::fm_update() noexcept
{
    if (!fm_active_)
    {
        player_.set_fm(false, 0);
        return;
    }
    if (!dial_.size() && listing_gen_ >= 0 && (frame_no_ % 60) == 0)
        fm_build_dial();
    int best = -1, bestd = 999;
    for (std::size_t i = 0; i < dial_.size(); ++i)
    {
        int dd = dial_[i].freq10 - fm_freq10_;
        if (dd < 0)
            dd = -dd;
        if (dd < bestd)
        {
            bestd = dd;
            best = static_cast<int>(i);
        }
    }
    PlayState ps = player_.state();
    int noise;
    if (best >= 0 && bestd <= 1)
    {
        noise = bestd == 0 ? 8 : 150;
        if (ps == PlayState::Connecting || ps == PlayState::Buffering)
            noise = 230;
        if (best != fm_tuned_ && ticks_ - fm_settle_ > 450)
        {
            fm_tuned_ = best;
            play_station(dial_[best].st);
        }
    }
    else
    {
        noise = 256;
        if (fm_tuned_ >= 0)
        {
            fm_tuned_ = -1;
            player_.stop();
        }
    }
    player_.set_fm(cfg_.fm_static, noise);
}

void App::draw_fm(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    bool radio = th_->chrome == CH_RADIO;
    int pad = 18;
    // ---- dial window ----
    Rect dial{c.x + pad, c.y + pad, c.w - 2 * pad, 300};
    int glow = 90 + amb_.night * 120 / 256; // backlight is stronger at night
    std::uint32_t dial_bg = radio ? mix(hex(0x2a1a08), hex(0xffb340), glow / 3) : darken(p.lcd_bg, 10);
    std::uint32_t dial_ink = radio ? hex(0x2b1600) : p.lcd_text;
    if (radio)
    {
        d.round_vgrad(dial, 10, mix(hex(0xf7d79a), hex(0xffb340), glow - 90), mix(hex(0xd99a3a), hex(0xff9a20), glow - 90));
        // Glass reflection.
        d.round_vgrad(Rect{dial.x + 4, dial.y + 4, dial.w - 8, dial.h / 3}, 8, rgb(255, 255, 255), hex(0xffe0a0), 50);
    }
    else
    {
        d.round_vgrad(dial, 10, lighten(dial_bg, 30), dial_bg);
        d.round_vgrad(Rect{dial.x + 4, dial.y + 4, dial.w - 8, dial.h / 3}, 8, rgb(255, 255, 255), dial_bg, 24);
    }
    d.round_frame(dial, 10, darken(p.border, 30));
    d.round_frame(dial.inset(3), 8, radio ? hex(0x7a4a10) : lighten(dial_bg, 50), 120);
    add_item(ID_FM_DIAL, dial, FK_SLIDER);
    if (focused(ID_FM_DIAL))
        focus_ring(d, dial, 10);
    // Scale.
    int sx0 = dial.x + 70, sx1 = dial.x + dial.w - 70;
    int scale_y = dial.y + 150;
    auto fx = [&](int f10) { return sx0 + (f10 - 875) * (sx1 - sx0) / (1080 - 875); };
    d.text(dial.x + 18, dial.y + 16, "FM", dial_ink, F_TITLE);
    d.text(dial.x + 18, dial.y + 48, "MHz", dial_ink, F_SMALL);
    d.text(dial.x + dial.w - 120, dial.y + 16, "STEREO", np_state() == PlayState::Playing && fm_tuned_ >= 0 ? (radio ? hex(0xc2401c) : p.accent2) : mix(dial_ink, dial_bg, 180), F_BOLD);
    for (int f = 880; f <= 1080; f += 2)
    {
        int x = fx(f);
        bool major = f % 20 == 0;
        bool mid = f % 10 == 0;
        int len = major ? 34 : (mid ? 22 : 12);
        d.fill(Rect{x, scale_y - len, major ? 3 : 1, len}, dial_ink);
        if (major)
        {
            char lab[8];
            std::snprintf(lab, sizeof(lab), "%d", f / 10);
            d.text(x - Draw::text_width(lab, F_BOLD) / 2, scale_y + 10, lab, dial_ink, F_BOLD);
        }
    }
    d.fill(Rect{sx0, scale_y, sx1 - sx0, 2}, dial_ink);
    // Station markers + labels.
    for (std::size_t i = 0; i < dial_.size(); ++i)
    {
        int x = fx(dial_[i].freq10);
        bool fav = is_favorite(dial_[i].st.url);
        d.disc(x, scale_y - 48, 5, fav ? hex(0xf2b01e) : mix(dial_ink, dial_bg, 90));
    }
    // AM-style secondary scale for decoration.
    d.text(dial.x + 18, dial.y + dial.h - 60, "AM", mix(dial_ink, dial_bg, 120), F_BOLD);
    for (int k = 0; k <= 10; ++k)
    {
        int x = sx0 + k * (sx1 - sx0) / 10;
        char lab[8];
        std::snprintf(lab, sizeof(lab), "%d", 53 + k * 107 / 10 * 10 / 10);
        d.fill(Rect{x, dial.y + dial.h - 64, 1, 10}, mix(dial_ink, dial_bg, 120));
        d.text(x - 12, dial.y + dial.h - 50, lab, mix(dial_ink, dial_bg, 120), F_SMALL);
    }
    // Needle.
    int nx = fx(fm_freq10_);
    d.fill_alpha(Rect{nx - 6, dial.y + 12, 13, dial.h - 24}, hex(0xff2010), 50);
    d.fill(Rect{nx - 1, dial.y + 12, 4, dial.h - 24}, hex(0xd8200c));

    // ---- lower area ----
    int ly = dial.y + dial.h + pad;
    // LCD with frequency + RDS.
    Rect lcd{c.x + pad, ly, 760, 250};
    d.round_vgrad(lcd, 8, lighten(p.lcd_bg, 20), p.lcd_bg);
    d.round_frame(lcd, 8, darken(p.border, 30));
    char freq[16];
    std::snprintf(freq, sizeof(freq), "%d.%d", fm_freq10_ / 10, fm_freq10_ % 10);
    // Seven-segment-ish ghost digits behind.
    d.text(lcd.x + 24, lcd.y + 16, "888.8", mix(p.lcd_bg, p.lcd_text, 30), F_HUGE);
    int fw = Draw::text_width("888.8", F_HUGE) - Draw::text_width(freq, F_HUGE);
    d.text(lcd.x + 24 + fw, lcd.y + 16, freq, p.lcd_text, F_HUGE);
    d.text(lcd.x + 24 + Draw::text_width("888.8", F_HUGE) + 12, lcd.y + 46, "MHz", p.lcd_text, F_BOLD);
    // Signal meter.
    int sig = 0;
    for (std::size_t i = 0; i < dial_.size(); ++i)
    {
        int dd = dial_[i].freq10 - fm_freq10_;
        if (dd < 0)
            dd = -dd;
        int s = dd == 0 ? 5 : dd == 1 ? 3 : dd == 2 ? 1 : 0;
        if (s > sig)
            sig = s;
    }
    for (int i = 0; i < 5; ++i)
    {
        int bh = 10 + i * 9;
        d.fill(Rect{lcd.x + lcd.w - 140 + i * 22, lcd.y + 70 - bh, 16, bh}, i < sig ? p.lcd_text : mix(p.lcd_bg, p.lcd_text, 40));
    }
    d.text(lcd.x + lcd.w - 140, lcd.y + 80, "SIGNAL", mix(p.lcd_text, p.lcd_bg, 80), F_SMALL);
    // Station (PS) and RadioText (ICY title).
    char st[160], title[256];
    np_info(st, sizeof(st), title, sizeof(title), nullptr, 0);
    const char *ps_name = fm_tuned_ >= 0 && fm_tuned_ < static_cast<int>(dial_.size()) ? dial_[fm_tuned_].st.name : (sig ? "" : "- no signal -");
    d.text_fit(lcd.x + 24, lcd.y + 108, ps_name, lcd.w - 48, p.lcd_text, F_TITLE);
    // Scrolling RDS text.
    if (title[0] && fm_tuned_ >= 0)
    {
        Rect rt{lcd.x + 24, lcd.y + 150, lcd.w - 48, 30};
        Rect old = d.clip();
        d.set_clip(rt);
        int tw = Draw::text_width(title, F_BODY);
        int off = tw > rt.w ? static_cast<int>((ticks_ / 25) % static_cast<unsigned>(tw + 80)) : 0;
        d.text(rt.x - off, rt.y, title, p.lcd_text, F_BODY);
        if (tw > rt.w)
            d.text(rt.x - off + tw + 80, rt.y, title, p.lcd_text, F_BODY);
        d.set_clip(old);
        d.text(lcd.x + 24, lcd.y + 186, "RDS", mix(p.lcd_text, p.lcd_bg, 60), F_SMALL);
    }
    char dl[96];
    std::snprintf(dl, sizeof(dl), "%u stations on the dial  -  favorites first, then %s local",
                  static_cast<unsigned>(dial_.size()), cfg_.country);
    d.text_fit(lcd.x + 24, lcd.y + lcd.h - 30, dl, lcd.w - 48, mix(p.lcd_text, p.lcd_bg, 90), F_SMALL);

    // Controls.
    Rect ctrl{lcd.x + lcd.w + pad, ly, c.x + c.w - pad - (lcd.x + lcd.w + pad), 250};
    panel(d, ctrl, radio ? "Tuning" : "Tuner controls");
    int cy = ctrl.y + 52;
    icon_button(d, ID_FM_SEEKDN, Rect{ctrl.x + 20, cy, 80, 64}, G_PREV);
    icon_button(d, ID_FM_POWER, Rect{ctrl.x + 112, cy, 80, 64}, G_POWER, fm_active_);
    icon_button(d, ID_FM_SEEKUP, Rect{ctrl.x + 204, cy, 80, 64}, G_NEXT);
    d.text(ctrl.x + 20, cy + 74, "Seek", p.text_dim, F_SMALL);
    d.text(ctrl.x + 112, cy + 74, fm_active_ ? "Power on" : "Power off", p.text_dim, F_SMALL);
    toggle(d, ID_FM_STATIC, Rect{ctrl.x + 310, cy + 10, 300, 44}, "Static between stations", cfg_.fm_static);
    // Big tuning knob decoration (Radio theme) / hint.
    int kx = ctrl.x + ctrl.w - 110, ky = ctrl.y + 140;
    d.disc(kx, ky, 70, darken(p.button, 60));
    d.disc(kx, ky, 64, lighten(p.button, 40));
    d.ring(kx, ky, 64, 3, darken(p.button, 90));
    for (int r = 58; r > 10; r -= 6)
        d.ring(kx, ky, r, 1, darken(p.button, 20), 90);
    float a = static_cast<float>(fm_freq10_ - 875) / 205.f * 2 * kPi * 1.5f;
    d.disc(kx + static_cast<int>(48 * mcos(a)), ky + static_cast<int>(48 * msin(a)), 7, p.accent);
    d.text(kx - 34, ky + 74, "TUNING", p.text_dim, F_SMALL);
    d.text_fit(ctrl.x + 20, ctrl.y + ctrl.h - 34, "Focus the dial and use Left/Right to tune (hold to sweep).",
               ctrl.w - 200, p.text_dim, F_SMALL);

    // Presets.
    int py2 = ly + 250 + pad;
    Rect pr{c.x + pad, py2, c.w - 2 * pad, 150};
    // Hi-fi meters under the presets: VLC's VU meter and scope.
    Rect meters{c.x + pad, pr.y + pr.h + pad, c.w - 2 * pad, c.y + c.h - pad - (pr.y + pr.h + pad)};
    if (meters.h > 60)
    {
        std::uint32_t mb = radio ? mix(hex(0x2a1a08), hex(0xffb340), glow / 4) : darken(p.lcd_bg, 10);
        d.round_vgrad(meters, 8, lighten(mb, 20), mb);
        d.round_frame(meters, 8, darken(p.border, 30));
        VisColors vc = th_->vis;
        if (radio)
        {
            vc.bar_low = hex(0x2b1600);
            vc.bar_high = hex(0xc2401c);
            vc.needle = hex(0x1a0d00);
            vc.peak = hex(0x5a3a10);
        }
        Rect vu{meters.x + 10, meters.y + 8, meters.w / 2 - 20, meters.h - 16};
        if (radio)
            d.round_vgrad(vu, 6, hex(0xfbe7b5), hex(0xf0c878));
        vis_.draw(d, vu, VIS_VUMETER, vc);
        d.text(vu.x + 12, vu.y + 8, "VU", radio ? hex(0x2b1600) : p.lcd_text, F_BOLD);
        Rect sc{meters.x + meters.w / 2 + 10, meters.y + 8, meters.w / 2 - 20, meters.h - 16};
        vis_.draw(d, sc, VIS_SCOPE, th_->vis);
        d.text(sc.x + 12, sc.y + 8, "SCOPE", p.lcd_text, F_BOLD);
    }
    panel(d, pr, "Presets (your first six favorites)");
    int pw = (pr.w - 40 - 5 * 14) / 6;
    for (int i = 0; i < 6; ++i)
    {
        Rect b{pr.x + 20 + i * (pw + 14), pr.y + 44, pw, pr.h - 56};
        char lab[160];
        int f10 = 0;
        const char *name = "(empty)";
        for (std::size_t k = 0; k < dial_.size(); ++k)
            if (static_cast<int>(k) == i && i < static_cast<int>(favorites_.size()))
            {
                f10 = dial_[k].freq10;
                name = dial_[k].st.name;
            }
        if (f10)
            std::snprintf(lab, sizeof(lab), "%d  %d.%d", i + 1, f10 / 10, f10 % 10);
        else
            std::snprintf(lab, sizeof(lab), "%d", i + 1);
        add_item(ID_FM_PRESET + i, b, FK_BUTTON);
        bool f = focused(ID_FM_PRESET + i);
        bool on = f10 && f10 == fm_freq10_;
        if (th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE)
            d.fill(b, on ? p.accent : p.button);
        else
            d.gloss(b, 8, on ? p.accent : (f ? mix(p.button, p.accent, 70) : p.button));
        d.text_center(Rect{b.x, b.y + 4, b.w, 30}, lab, on ? rgb(255, 255, 255) : p.button_text, F_BOLD);
        d.text_fit(b.x + 10, b.y + 34, name, b.w - 20, on ? rgb(255, 255, 255) : p.button_text, F_SMALL);
        if (f)
            focus_ring(d, b, 8);
    }
}

} // namespace rps
