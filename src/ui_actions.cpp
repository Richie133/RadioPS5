/*
 * RadioPS5 - widget activation (Cross) and list movement for every page.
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
constexpr int kGenreCount = 26; // must match ui_radio.cpp
}

bool App::list_move(int id, int delta) noexcept
{
    auto move = [&](ListState &ls, int count) {
        int n = ls.sel + delta;
        if (n < 0 || n >= count)
            return false;
        ls.sel = n;
        return true;
    };
    switch (id)
    {
    case ID_R_LIST:
        return move(station_list_, static_cast<int>(visible_stations().size()));
    case ID_R_CAT:
        return move(cat_list_, 7);
    case ID_R_GENRES:
    {
        int n = genre_sel_ + delta;
        if (n < 0 || n >= kGenreCount)
            return false;
        genre_sel_ = n;
        return true;
    }
    case ID_M_LIST:
        return move(result_list_, static_cast<int>(result_order_.size()));
    case ID_LIB_FILES:
        return move(local_list_, static_cast<int>(local_.size()));
    case ID_LIB_XFERS:
        return move(xfer_list_, static_cast<int>(slsk_.transfers().size()));
    case ID_C_ROOMS:
        return move(room_list_, static_cast<int>(slsk_.room_list().size()));
    case ID_C_USERS:
        return move(user_list_, static_cast<int>(slsk_.room_users().size()));
    case ID_W_LIST:
        return move(station_list_, static_cast<int>(visible_stations().size()));
    default:
        return false;
    }
}

void App::slsk_sign_in() noexcept
{
    if (!login_user_[0] || !login_pass_[0])
    {
        copy_str(osd_text_, sizeof(osd_text_), "Enter a Soulseek username and password");
        osd_until_ = ticks_ + 2500;
        return;
    }
    copy_str(cfg_.slsk_user, sizeof(cfg_.slsk_user), login_user_);
    copy_str(cfg_.slsk_pass, sizeof(cfg_.slsk_pass), login_pass_);
    copy_str(cfg_.slsk_server, sizeof(cfg_.slsk_server), login_server_);
    save();
    // Optional "host:port" in the server field.
    char host[128];
    copy_str(host, sizeof(host), login_server_);
    std::uint16_t port = 0;
    char *colon = std::strchr(host, ':');
    if (colon)
    {
        *colon = '\0';
        int pn = 0;
        for (const char *q = colon + 1; *q >= '0' && *q <= '9'; ++q)
            pn = pn * 10 + (*q - '0');
        port = static_cast<std::uint16_t>(pn);
    }
    slsk_.login(login_user_, login_pass_, host, port);
}

void App::activate(int id) noexcept
{
    if (id == ID_START)
    {
        menu_open_ = true;
        return;
    }
    if (id >= ID_TASK_BASE && id < static_cast<int>(ID_TASK_BASE) + static_cast<int>(PG_COUNT))
    {
        set_page(id - ID_TASK_BASE);
        return;
    }
    if (id >= ID_R_CATBTN && id < ID_R_CATBTN + 7)
    {
        radio_category(id - ID_R_CATBTN);
        return;
    }
    if (id >= ID_V_MODE && id < static_cast<int>(ID_V_MODE) + static_cast<int>(VIS_COUNT))
    {
        cfg_.vis_mode = id - ID_V_MODE;
        save();
        return;
    }
    if (id >= ID_S_THEME && id < static_cast<int>(ID_S_THEME) + static_cast<int>(TH_COUNT))
    {
        cfg_.theme = id - ID_S_THEME;
        th_ = &theme(cfg_.theme);
        save();
        if (th_->chat_only && page_ != PG_SETTINGS && page_ != PG_CHAT)
            set_page(PG_CHAT);
        return;
    }
    if (id >= ID_FM_PRESET && id < ID_FM_PRESET + 6)
    {
        int i = id - ID_FM_PRESET;
        if (i < static_cast<int>(favorites_.size()) && i < static_cast<int>(dial_.size()))
        {
            fm_freq10_ = dial_[i].freq10;
            fm_settle_ = 0;
        }
        return;
    }
    if (id >= ID_C_AUDIBLE && id < ID_C_AUDIBLE + 10)
    {
        int i = id - ID_C_AUDIBLE;
        if (i < static_cast<int>(favorites_.size()))
            play_station(favorites_[i]);
        return;
    }

    PlayState ps = np_state();
    switch (id)
    {
    // ---- radio ----
    case ID_R_LIST:
    case ID_W_LIST:
    case ID_R_SEND:
    {
        Vec<Station> &v = visible_stations();
        if (station_list_.sel < static_cast<int>(v.size()))
            play_station(v[station_list_.sel]);
        break;
    }
    case ID_R_CAT:
        radio_category(cat_list_.sel);
        if (cat_list_.sel == 5 && !radio_query_[0])
            edit(ID_R_SEARCH, "Search radio-browser.info", radio_query_, sizeof(radio_query_), false);
        break;
    case ID_R_GENRES:
        radio_category(3);
        cat_list_.sel = 3;
        break;
    case ID_R_SEARCH:
        edit(ID_R_SEARCH, "Search radio-browser.info", radio_query_, sizeof(radio_query_), false);
        break;
    case ID_R_SEARCHBTN:
        if (radio_query_[0])
            radio_category(5);
        else
            edit(ID_R_SEARCH, "Search radio-browser.info", radio_query_, sizeof(radio_query_), false);
        break;
    case ID_R_BG:
    case ID_S_BG_HANDOFF:
        handoff();
        break;
    case ID_S_BG_STOP:
        bg_.stop();
        break;
    case ID_S_BG_ALWAYS:
        cfg_.bg_always = !cfg_.bg_always;
        save();
        break;
    case ID_S_BG_NOTIFY:
        cfg_.bg_notify = !cfg_.bg_notify;
        if (bg_.reachable())
            bg_.set_notify(cfg_.bg_notify);
        save();
        break;
    case ID_R_PLAY:
        if (bg_on())
            bg_.toggle_pause();
        else if (ps == PlayState::Playing || ps == PlayState::Buffering || ps == PlayState::Paused)
            player_.toggle_pause();
        else if (has_current_)
            play_station(current_);
        else
            activate(ID_R_LIST);
        break;
    case ID_R_STOP:
        player_.stop();
        bg_.stop();
        fm_tuned_ = -1;
        break;
    case ID_R_PREV:
        if (player_.is_file() && playing_local_ > 0)
            play_local(playing_local_ - 1);
        else
            step_station(-1);
        break;
    case ID_R_NEXT:
        if (player_.is_file() && playing_local_ >= 0 && playing_local_ + 1 < static_cast<int>(local_.size()))
            play_local(playing_local_ + 1);
        else
            step_station(1);
        break;
    case ID_R_FAV:
        if (has_current_)
            toggle_favorite(current_);
        break;
    case ID_R_VOLDN:
        set_vol(player_.volume() - 5);
        cfg_.volume = player_.volume();
        break;
    case ID_R_VOLUP:
        set_vol(player_.volume() + 5);
        cfg_.volume = player_.volume();
        break;

    // ---- fm ----
    case ID_FM_SEEKDN:
    case ID_FM_SEEKUP:
    {
        int dir = id == ID_FM_SEEKUP ? 1 : -1;
        int best = -1;
        for (std::size_t i = 0; i < dial_.size(); ++i)
        {
            int f = dial_[i].freq10;
            if ((dir > 0 && f > fm_freq10_) || (dir < 0 && f < fm_freq10_))
                if (best < 0 || (dir > 0 ? f < dial_[best].freq10 : f > dial_[best].freq10))
                    best = static_cast<int>(i);
        }
        if (best < 0 && dial_.size())
            best = dir > 0 ? 0 : static_cast<int>(dial_.size()) - 1; // wrap
        if (best >= 0)
        {
            fm_freq10_ = dial_[best].freq10;
            fm_settle_ = 0;
        }
        break;
    }
    case ID_FM_POWER:
        fm_active_ = !fm_active_;
        if (!fm_active_)
        {
            player_.set_fm(false, 0);
            if (fm_tuned_ >= 0)
                player_.stop();
            fm_tuned_ = -1;
        }
        break;
    case ID_FM_STATIC:
        cfg_.fm_static = !cfg_.fm_static;
        save();
        break;
    case ID_FM_DIAL:
        activate(ID_FM_SEEKUP);
        break;

    // ---- visualizer ----
    case ID_V_FULL:
        vis_full_ = true;
        break;

    // ---- soulseek login ----
    case ID_L_USER:
    case ID_S_SLSK_USER:
        edit(id, "Soulseek username", login_user_, sizeof(login_user_), false);
        break;
    case ID_L_PASS:
    case ID_S_SLSK_PASS:
        edit(id, "Soulseek password", login_pass_, sizeof(login_pass_), true);
        break;
    case ID_L_SERVER:
    case ID_S_SLSK_SERVER:
        edit(id, "Server (blank = server.slsknet.org:2242)", login_server_, sizeof(login_server_), false);
        break;
    case ID_L_GO:
    case ID_S_SLSK_GO:
        if (slsk_.server_state() == Server::Online && id == ID_S_SLSK_GO)
            slsk_.logout();
        else
            slsk_sign_in();
        break;
    case ID_S_SLSK_AUTO:
        cfg_.slsk_auto = !cfg_.slsk_auto;
        save();
        break;

    // ---- music ----
    case ID_M_QUERY:
        edit(ID_M_QUERY, "Search Soulseek for music", music_query_, sizeof(music_query_), false);
        break;
    case ID_M_SEARCH:
        if (!music_query_[0])
            edit(ID_M_QUERY, "Search Soulseek for music", music_query_, sizeof(music_query_), false);
        else
        {
            // One active search at a time keeps the result list readable.
            while (slsk_.search_tabs().size())
                slsk_.clear_search(slsk_.search_tabs()[0].token);
            slsk_.search(music_query_);
            result_list_.sel = 0;
            result_list_.scroll = 0;
            result_seen_ = static_cast<std::size_t>(-1);
        }
        break;
    case ID_M_CLEAR:
        while (slsk_.search_tabs().size())
            slsk_.clear_search(slsk_.search_tabs()[0].token);
        result_seen_ = static_cast<std::size_t>(-1);
        break;
    case ID_M_LIST:
        if (result_list_.sel < static_cast<int>(result_order_.size()))
        {
            const SearchResult &r = slsk_.results()[result_order_[result_list_.sel]];
            slsk_.download(r);
            const char *base = r.path;
            for (const char *q = r.path; *q; ++q)
                if (*q == '\\' || *q == '/')
                    base = q + 1;
            std::snprintf(osd_text_, sizeof(osd_text_), "Downloading %.60s", base);
            osd_until_ = ticks_ + 2500;
        }
        break;

    // ---- library ----
    case ID_LIB_FILES:
        if (local_list_.sel < static_cast<int>(local_.size()))
            play_local(local_list_.sel);
        break;
    case ID_LIB_RESCAN:
        scan_library();
        break;
    case ID_LIB_XFERS:
    {
        Vec<Transfer> &t = slsk_.transfers();
        if (xfer_list_.sel < static_cast<int>(t.size()) && t[xfer_list_.sel].state == Xfer::Finished &&
            t[xfer_list_.sel].local[0])
        {
            scan_library();
            for (std::size_t i = 0; i < local_.size(); ++i)
                if (std::strcmp(local_[i].path, t[xfer_list_.sel].local) == 0)
                    play_local(static_cast<int>(i));
        }
        break;
    }

    // ---- chat ----
    case ID_C_ROOMS:
        if (room_list_.sel < static_cast<int>(slsk_.room_list().size()))
        {
            if (slsk_.active_room()[0])
                slsk_.leave_room(slsk_.active_room());
            slsk_.join_room(slsk_.room_list()[room_list_.sel].name);
            user_list_.sel = 0;
        }
        break;
    case ID_C_INPUT:
        edit(ID_C_INPUT, "Say something", chat_input_, sizeof(chat_input_), false);
        break;
    case ID_C_SEND:
        if (chat_input_[0])
            send_chat();
        else
            edit(ID_C_INPUT, "Say something", chat_input_, sizeof(chat_input_), false);
        break;
    case ID_C_REFRESH:
        slsk_.request_room_list();
        break;
    case ID_C_ROOMFIELD:
        edit(ID_C_ROOMFIELD, "Join or create a room", room_input_, sizeof(room_input_), false);
        break;
    case ID_C_JOIN:
        if (room_input_[0])
        {
            if (slsk_.active_room()[0])
                slsk_.leave_room(slsk_.active_room());
            slsk_.join_room(room_input_);
        }
        else
            edit(ID_C_ROOMFIELD, "Join or create a room", room_input_, sizeof(room_input_), false);
        break;

    // ---- settings ----
    case ID_S_DAYNIGHT:
        cfg_.daynight = (cfg_.daynight + 1) % 3;
        save();
        break;
    case ID_S_VIS:
        cfg_.vis_mode = (cfg_.vis_mode + 1) % VIS_COUNT;
        save();
        break;
    case ID_S_FMSTATIC:
        cfg_.fm_static = !cfg_.fm_static;
        save();
        break;
    case ID_S_MP3:
        cfg_.mp3_only = !cfg_.mp3_only;
        save();
        radio_category(radio_cat_);
        break;
    case ID_S_CLOCK:
        cfg_.clock24 = !cfg_.clock24;
        save();
        break;
    case ID_S_COUNTRY:
    {
        char cc[4];
        copy_str(cc, sizeof(cc), cfg_.country);
        static char buf[8];
        copy_str(buf, sizeof(buf), cc);
        edit(ID_S_COUNTRY, "Two-letter country code for local stations (US, GB, DE...)", buf, 3, false);
        break;
    }
    case ID_S_SCREENOFF:
        screen_off_ = true;
        break;
    default:
        break;
    }
}

void App::send_chat() noexcept
{
    if (!chat_input_[0])
        return;
    if (slsk_.active_room()[0])
        slsk_.say_room(slsk_.active_room(), chat_input_);
    chat_input_[0] = '\0';
}

} // namespace rps
