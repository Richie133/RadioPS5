/*
 * RadioPS5 - routing between the in-app player and the background player
 * payload (music while gaming), plus its settings panel.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstdio>
#include <cstring>

#include "ui.hpp"
#include "ui_ids.hpp"

namespace rps
{

bool App::bg_on() noexcept
{
    if (!bgs_.reachable)
        return false;
    PlayState s = bgs_.state;
    return s == PlayState::Connecting || s == PlayState::Buffering || s == PlayState::Playing ||
           s == PlayState::Paused;
}

PlayState App::np_state() noexcept
{
    return bg_on() ? bgs_.state : player_.state();
}

void App::np_info(char *station, int scap, char *title, int tcap, char *err, int ecap) noexcept
{
    if (!bg_on())
    {
        player_.info(station, scap, title, tcap, err, ecap);
        return;
    }
    if (station)
        copy_str(station, scap, bgs_.station);
    if (title)
        copy_str(title, tcap, bgs_.title);
    if (err)
        copy_str(err, ecap, bgs_.error);
}

void App::set_vol(int v) noexcept
{
    player_.set_volume(v);
    cfg_.volume = player_.volume();
    bg_.set_volume(player_.volume());
}

void App::handoff() noexcept
{
    // Hand whatever is playing to the background player, so it survives
    // launching a game. Falls back to the last station or first favorite.
    bg_.set_notify(cfg_.bg_notify);
    bg_.set_volume(player_.volume());
    bool sent = false;
    if (player_.is_file() && playing_local_ >= 0 && playing_local_ < static_cast<int>(local_.size()) &&
        player_.state() != PlayState::Stopped)
    {
        char title[256];
        player_.info(nullptr, 0, title, sizeof(title), nullptr, 0);
        bg_.play_file(local_[playing_local_].path, title);
        sent = true;
    }
    else if (has_current_)
    {
        bg_.play_url(current_.url, current_.name);
        sent = true;
    }
    else if (favorites_.size())
    {
        current_ = favorites_[0];
        has_current_ = true;
        bg_.play_url(current_.url, current_.name);
        sent = true;
    }
    if (sent)
    {
        player_.stop();
        playing_local_ = -1;
        fm_tuned_ = -1;
        copy_str(osd_text_, sizeof(osd_text_), "Playing in the background - start a game anytime");
    }
    else
        copy_str(osd_text_, sizeof(osd_text_), "Pick a station first");
    osd_until_ = ticks_ + 3000;
}

void App::draw_bg_panel(Draw &d, const Rect &r) noexcept
{
    const Palette &p = pal_;
    panel(d, r, "Music while gaming (background player)");
    int x = r.x + 18, w = r.w - 36, y = r.y + 46;
    toggle(d, ID_S_BG_ALWAYS, Rect{x, y, w / 2 - 8, 40}, "Always play in background", cfg_.bg_always);
    toggle(d, ID_S_BG_NOTIFY, Rect{x + w / 2 + 8, y, w / 2 - 8, 40}, "Song pop-ups in games", cfg_.bg_notify);
    y += 50;
    button(d, ID_S_BG_HANDOFF, Rect{x, y, w / 2 - 8, 44}, bg_.launching() ? "Starting..." : "Hand off now", true);
    button(d, ID_S_BG_STOP, Rect{x + w / 2 + 8, y, w / 2 - 8, 44}, "Stop background music");
    y += 54;
    char line[200], msg[200];
    bg_.message(msg, sizeof(msg));
    if (bgs_.reachable)
        std::snprintf(line, sizeof(line), "Running%s - phone remote: http://%s:9037",
                      bgs_.audio ? "" : " (no audio output!)", bgs_.ip);
    else
        std::snprintf(line, sizeof(line), "%s", msg[0] ? msg : "Not running - starts via your payload loader (port 9021)");
    d.text_fit(x, y, line, w, p.text_dim, F_SMALL);
}

} // namespace rps
