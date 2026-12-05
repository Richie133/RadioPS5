/*
 * RadioPS5 - visualizer page (+ Winamp player), Soulseek music search,
 * library & downloads, and the Soulseek sign-in card.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <sys/stat.h>

#include "mathx.hpp"
#include "ui.hpp"
#include "ui_ids.hpp"

namespace rps
{
namespace
{
const char *base_name(const char *path) noexcept
{
    const char *b = path;
    for (const char *p = path; *p; ++p)
        if (*p == '\\' || *p == '/')
            b = p + 1;
    return b;
}

void human_size(long long bytes, char *out, int cap) noexcept
{
    const char *u[] = {"B", "KB", "MB", "GB"};
    double v = static_cast<double>(bytes);
    int i = 0;
    while (v >= 1024.0 && i < 3)
    {
        v /= 1024.0;
        ++i;
    }
    std::snprintf(out, static_cast<std::size_t>(cap), i ? "%.1f %s" : "%.0f %s", v, u[i]);
}

bool audio_ext(const char *name) noexcept
{
    std::size_t n = std::strlen(name);
    return (n > 4 && (strncasecmp(name + n - 4, ".mp3", 4) == 0)) ||
           (n > 5 && (strncasecmp(name + n - 5, ".flac", 5) == 0));
}

void fmt_time(std::uint64_t ms, char *out, int cap) noexcept
{
    unsigned s = static_cast<unsigned>(ms / 1000);
    std::snprintf(out, static_cast<std::size_t>(cap), "%u:%02u", s / 60, s % 60);
}

SlskClient *g_sort_slsk = nullptr;
int result_cmp(const void *a, const void *b) noexcept
{
    const SearchResult &ra = g_sort_slsk->results()[*static_cast<const int *>(a)];
    const SearchResult &rb = g_sort_slsk->results()[*static_cast<const int *>(b)];
    if (ra.slot_free != rb.slot_free)
        return rb.slot_free - ra.slot_free;
    if (ra.speed != rb.speed)
        return ra.speed < rb.speed ? 1 : -1;
    return 0;
}
} // namespace

// ------------------------------------------------------------------ library logic

void App::scan_library() noexcept
{
    last_scan_ = ticks_;
    char playing[600] = {};
    if (playing_local_ >= 0 && playing_local_ < static_cast<int>(local_.size()))
        copy_str(playing, sizeof(playing), local_[playing_local_].path);
    const char *dir = download_dir();
    local_.clear();
    struct Ctx
    {
        App *app;
        const char *dir;
        Vec<LocalFile> *out;
    } ctx{this, dir, &local_};
    list_dir(
        dir,
        [](const char *name, bool is_dir, void *user) {
            auto *c = static_cast<Ctx *>(user);
            if (is_dir || name[0] == '.' || !audio_ext(name) || c->out->size() >= 2000)
                return;
            LocalFile &f = c->out->push_blank();
            std::snprintf(f.path, sizeof(f.path), "%s/%s", c->dir, name);
            copy_str(f.name, sizeof(f.name), name);
            struct stat st;
            f.size = stat(f.path, &st) == 0 ? static_cast<long long>(st.st_size) : 0;
        },
        &ctx);
    // Sort by name (simple insertion sort; lists are small).
    for (std::size_t i = 1; i < local_.size(); ++i)
        for (std::size_t j = i; j > 0 && strcasecmp(local_[j - 1].name, local_[j].name) > 0; --j)
        {
            LocalFile t = local_[j];
            local_[j] = local_[j - 1];
            local_[j - 1] = t;
        }
    playing_local_ = -1;
    if (playing[0])
        for (std::size_t i = 0; i < local_.size(); ++i)
            if (!std::strcmp(local_[i].path, playing))
                playing_local_ = static_cast<int>(i);
}

void App::play_local(int index) noexcept
{
    if (index < 0 || index >= static_cast<int>(local_.size()))
        return;
    playing_local_ = index;
    local_list_.sel = index;
    has_current_ = false;
    track_log_.clear();
    last_title_[0] = '\0';
    char title[256];
    copy_str(title, sizeof(title), local_[index].name);
    char *dot = std::strrchr(title, '.');
    if (dot)
        *dot = '\0';
    if (cfg_.bg_always || bg_on())
    {
        bg_.set_notify(cfg_.bg_notify);
        bg_.play_file(local_[index].path, title);
        player_.stop();
        playing_local_ = -1;
        return;
    }
    if (bg_on())
        bg_.stop();
    player_.play_file(local_[index].path, title);
    last_play_gen_ = player_.generation();
}

void App::rebuild_results() noexcept
{
    Vec<SearchResult> &res = slsk_.results();
    if (res.size() == result_seen_)
        return;
    result_seen_ = res.size();
    result_order_.clear();
    for (std::size_t i = 0; i < res.size(); ++i)
    {
        // Only audio files are useful here.
        if (audio_ext(res[i].path))
            result_order_.push_back(static_cast<int>(i));
    }
    g_sort_slsk = &slsk_;
    if (result_order_.size() > 1)
        std::qsort(result_order_.data(), result_order_.size(), sizeof(int), result_cmp);
}

// ------------------------------------------------------------------ login card

void App::draw_login(Draw &d, const Rect &c, const char *why) noexcept
{
    const Palette &p = pal_;
    Rect card{c.x + (c.w - 760) / 2, c.y + (c.h - 600) / 2, 760, 600};
    d.shadow(card, 10, 10, 60);
    panel(d, card, "Sign in to Soulseek");
    avatar(d, Rect{card.x + 30, card.y + 60, 110, 110}, login_user_[0] ? login_user_ : "Soulseek", 12);
    d.text(card.x + 170, card.y + 66, why, p.text, F_BOLD);
    d.text_fit(card.x + 170, card.y + 98, "Use your existing Soulseek account. A name that isn't taken yet",
               card.w - 200, p.text_dim, F_SMALL);
    d.text_fit(card.x + 170, card.y + 120, "is registered automatically by the Soulseek server on first sign-in.",
               card.w - 200, p.text_dim, F_SMALL);
    d.text_fit(card.x + 170, card.y + 142, "RadioPS5 connects download-only: it shares nothing from your PS5.",
               card.w - 200, p.text_dim, F_SMALL);
    int y = card.y + 196;
    d.text(card.x + 30, y + 10, "Username", p.text, F_BODY);
    field(d, ID_L_USER, Rect{card.x + 200, y, card.w - 230, 48}, login_user_, "your Soulseek name");
    y += 64;
    d.text(card.x + 30, y + 10, "Password", p.text, F_BODY);
    field(d, ID_L_PASS, Rect{card.x + 200, y, card.w - 230, 48}, login_pass_, "password", true);
    y += 64;
    d.text(card.x + 30, y + 10, "Server", p.text, F_BODY);
    field(d, ID_L_SERVER, Rect{card.x + 200, y, card.w - 230, 48}, login_server_, "server.slsknet.org:2242 (default)");
    y += 72;
    Server s = slsk_.server_state();
    bool busy = s == Server::Resolving || s == Server::Connecting || s == Server::LoggingIn;
    button(d, ID_L_GO, Rect{card.x + 200, y, 220, 56}, busy ? "Signing in..." : "Sign in", true);
    toggle(d, ID_S_SLSK_AUTO, Rect{card.x + 440, y + 6, 290, 44}, "Sign in at startup", cfg_.slsk_auto);
    y += 74;
    d.text_fit(card.x + 30, y, slsk_.status(), card.w - 60,
               s == Server::Failed ? hex(0xd04040) : p.text_dim, F_BODY);
    d.text_fit(card.x + 30, card.y + card.h - 34, "Soulseek is run by volunteers - please support it at slsknet.org.",
               card.w - 60, p.text_dim, F_SMALL);
}

// ------------------------------------------------------------------ visualizer

void App::draw_vis(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    int pad = 16;
    Rect stage{c.x + pad, c.y + pad, c.w - 2 * pad - 440, c.h - 2 * pad};
    std::uint32_t bg = th_->dark ? darken(p.body, 60) : darken(amb_.sky_top, 170);
    int rad = th_->radius + 2;
    d.round_vgrad(stage, rad, bg, darken(bg, 120));
    d.round_frame(stage, rad, darken(p.border, 30));
    vis_.draw(d, stage.inset(24), cfg_.vis_mode, th_->vis);
    d.text(stage.x + 24, stage.y + 16, vis_name(cfg_.vis_mode), th_->vis.bar_high, F_BOLD);
    d.text(stage.x + stage.w - 330, stage.y + 18, "Touchpad: full screen", mix(th_->vis.bar_high, bg, 120), F_SMALL);

    Rect side{stage.x + stage.w + pad, stage.y, 440 - pad, stage.h};
    now_playing_box(d, Rect{side.x, side.y, side.w, 140}, true);
    int by = side.y + 156;
    PlayState ps = np_state();
    int bx = side.x + (side.w - (4 * 74 - 10)) / 2;
    icon_button(d, ID_R_PREV, Rect{bx, by, 64, 64}, G_PREV);
    icon_button(d, ID_R_PLAY, Rect{bx + 74, by, 64, 64}, ps == PlayState::Playing || ps == PlayState::Buffering ? G_PAUSE : G_PLAY, true);
    icon_button(d, ID_R_STOP, Rect{bx + 148, by, 64, 64}, G_STOP);
    icon_button(d, ID_R_NEXT, Rect{bx + 222, by, 64, 64}, G_NEXT);
    Rect modes{side.x, by + 84, side.w, 60 + VIS_COUNT * 62};
    panel(d, modes, "Visualization (from VLC)");
    for (int i = 0; i < VIS_COUNT; ++i)
    {
        Rect b{modes.x + 14, modes.y + 46 + i * 62, modes.w - 28, 52};
        add_item(ID_V_MODE + i, b, FK_BUTTON);
        bool on = cfg_.vis_mode == i;
        bool f = focused(ID_V_MODE + i);
        if (th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE)
            d.fill(b, on ? p.accent : p.button);
        else
            d.gloss(b, 8, on ? p.accent : (f ? mix(p.button, p.accent, 60) : p.button));
        d.text(b.x + 16, b.y + 15, vis_name(i), on ? rgb(255, 255, 255) : p.button_text, F_BOLD);
        if (f)
            focus_ring(d, b, 8);
    }
    button(d, ID_V_FULL, Rect{side.x, modes.y + modes.h + 14, side.w, 54}, "Full screen", false);
    d.text_fit(side.x, side.y + side.h - 50, "Effects ported from VLC media player's visual module", side.w,
               p.text_dim, F_SMALL);
    d.text_fit(side.x, side.y + side.h - 28, "(spectrum, scope, VU meter, spectrometer) - GPL.", side.w, p.text_dim, F_SMALL);
}

void App::draw_winamp(Draw &d, const Rect &c) noexcept
{
    // Classic main window, scaled up.
    Rect mw{c.x + 30, c.y + 30, 830, 350};
    d.fill(mw, hex(0x24243a));
    d.frame(mw, hex(0x6a6a86));
    d.frame(mw.inset(1), hex(0x0c0c14));
    // LCD.
    Rect lcd{mw.x + 20, mw.y + 20, 300, 130};
    d.fill(lcd, hex(0x000000));
    d.frame(lcd, hex(0x50506a));
    PlayState ps = np_state();
    char t[16];
    fmt_time(player_.played_ms(), t, sizeof(t));
    glyph(d, lcd.x + 22, lcd.y + 30, 18, ps == PlayState::Playing ? G_PLAY : ps == PlayState::Paused ? G_PAUSE : G_STOP, hex(0x00e000));
    d.text(lcd.x + 60, lcd.y + 8, t, hex(0x00e000), F_HUGE);
    vis_.draw(d, Rect{lcd.x + 10, lcd.y + 74, lcd.w - 20, 50}, VIS_SPECTRUM, th_->vis);
    // Scrolling title.
    char st[160], title[256], line[440];
    np_info(st, sizeof(st), title, sizeof(title), nullptr, 0);
    std::snprintf(line, sizeof(line), "%s%s%s  ***  ", st[0] ? st : "RadioPS5", title[0] ? " - " : "", title);
    Rect marquee{mw.x + 340, mw.y + 24, mw.w - 360, 34};
    d.fill(marquee, hex(0x000000));
    Rect old = d.clip();
    d.set_clip(marquee);
    int tw = Draw::text_width(line, F_BOLD);
    int off = static_cast<int>((ticks_ / 30) % static_cast<unsigned>(tw > 0 ? tw : 1));
    d.text(marquee.x + 6 - off, marquee.y + 6, line, hex(0x00e000), F_BOLD);
    d.text(marquee.x + 6 - off + tw, marquee.y + 6, line, hex(0x00e000), F_BOLD);
    d.set_clip(old);
    char k1[16], k2[16];
    std::snprintf(k1, sizeof(k1), "%d", player_.bitrate_kbps());
    std::snprintf(k2, sizeof(k2), "%d", player_.source_rate() / 1000);
    d.fill(Rect{mw.x + 340, mw.y + 70, 70, 30}, hex(0x000000));
    d.text(mw.x + 348, mw.y + 74, k1, hex(0x00e000), F_BOLD);
    d.text(mw.x + 416, mw.y + 76, "kbps", hex(0xc0c0c0), F_SMALL);
    d.fill(Rect{mw.x + 470, mw.y + 70, 50, 30}, hex(0x000000));
    d.text(mw.x + 478, mw.y + 74, k2, hex(0x00e000), F_BOLD);
    d.text(mw.x + 526, mw.y + 76, "kHz", hex(0xc0c0c0), F_SMALL);
    d.text(mw.x + 600, mw.y + 76, "mono", hex(0x405040), F_SMALL);
    d.text(mw.x + 660, mw.y + 76, "stereo", ps == PlayState::Playing ? hex(0x00e000) : hex(0x405040), F_SMALL);
    // Volume bar.
    Rect vb{mw.x + 340, mw.y + 116, 300, 24};
    d.vgrad(vb, hex(0x103010), mix(hex(0x103010), hex(0xe02020), player_.volume() * 256 / 100));
    d.fill(Rect{vb.x + vb.w * player_.volume() / 100 - 8, vb.y - 2, 16, 28}, hex(0xc8c8d8));
    // Transport buttons.
    int by = mw.y + 190;
    icon_button(d, ID_R_PREV, Rect{mw.x + 20, by, 76, 56}, G_PREV);
    icon_button(d, ID_R_PLAY, Rect{mw.x + 100, by, 76, 56}, G_PLAY);
    icon_button(d, ID_R_STOP, Rect{mw.x + 180, by, 76, 56}, G_STOP);
    icon_button(d, ID_R_NEXT, Rect{mw.x + 260, by, 76, 56}, G_NEXT);
    icon_button(d, ID_R_FAV, Rect{mw.x + 360, by, 76, 56}, has_current_ && is_favorite(current_.url) ? G_STAR : G_STAR_EMPTY);
    button(d, ID_R_VOLDN, Rect{mw.x + 460, by, 76, 56}, "Vol-");
    button(d, ID_R_VOLUP, Rect{mw.x + 540, by, 76, 56}, "Vol+");
    d.text(mw.x + 20, mw.y + 290, "Winamp-style skin. L2/R2 volume, Square favorite, Touchpad full-screen.", hex(0x9a9ab0), F_SMALL);

    // Visualizer window ("AVS").
    Rect av{mw.x + mw.w + 24, mw.y, c.x + c.w - 30 - (mw.x + mw.w + 24), c.h - 60 - 64};
    d.fill(av, hex(0x24243a));
    d.frame(av, hex(0x6a6a86));
    d.vgrad(Rect{av.x + 2, av.y + 2, av.w - 4, 22}, hex(0x4a4a66), hex(0x24243a));
    d.text(av.x + 10, av.y + 4, "VISUALIZATION (VLC)", hex(0xe0d8a0), F_SMALL);
    Rect avs{av.x + 8, av.y + 30, av.w - 16, av.h - 38};
    d.fill(avs, hex(0x000000));
    vis_.draw(d, avs.inset(6), cfg_.vis_mode, th_->vis);
    for (int i = 0; i < VIS_COUNT; ++i)
    {
        Rect b{av.x + 8 + i * ((av.w - 16) / VIS_COUNT), av.y + av.h + 10, (av.w - 16) / VIS_COUNT - 6, 44};
        add_item(ID_V_MODE + i, b, FK_BUTTON);
        bool on = cfg_.vis_mode == i;
        bool f = focused(ID_V_MODE + i);
        d.vgrad(b, on ? hex(0x6a6a30) : hex(0x5c5c74), on ? hex(0x3a3a10) : hex(0x34344a));
        d.frame(b, f ? hex(0xffe060) : hex(0x101018));
        const char *short_names[VIS_COUNT] = {"Spectrum", "80 band", "Scope", "VU", "Radial"};
        d.text_center(b, short_names[i], hex(0xe8e8f0), F_SMALL);
    }

    // Playlist editor.
    Rect pl{mw.x, mw.y + mw.h + 24, mw.w, c.y + c.h - 30 - (mw.y + mw.h + 24)};
    d.fill(pl, hex(0x24243a));
    d.frame(pl, hex(0x6a6a86));
    d.vgrad(Rect{pl.x + 2, pl.y + 2, pl.w - 4, 22}, hex(0x4a4a66), hex(0x24243a));
    d.text(pl.x + 10, pl.y + 4, "PLAYLIST EDITOR", hex(0xe0d8a0), F_SMALL);
    Rect rows{pl.x + 8, pl.y + 30, pl.w - 16, pl.h - 38};
    d.fill(rows, hex(0x000000));
    add_item(ID_W_LIST, rows, FK_LIST);
    bool lf = focused(ID_W_LIST);
    Vec<Station> &v = visible_stations();
    int rh = 28;
    int visible = rows.h / rh;
    station_list_.clamp(static_cast<int>(v.size()), visible);
    for (int i = 0; i < visible && station_list_.scroll + i < static_cast<int>(v.size()); ++i)
    {
        int idx = station_list_.scroll + i;
        Rect row{rows.x, rows.y + i * rh, rows.w, rh};
        bool playing = has_current_ && !std::strcmp(v[idx].url, current_.url);
        if (idx == station_list_.sel)
            d.fill(row, lf ? hex(0x0000c6) : hex(0x101060));
        char text[200];
        std::snprintf(text, sizeof(text), "%d. %s", idx + 1, v[idx].name);
        d.text_fit(row.x + 8, row.y + 5, text, row.w - 100, playing ? hex(0xffffff) : hex(0x00e000), F_SMALL);
        if (v[idx].bitrate)
        {
            char br[16];
            std::snprintf(br, sizeof(br), "%dk", v[idx].bitrate);
            d.text(row.x + row.w - 60, row.y + 5, br, hex(0x00e000), F_SMALL);
        }
    }
    if (lf)
        d.frame(rows, hex(0xffe060));
}

// ------------------------------------------------------------------ music (soulseek)

void App::draw_music(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    if (slsk_.server_state() != Server::Online)
    {
        draw_login(d, c, "Search and download music from the Soulseek network");
        return;
    }
    rebuild_results(); // results may have changed during input handling this frame
    bool lime = th_->chrome == CH_LIME;
    int pad = 14;
    // Search bar (LimeWire puts a big green one up top).
    Rect bar{c.x + pad, c.y + pad, c.w - 2 * pad, 64};
    if (lime)
    {
        d.round_vgrad(bar, 8, lighten(p.accent, 60), p.accent);
        d.text(bar.x + 18, bar.y + 20, "Search", rgb(255, 255, 255), F_TITLE);
    }
    else
        panel(d, bar, nullptr);
    int fx = bar.x + (lime ? 140 : 16);
    field(d, ID_M_QUERY, Rect{fx, bar.y + 10, bar.w - (fx - bar.x) - 330, 44}, music_query_,
          "Artist, album or song (Triangle)");
    button(d, ID_M_SEARCH, Rect{bar.x + bar.w - 310, bar.y + 10, 150, 44}, "Search", true);
    button(d, ID_M_CLEAR, Rect{bar.x + bar.w - 150, bar.y + 10, 136, 44}, "Clear");

    // Results table.
    Rect table{c.x + pad, bar.y + bar.h + 12, c.w - 2 * pad - 380, c.h - bar.h - 2 * pad - 12};
    d.round_fill(table, 6, p.list);
    d.round_frame(table, 6, p.panel_line);
    const char *cols[6] = {"File", "Size", "Bitrate", "Length", "User", "Speed"};
    int w1 = 110, w2 = 90, w3 = 90, w5 = 120;
    int w4 = 200;
    int w0 = table.w - w1 - w2 - w3 - w4 - w5 - 12;
    int widths[6] = {w0, w1, w2, w3, w4, w5};
    header_row(d, Rect{table.x + 1, table.y + 1, table.w - 2, 34}, cols, widths, 6);
    Rect rows{table.x + 1, table.y + 36, table.w - 14, table.h - 38};
    add_item(ID_M_LIST, rows, FK_LIST);
    bool lf = focused(ID_M_LIST);
    int rh = 38;
    int visible = rows.h / rh;
    result_list_.clamp(static_cast<int>(result_order_.size()), visible);
    Vec<SearchResult> &res = slsk_.results();
    for (int i = 0; i < visible && result_list_.scroll + i < static_cast<int>(result_order_.size()); ++i)
    {
        int idx = result_list_.scroll + i;
        const SearchResult &r = res[result_order_[idx]];
        Rect row{rows.x, rows.y + i * rh, rows.w, rh};
        bool sel = idx == result_list_.sel;
        d.fill(row, sel ? (lf ? p.sel : mix(p.list, p.sel, 110)) : ((idx & 1) ? p.list_alt : p.list));
        std::uint32_t tc = sel && lf ? p.sel_text : p.text;
        std::uint32_t dc = sel && lf ? p.sel_text : p.text_dim;
        int x = row.x;
        glyph(d, x + 18, row.y + rh / 2, 16, G_NOTE, r.slot_free ? p.accent2 : p.text_dim);
        d.text_fit(x + 36, row.y + 9, base_name(r.path), w0 - 42, tc, F_BODY);
        x += w0;
        char buf[32];
        human_size(static_cast<long long>(r.size), buf, sizeof(buf));
        d.text(x + 10, row.y + 10, buf, dc, F_SMALL);
        x += w1;
        if (r.bitrate)
        {
            std::snprintf(buf, sizeof(buf), "%u kbps", r.bitrate);
            d.text(x + 10, row.y + 10, buf, dc, F_SMALL);
        }
        x += w2;
        if (r.duration)
        {
            fmt_time(static_cast<std::uint64_t>(r.duration) * 1000, buf, sizeof(buf));
            d.text(x + 10, row.y + 10, buf, dc, F_SMALL);
        }
        x += w3;
        d.text_fit(x + 10, row.y + 10, r.user, w4 - 16, dc, F_SMALL);
        x += w4;
        std::snprintf(buf, sizeof(buf), "%u KB/s", r.speed / 1024);
        d.text(x + 10, row.y + 10, buf, dc, F_SMALL);
    }
    if (!result_order_.size())
        d.text_center(Rect{rows.x, rows.y + 20, rows.w, 60},
                      slsk_.search_tabs().size() ? "Searching the network... results stream in as peers answer."
                                                 : "Type a search, then Cross on a result to download it.",
                      p.text_dim, F_BODY);
    if (lf)
        focus_ring(d, table, 6);
    scrollbar(d, Rect{table.x + table.w - 12, table.y + 36, 10, table.h - 38},
              static_cast<int>(result_order_.size()), visible, result_list_.scroll);

    // Side: transfers summary.
    Rect side{table.x + table.w + 14, table.y, 366, table.h};
    panel(d, side, lime ? "Downloads" : "Transfers");
    Vec<Transfer> &tr = slsk_.transfers();
    int y = side.y + 44;
    for (std::size_t i = tr.size(); i-- > 0 && y < side.y + side.h - 90;)
    {
        const Transfer &t = tr[i];
        d.text_fit(side.x + 14, y, base_name(t.path), side.w - 28, p.text, F_SMALL);
        int pct = t.size ? static_cast<int>(t.done * 100 / t.size) : 0;
        const char *s = t.state == Xfer::Finished ? "Done" : t.state == Xfer::Failed ? "Failed"
                        : t.state == Xfer::Transferring ? "Downloading" : t.state == Xfer::Requesting ? "Requested" : "Queued";
        progress(d, Rect{side.x + 14, y + 24, side.w - 150, 14}, t.state == Xfer::Finished ? 100 : pct,
                 t.state == Xfer::Failed ? hex(0xd04040) : p.accent);
        d.text(side.x + side.w - 126, y + 22, s, p.text_dim, F_SMALL);
        y += 54;
    }
    if (!tr.size())
        d.text_fit(side.x + 14, y, "No downloads yet.", side.w - 28, p.text_dim, F_SMALL);
    char info[160];
    std::snprintf(info, sizeof(info), "%u results  -  signed in as %s", static_cast<unsigned>(result_order_.size()),
                  slsk_.username());
    d.text_fit(side.x + 14, side.y + side.h - 58, info, side.w - 28, p.text_dim, F_SMALL);
    d.text_fit(side.x + 14, side.y + side.h - 34, "Finished files play from Library.", side.w - 28, p.text_dim, F_SMALL);
}

// ------------------------------------------------------------------ library

void App::draw_library(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    int pad = 14;
    bool itunes = th_->chrome == CH_ITUNES;
    // Source list (iTunes-style) on the left.
    Rect src{c.x + pad, c.y + pad, 280, c.h - 2 * pad};
    d.round_fill(src, 6, p.panel);
    d.round_frame(src, 6, p.panel_line);
    d.text(src.x + 14, src.y + 14, itunes ? "LIBRARY" : "Library", p.text_head, F_BOLD);
    char n1[48], n2[48];
    std::snprintf(n1, sizeof(n1), "Music  (%u)", static_cast<unsigned>(local_.size()));
    std::snprintf(n2, sizeof(n2), "Downloads  (%u)", static_cast<unsigned>(slsk_.transfers().size()));
    glyph(d, src.x + 26, src.y + 60, 18, G_MUSIC, p.accent);
    d.text(src.x + 46, src.y + 50, n1, p.text, F_BODY);
    glyph(d, src.x + 26, src.y + 96, 18, G_DOWN, p.accent);
    d.text(src.x + 46, src.y + 86, n2, p.text, F_BODY);
    d.text(src.x + 14, src.y + 136, itunes ? "STORE" : "Sources", p.text_head, F_BOLD);
    glyph(d, src.x + 26, src.y + 182, 18, G_SEARCH, p.accent);
    d.text(src.x + 46, src.y + 172, "Soulseek", p.text, F_BODY);
    glyph(d, src.x + 26, src.y + 218, 18, G_RADIO, p.accent);
    d.text(src.x + 46, src.y + 208, "Internet radio", p.text, F_BODY);
    button(d, ID_LIB_RESCAN, Rect{src.x + 14, src.y + src.h - 70, src.w - 28, 52}, "Rescan (Square)");
    char dir[160];
    std::snprintf(dir, sizeof(dir), "%s", download_dir());
    d.text_fit(src.x + 14, src.y + src.h - 104, dir, src.w - 28, p.text_dim, F_SMALL);

    // Track list.
    int xw = 520;
    Rect table{src.x + src.w + pad, c.y + pad, c.w - src.w - 3 * pad - xw - pad, c.h - 2 * pad};
    d.round_fill(table, 6, p.list);
    d.round_frame(table, 6, p.panel_line);
    const char *cols[3] = {"Name", "Type", "Size"};
    int widths[3] = {table.w - 230, 90, 140};
    header_row(d, Rect{table.x + 1, table.y + 1, table.w - 2, 34}, cols, widths, 3);
    Rect rows{table.x + 1, table.y + 36, table.w - 14, table.h - 38};
    add_item(ID_LIB_FILES, rows, FK_LIST);
    bool lf = focused(ID_LIB_FILES);
    int rh = 38;
    int visible = rows.h / rh;
    local_list_.clamp(static_cast<int>(local_.size()), visible);
    for (int i = 0; i < visible && local_list_.scroll + i < static_cast<int>(local_.size()); ++i)
    {
        int idx = local_list_.scroll + i;
        const LocalFile &f = local_[idx];
        Rect row{rows.x, rows.y + i * rh, rows.w, rh};
        bool sel = idx == local_list_.sel;
        d.fill(row, sel ? (lf ? p.sel : mix(p.list, p.sel, 110)) : ((idx & 1) ? p.list_alt : p.list));
        std::uint32_t tc = sel && lf ? p.sel_text : p.text;
        if (idx == playing_local_)
            glyph(d, row.x + 18, row.y + rh / 2, 16, np_state() == PlayState::Playing ? G_NOTE : G_PAUSE, sel && lf ? tc : p.accent);
        d.text_fit(row.x + 36, row.y + 9, f.name, widths[0] - 42, tc, idx == playing_local_ ? F_BOLD : F_BODY);
        const char *ext = std::strrchr(f.name, '.');
        d.text(row.x + widths[0] + 10, row.y + 10, ext ? ext + 1 : "", sel && lf ? tc : p.text_dim, F_SMALL);
        char sz[32];
        human_size(f.size, sz, sizeof(sz));
        d.text(row.x + widths[0] + widths[1] + 10, row.y + 10, sz, sel && lf ? tc : p.text_dim, F_SMALL);
    }
    if (!local_.size())
        d.text_center(Rect{rows.x, rows.y + 20, rows.w, 60}, "No music yet - download some from Music Search.", p.text_dim, F_BODY);
    if (lf)
        focus_ring(d, table, 6);
    scrollbar(d, Rect{table.x + table.w - 12, table.y + 36, 10, table.h - 38}, static_cast<int>(local_.size()), visible,
              local_list_.scroll);

    // Right: player + transfers.
    Rect right{table.x + table.w + pad, c.y + pad, xw, c.h - 2 * pad};
    now_playing_box(d, Rect{right.x, right.y, right.w, 140}, true);
    if (player_.is_file())
    {
        char a[16], b[16], line[48];
        fmt_time(player_.played_ms(), a, sizeof(a));
        fmt_time(player_.duration_ms(), b, sizeof(b));
        std::snprintf(line, sizeof(line), "%s / %s", a, b);
        int pct = player_.duration_ms() ? static_cast<int>(player_.played_ms() * 100 / player_.duration_ms()) : 0;
        progress(d, Rect{right.x, right.y + 152, right.w - 130, 14}, pct, p.accent);
        d.text(right.x + right.w - 120, right.y + 148, line, p.text_dim, F_SMALL);
    }
    int by = right.y + 180;
    PlayState ps = np_state();
    int bx = right.x + (right.w - (4 * 74 - 10)) / 2;
    icon_button(d, ID_R_PREV, Rect{bx, by, 64, 64}, G_PREV);
    icon_button(d, ID_R_PLAY, Rect{bx + 74, by, 64, 64}, ps == PlayState::Playing ? G_PAUSE : G_PLAY, true);
    icon_button(d, ID_R_STOP, Rect{bx + 148, by, 64, 64}, G_STOP);
    icon_button(d, ID_R_NEXT, Rect{bx + 222, by, 64, 64}, G_NEXT);
    Rect xr{right.x, by + 84, right.w, right.y + right.h - (by + 84)};
    panel(d, xr, "Soulseek transfers");
    Rect xrows{xr.x + 4, xr.y + 38, xr.w - 8, xr.h - 42};
    add_item(ID_LIB_XFERS, xrows, FK_LIST);
    bool xf = focused(ID_LIB_XFERS);
    Vec<Transfer> &tr = slsk_.transfers();
    int xh = 60;
    int xvis = xrows.h / xh;
    xfer_list_.clamp(static_cast<int>(tr.size()), xvis);
    for (int i = 0; i < xvis && xfer_list_.scroll + i < static_cast<int>(tr.size()); ++i)
    {
        int idx = xfer_list_.scroll + i;
        const Transfer &t = tr[idx];
        Rect row{xrows.x, xrows.y + i * xh, xrows.w, xh - 4};
        if (idx == xfer_list_.sel && xf)
            d.round_fill(row, 4, p.sel);
        std::uint32_t tc = idx == xfer_list_.sel && xf ? p.sel_text : p.text;
        d.text_fit(row.x + 10, row.y + 4, base_name(t.path), row.w - 20, tc, F_SMALL);
        int pct = t.size ? static_cast<int>(t.done * 100 / t.size) : 0;
        const char *s = t.state == Xfer::Finished ? "Done - Cross to play" : t.state == Xfer::Failed ? "Failed"
                        : t.state == Xfer::Transferring ? "Downloading" : t.state == Xfer::Requesting ? "Requested" : "Queued";
        progress(d, Rect{row.x + 10, row.y + 28, row.w - 200, 12}, t.state == Xfer::Finished ? 100 : pct,
                 t.state == Xfer::Failed ? hex(0xd04040) : p.accent);
        char sp[48];
        if (t.state == Xfer::Transferring)
            std::snprintf(sp, sizeof(sp), "%u KB/s", t.speed_bps / 1024);
        else
            copy_str(sp, sizeof(sp), s);
        d.text_fit(row.x + row.w - 182, row.y + 25, sp, 176, idx == xfer_list_.sel && xf ? tc : p.text_dim, F_SMALL);
    }
    if (!tr.size())
        d.text_fit(xrows.x + 10, xrows.y + 8, slsk_.server_state() == Server::Online ? "No transfers yet." : "Sign in on Music Search to download.",
                   xrows.w - 20, p.text_dim, F_SMALL);
    if (xf)
        focus_ring(d, xrows, 4);
}

} // namespace rps
