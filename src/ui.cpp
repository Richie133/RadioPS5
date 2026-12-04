/*
 * RadioPS5 - desktop shell: wallpaper with day/night sky, taskbar, themed
 * window chrome, start menu, focus navigation and shared widgets.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui.hpp"

#include <cstdio>
#include <cstring>

#include "mathx.hpp"
#include "ui_ids.hpp"

namespace rps
{
namespace
{
constexpr int kTaskbarH = 56;
constexpr int kTaskbarY = kScreenH - kTaskbarH;

const char *kPageNames[PG_COUNT] = {"Radio", "FM Tuner", "Visualizer", "Music Search",
                                    "Library", "Chat Rooms", "Settings"};
const int kPageGlyph[PG_COUNT] = {G_RADIO, G_DIAL, G_VIS, G_SEARCH, G_FOLDER, G_CHAT, G_GEAR};

std::uint32_t *g_wall = nullptr;
int g_wall_key = -1;

constexpr int MA_PAGE0 = 0; // +page
enum MenuAction
{
    MA_THEME = 20,
    MA_DAYNIGHT,
    MA_SCREENOFF,
    MA_STOP,
    MA_VISFULL,
    MA_HANDOFF,
};
struct MenuEntry
{
    int action;
    const char *label;
};
const MenuEntry kMenu[] = {
    {MA_PAGE0 + PG_RADIO, "Radio stations"},   {MA_PAGE0 + PG_FM, "FM tuner"},
    {MA_PAGE0 + PG_VIS, "Visualizer"},         {MA_PAGE0 + PG_MUSIC, "Music search (Soulseek)"},
    {MA_PAGE0 + PG_LIBRARY, "Library & downloads"}, {MA_PAGE0 + PG_CHAT, "Chat rooms"},
    {MA_PAGE0 + PG_SETTINGS, "Settings"},      {MA_THEME, "Theme"},
    {MA_DAYNIGHT, "Day / night"},              {MA_VISFULL, "Full-screen visualizer"},
    {MA_HANDOFF, "Keep playing in games"},     {MA_SCREENOFF, "Screen off (background play)"},
    {MA_STOP, "Stop playback"},
};
constexpr int kMenuCount = static_cast<int>(sizeof(kMenu) / sizeof(kMenu[0]));

const char *kDayNight[3] = {"Auto (console clock)", "Always day", "Always night"};
} // namespace

App::App(Player &player, BgPlayer &bg, RadioBrowser &browser, SlskClient &slsk) noexcept
    : player_(player), bg_(bg), browser_(browser), slsk_(slsk)
{
    th_ = &theme(0);
}

void App::init() noexcept
{
    settings_load(cfg_);
    if (cfg_.theme < 0 || cfg_.theme >= TH_COUNT)
        cfg_.theme = 0;
    th_ = &theme(cfg_.theme);
    player_.set_volume(cfg_.volume);
    fm_freq10_ = cfg_.fm_freq10;
    stations_load("favorites.tsv", favorites_);
    stations_load("recent.tsv", recent_);
    copy_str(login_user_, sizeof(login_user_), cfg_.slsk_user);
    copy_str(login_pass_, sizeof(login_pass_), cfg_.slsk_pass);
    copy_str(login_server_, sizeof(login_server_), cfg_.slsk_server);
    radio_category(favorites_.size() ? 0 : 1);
    if (cfg_.slsk_auto && cfg_.slsk_user[0] && cfg_.slsk_pass[0])
        slsk_sign_in();
    if (th_->chat_only)
        page_ = PG_CHAT;
    focus_ = page_ == PG_CHAT ? ID_C_ROOMS : ID_R_LIST;
    scan_library();
}

void App::save() noexcept
{
    cfg_.volume = player_.volume();
    cfg_.fm_freq10 = fm_freq10_;
    settings_save(cfg_);
}

bool App::page_visible(int p) const noexcept
{
    if (th_->chat_only)
        return p == PG_CHAT || p == PG_SETTINGS;
    return true;
}

void App::set_page(int p) noexcept
{
    if (p < 0 || p >= PG_COUNT || !page_visible(p))
        return;
    page_ = p;
    switch (p)
    {
    case PG_RADIO:
        focus_ = ID_R_LIST;
        break;
    case PG_FM:
        focus_ = ID_FM_DIAL;
        fm_active_ = true;
        fm_build_dial();
        break;
    case PG_VIS:
        focus_ = ID_V_MODE + cfg_.vis_mode;
        break;
    case PG_MUSIC:
        focus_ = slsk_.server_state() == Server::Online ? ID_M_QUERY : ID_L_USER;
        break;
    case PG_LIBRARY:
        focus_ = ID_LIB_FILES;
        scan_library();
        break;
    case PG_CHAT:
        focus_ = slsk_.server_state() == Server::Online ? ID_C_ROOMS : ID_L_USER;
        if (slsk_.server_state() == Server::Online && !slsk_.room_list().size())
            slsk_.request_room_list();
        break;
    case PG_SETTINGS:
        focus_ = ID_S_THEME + cfg_.theme;
        break;
    default:
        break;
    }
    if (p != PG_FM && fm_active_)
    {
        fm_active_ = false;
        player_.set_fm(false, 0);
    }
}

// ------------------------------------------------------------------ input

void App::add_item(int id, const Rect &r, int kind) noexcept
{
    FocusItem &it = items_.push_blank();
    it.id = id;
    it.rect = r;
    it.kind = kind;
}

FocusItem *App::find(int id) noexcept
{
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (items_[i].id == id)
            return &items_[i];
    return nullptr;
}

void App::navigate(int dir) noexcept
{
    FocusItem *cur = find(focus_);
    if (!cur)
    {
        if (items_.size())
            focus_ = items_[0].id;
        return;
    }
    int cx = cur->rect.x + cur->rect.w / 2;
    int cy = cur->rect.y + cur->rect.h / 2;
    long best = 0x7fffffff;
    int best_id = -1;
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        const FocusItem &it = items_[i];
        if (it.id == focus_)
            continue;
        // Measure from the nearest edge so wide/tall widgets behave.
        int ix = it.rect.x + it.rect.w / 2;
        int iy = it.rect.y + it.rect.h / 2;
        int dx = ix - cx, dy = iy - cy;
        bool ok = false;
        long primary = 0, cross = 0;
        if (dir == 0)
        {
            ok = it.rect.y + it.rect.h <= cur->rect.y + 4 || dy < -cur->rect.h / 2;
            primary = cur->rect.y - (it.rect.y + it.rect.h);
            cross = dx < 0 ? -dx : dx;
        }
        else if (dir == 1)
        {
            ok = it.rect.y >= cur->rect.y + cur->rect.h - 4 || dy > cur->rect.h / 2;
            primary = it.rect.y - (cur->rect.y + cur->rect.h);
            cross = dx < 0 ? -dx : dx;
        }
        else if (dir == 2)
        {
            ok = it.rect.x + it.rect.w <= cur->rect.x + 4 || dx < -cur->rect.w / 2;
            primary = cur->rect.x - (it.rect.x + it.rect.w);
            cross = dy < 0 ? -dy : dy;
        }
        else
        {
            ok = it.rect.x >= cur->rect.x + cur->rect.w - 4 || dx > cur->rect.w / 2;
            primary = it.rect.x - (cur->rect.x + cur->rect.w);
            cross = dy < 0 ? -dy : dy;
        }
        if (!ok)
            continue;
        if (primary < 0)
            primary = 0;
        long score = primary * 2 + cross * 3;
        if (score < best)
        {
            best = score;
            best_id = it.id;
        }
    }
    if (best_id >= 0)
        focus_ = best_id;
}

void App::edit(int id, const char *title, char *buf, int cap, bool password) noexcept
{
    editing_ = id;
    keyboard_.open(title, buf, cap - 1, password);
}

void App::apply_keyboard() noexcept
{
    const char *t = keyboard_.text();
    int id = editing_;
    editing_ = 0;
    switch (id)
    {
    case ID_R_SEARCH:
        copy_str(radio_query_, sizeof(radio_query_), t);
        if (radio_query_[0])
            radio_category(5);
        break;
    case ID_M_QUERY:
        copy_str(music_query_, sizeof(music_query_), t);
        if (music_query_[0] && slsk_.server_state() == Server::Online)
            activate(ID_M_SEARCH);
        break;
    case ID_L_USER:
    case ID_S_SLSK_USER:
        copy_str(login_user_, sizeof(login_user_), t);
        break;
    case ID_L_PASS:
    case ID_S_SLSK_PASS:
        copy_str(login_pass_, sizeof(login_pass_), t);
        break;
    case ID_L_SERVER:
    case ID_S_SLSK_SERVER:
        copy_str(login_server_, sizeof(login_server_), t);
        break;
    case ID_C_INPUT:
        copy_str(chat_input_, sizeof(chat_input_), t);
        if (chat_input_[0])
            send_chat();
        break;
    case ID_C_ROOMFIELD:
        copy_str(room_input_, sizeof(room_input_), t);
        if (room_input_[0])
            activate(ID_C_JOIN);
        break;
    case ID_S_COUNTRY:
    {
        char cc[4] = {};
        for (int i = 0; i < 2 && t[i]; ++i)
            cc[i] = (t[i] >= 'a' && t[i] <= 'z') ? static_cast<char>(t[i] - 32) : t[i];
        if (cc[0] && cc[1])
        {
            copy_str(cfg_.country, sizeof(cfg_.country), cc);
            save();
            dial_.clear();
        }
        break;
    }
    default:
        break;
    }
}

void App::handle_input(const PadState &pad) noexcept
{
    std::uint32_t p = pad.pressed;
    if (screen_off_)
    {
        if (p)
            screen_off_ = false;
        return;
    }
    if (vis_full_)
    {
        if (p & (kPadCircle | kPadTouchpad | kPadOptions))
            vis_full_ = false;
        if (p & kPadCross)
            cfg_.vis_mode = (cfg_.vis_mode + 1) % VIS_COUNT;
        if (p & kPadR2)
            set_vol(player_.volume() + 5);
        if (p & kPadL2)
            set_vol(player_.volume() - 5);
        return;
    }
    if (menu_open_)
    {
        if (p & kPadUp)
            menu_sel_ = (menu_sel_ + kMenuCount - 1) % kMenuCount;
        if (p & kPadDown)
            menu_sel_ = (menu_sel_ + 1) % kMenuCount;
        int dir = (p & kPadRight) ? 1 : (p & kPadLeft) ? -1 : 0;
        int act = kMenu[menu_sel_].action;
        if (dir && act == MA_THEME)
        {
            cfg_.theme = (cfg_.theme + TH_COUNT + dir) % TH_COUNT;
            th_ = &theme(cfg_.theme);
            g_wall_key = -1;
            if (!page_visible(page_))
                set_page(PG_CHAT);
            save();
        }
        if (dir && act == MA_DAYNIGHT)
        {
            cfg_.daynight = (cfg_.daynight + 3 + dir) % 3;
            g_wall_key = -1;
            save();
        }
        if (p & kPadCross)
        {
            if (act < MA_THEME)
            {
                set_page(act - MA_PAGE0);
                menu_open_ = false;
            }
            else if (act == MA_THEME)
            {
                cfg_.theme = (cfg_.theme + 1) % TH_COUNT;
                th_ = &theme(cfg_.theme);
                g_wall_key = -1;
                if (!page_visible(page_))
                    set_page(PG_CHAT);
                save();
            }
            else if (act == MA_DAYNIGHT)
            {
                cfg_.daynight = (cfg_.daynight + 1) % 3;
                g_wall_key = -1;
                save();
            }
            else if (act == MA_SCREENOFF)
            {
                screen_off_ = true;
                menu_open_ = false;
            }
            else if (act == MA_HANDOFF)
            {
                handoff();
                menu_open_ = false;
            }
            else if (act == MA_STOP)
            {
                player_.stop();
                bg_.stop();
                fm_tuned_ = -1;
                menu_open_ = false;
            }
            else if (act == MA_VISFULL)
            {
                vis_full_ = true;
                menu_open_ = false;
            }
        }
        if (p & (kPadCircle | kPadOptions))
            menu_open_ = false;
        return;
    }

    // Global shortcuts.
    if (p & kPadOptions)
    {
        menu_open_ = true;
        return;
    }
    if (p & kPadR3)
    {
        screen_off_ = true;
        return;
    }
    if (p & kPadTouchpad)
    {
        vis_full_ = true;
        return;
    }
    if (p & kPadL3)
    {
        player_.set_muted(!player_.muted());
        copy_str(osd_text_, sizeof(osd_text_), player_.muted() ? "Muted" : "Sound on");
        osd_until_ = ticks_ + 1500;
    }
    if (p & (kPadR2 | kPadL2))
    {
        set_vol(player_.volume() + ((p & kPadR2) ? 5 : -5));
        std::snprintf(osd_text_, sizeof(osd_text_), "Volume %d%%", player_.volume());
        osd_until_ = ticks_ + 1500;
        cfg_.volume = player_.volume();
    }
    if (p & (kPadL1 | kPadR1))
    {
        int dir = (p & kPadR1) ? 1 : -1;
        int np = page_;
        for (int i = 0; i < PG_COUNT; ++i)
        {
            np = (np + PG_COUNT + dir) % PG_COUNT;
            if (page_visible(np))
                break;
        }
        set_page(np);
        return;
    }

    // FM dial owns left/right while focused.
    if (page_ == PG_FM && focus_ == ID_FM_DIAL && (p & (kPadLeft | kPadRight)))
    {
        fm_freq10_ += (p & kPadRight) ? 1 : -1;
        if (fm_freq10_ < 875)
            fm_freq10_ = 1080;
        if (fm_freq10_ > 1080)
            fm_freq10_ = 875;
        fm_settle_ = ticks_;
        p &= ~(kPadLeft | kPadRight);
    }

    FocusItem *cur = find(focus_);
    bool on_list = cur && cur->kind == FK_LIST;
    if (p & kPadUp)
    {
        if (!(on_list && list_move(focus_, -1)))
            navigate(0);
    }
    if (p & kPadDown)
    {
        if (!(on_list && list_move(focus_, 1)))
            navigate(1);
    }
    if (p & kPadLeft)
        navigate(2);
    if (p & kPadRight)
        navigate(3);
    if (p & kPadCross)
        activate(focus_);
    if (p & kPadSquare)
        square_action();
    if (p & kPadTriangle)
        triangle_action();
    if (p & kPadCircle)
    {
        // Back to the page's main list.
        if (page_ == PG_RADIO)
            focus_ = ID_R_LIST;
    }
}

void App::square_action() noexcept
{
    if (page_ == PG_RADIO || page_ == PG_FM || page_ == PG_VIS)
    {
        if (page_ == PG_RADIO && focus_ == ID_R_LIST)
        {
            Vec<Station> &v = visible_stations();
            if (station_list_.sel < static_cast<int>(v.size()))
                toggle_favorite(v[station_list_.sel]);
        }
        else if (has_current_)
            toggle_favorite(current_);
    }
    else if (page_ == PG_LIBRARY)
        scan_library();
}

void App::triangle_action() noexcept
{
    switch (page_)
    {
    case PG_RADIO:
        edit(ID_R_SEARCH, "Search radio-browser.info", radio_query_, sizeof(radio_query_), false);
        break;
    case PG_MUSIC:
        if (slsk_.server_state() == Server::Online)
            edit(ID_M_QUERY, "Search Soulseek for music", music_query_, sizeof(music_query_), false);
        break;
    case PG_CHAT:
        if (slsk_.server_state() == Server::Online)
            edit(ID_C_INPUT, "Say something", chat_input_, sizeof(chat_input_), false);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ state

void App::poll_state() noexcept
{
    ticks_ = now_ms();
    ++frame_no_;
    if (frame_no_ % 30 == 1)
        now_ = local_time();
    float hour = static_cast<float>(now_.hour) + static_cast<float>(now_.minute) / 60.f;
    amb_ = ambient_for(hour, cfg_.daynight);
    th_ = &theme(cfg_.theme);
    pal_ = palette_for(*th_, amb_);

    bg_.status(bgs_);

    if (browser_.generation() != listing_gen_)
    {
        listing_gen_ = browser_.generation();
        browser_.snapshot(listing_);
        station_list_.sel = 0;
        station_list_.scroll = 0;
        if (page_ == PG_FM)
            fm_build_dial();
    }

    // Visualizer feed.
#ifdef RPS_DEBUG
    if (!debug_audio_)
#endif
        player_.vis_snapshot(vis_samples_);
    vis_.update(vis_samples_);

    // Track history (ICY titles) for the messenger "conversation".
    char title[256];
    np_info(nullptr, 0, title, sizeof(title), nullptr, 0);
    if (title[0] && std::strcmp(title, last_title_) != 0)
    {
        copy_str(last_title_, sizeof(last_title_), title);
        if (track_log_.size() >= 60)
            track_log_.remove_at(0);
        TrackLine &tl = track_log_.push_blank();
        if (cfg_.clock24)
            std::snprintf(tl.time, sizeof(tl.time), "%02d:%02d", now_.hour, now_.minute);
        else
            std::snprintf(tl.time, sizeof(tl.time), "%d:%02d %s", (now_.hour + 11) % 12 + 1,
                          now_.minute, now_.hour < 12 ? "AM" : "PM");
        copy_str(tl.text, sizeof(tl.text), title);
    }

    // Library auto-advance when a local track ends.
    if (player_.is_file() && playing_local_ >= 0 && player_.state() == PlayState::Stopped &&
        last_play_gen_ == player_.generation())
    {
        last_play_gen_ = -1;
        if (playing_local_ + 1 < static_cast<int>(local_.size()))
            play_local(playing_local_ + 1);
        else
            playing_local_ = -1;
    }

    if (page_ == PG_MUSIC)
        rebuild_results();
    if (page_ == PG_FM)
        fm_update();
    if (page_ == PG_LIBRARY && ticks_ - last_scan_ > 5000)
        scan_library();
}

// ------------------------------------------------------------------ frame

void App::frame(const PadState &pad) noexcept
{
    poll_state();
    if (keyboard_.is_open())
    {
        keyboard_.handle(pad);
        bool ok = false;
        if (keyboard_.consume_done(ok) && ok)
            apply_keyboard();
        else if (!keyboard_.is_open())
            editing_ = 0;
    }
    else
        handle_input(pad);

    Draw d;
    if (screen_off_)
    {
        draw_screen_off(d);
        return;
    }
    if (vis_full_)
    {
        draw_vis_full(d);
        return;
    }
    items_.clear();
    draw_desktop(d);
    Rect outer = th_->chat_only ? Rect{410, 34, 1100, 960} : Rect{44, 26, 1832, 972};
    char title[96];
    std::snprintf(title, sizeof(title), "RadioPS5 - %s", kPageNames[page_]);
    Rect client = draw_window(d, outer, title);
    d.set_clip(client);
    draw_page(d, client);
    d.reset_clip();
    draw_taskbar(d);
    if (!find(focus_) && items_.size())
        focus_ = items_[0].id;
    if (menu_open_)
        draw_menu(d);
    draw_osd(d);
    if (keyboard_.is_open())
        keyboard_.draw(d, pal_, *th_);
}

void App::draw_page(Draw &d, const Rect &c) noexcept
{
    switch (page_)
    {
    case PG_RADIO:
        if (th_->chrome == CH_MSN || th_->chrome == CH_YAHOO)
            draw_radio_messenger(d, c, th_->chrome == CH_YAHOO);
        else
            draw_radio(d, c);
        break;
    case PG_FM:
        draw_fm(d, c);
        break;
    case PG_VIS:
        if (th_->chrome == CH_WINAMP)
            draw_winamp(d, c);
        else
            draw_vis(d, c);
        break;
    case PG_MUSIC:
        draw_music(d, c);
        break;
    case PG_LIBRARY:
        draw_library(d, c);
        break;
    case PG_CHAT:
        draw_chat(d, c);
        break;
    case PG_SETTINGS:
        draw_settings(d, c);
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ desktop

void App::draw_desktop(Draw &d) noexcept
{
    int key = cfg_.theme * 100000 + now_.hour * 100 + now_.minute / 5 * 5 + cfg_.daynight * 10000000;
    if (!g_wall)
        g_wall = new std::uint32_t[static_cast<std::size_t>(kScreenW) * kScreenH];
    std::uint32_t *bb = back_buffer();
    if (key == g_wall_key)
    {
        std::memcpy(bb, g_wall, static_cast<std::size_t>(kScreenW) * kScreenH * 4);
        return;
    }
    g_wall_key = key;
    // Sky.
    d.vgrad(Rect{0, 0, kScreenW, kScreenH * 3 / 4}, amb_.sky_top, amb_.sky_bottom);
    d.vgrad(Rect{0, kScreenH * 3 / 4, kScreenW, kScreenH / 4}, amb_.sky_bottom,
            darken(amb_.horizon, 40));
    // Stars at night.
    if (amb_.night > 40)
    {
        Rng rng;
        rng.s = 0x1234567u;
        for (int i = 0; i < 420; ++i)
        {
            int x = static_cast<int>(rng.next() % kScreenW);
            int y = static_cast<int>(rng.next() % (kScreenH * 2 / 3));
            int b = 120 + static_cast<int>(rng.next() % 136);
            int a = b * amb_.night / 256;
            d.blend(x, y, rgb(255, 255, 240), a);
            if ((rng.next() & 15) == 0)
            {
                d.blend(x + 1, y, rgb(255, 255, 240), a / 2);
                d.blend(x, y + 1, rgb(255, 255, 240), a / 2);
                d.blend(x - 1, y, rgb(255, 255, 240), a / 2);
                d.blend(x, y - 1, rgb(255, 255, 240), a / 2);
            }
        }
    }
    // Sun or moon along an arc across the sky.
    float h = amb_.hour;
    bool sun = h >= 5.5f && h <= 19.5f;
    float t = sun ? (h - 5.5f) / 14.f : (h < 12.f ? (h + 4.5f) / 10.f : (h - 19.5f) / 10.f);
    int cx = static_cast<int>(160 + t * (kScreenW - 320));
    int cy = static_cast<int>(kScreenH * 0.62f - msin(t * kPi) * kScreenH * 0.48f);
    if (sun)
    {
        for (int r = 140; r > 30; r -= 10)
            d.disc(cx, cy, r, mix(hex(0xfff2b0), amb_.horizon, 100), 10);
        d.disc(cx, cy, 34, hex(0xfff7d6));
    }
    else
    {
        for (int r = 90; r > 30; r -= 10)
            d.disc(cx, cy, r, hex(0xbcd0ff), 8);
        d.disc(cx, cy, 28, hex(0xeef2ff));
        d.disc(cx + 11, cy - 6, 24, mix(amb_.sky_top, amb_.sky_bottom, 60)); // crescent
    }
    // Vista/Win7-style light swooshes tinted by the theme accent.
    std::uint32_t sw = mix(th_->day.accent2, hex(0xffffff), 120);
    for (int band = 0; band < 3; ++band)
    {
        float amp = 70.f + band * 30.f;
        float base = kScreenH * (0.58f + band * 0.07f);
        float phase = band * 1.7f;
        for (int x = 0; x < kScreenW; x += 2)
        {
            float fx = static_cast<float>(x) / kScreenW;
            float y = base + msin(fx * 3.1f + phase) * amp - fx * 120.f;
            int thick = 26 + band * 8;
            for (int k = -thick; k <= thick; ++k)
            {
                int a = (thick - (k < 0 ? -k : k)) * (34 - band * 8) / thick;
                if (a > 0)
                {
                    d.blend(x, static_cast<int>(y) + k, sw, a);
                    d.blend(x + 1, static_cast<int>(y) + k, sw, a);
                }
            }
        }
    }
    // Rolling hills silhouette.
    std::uint32_t hill = mix(darken(amb_.sky_bottom, 150), hex(0x0b1a10), 90);
    for (int x = 0; x < kScreenW; ++x)
    {
        float fx = static_cast<float>(x) / kScreenW;
        int y = static_cast<int>(kScreenH * 0.86f + msin(fx * 5.0f + 1.0f) * 30.f + msin(fx * 13.f) * 9.f);
        d.vline(x, y, kScreenH - y, hill);
    }
    std::memcpy(g_wall, bb, static_cast<std::size_t>(kScreenW) * kScreenH * 4);
}

// ------------------------------------------------------------------ taskbar

void App::draw_taskbar(Draw &d) noexcept
{
    Rect tb{0, kTaskbarY, kScreenW, kTaskbarH};
    std::uint32_t top = pal_.taskbar_top, bot = pal_.taskbar_bot;
    // Glass: let the wallpaper bleed through a bit.
    d.fill_alpha(tb, bot, 200);
    d.vgrad(Rect{0, kTaskbarY, kScreenW, kTaskbarH / 2}, lighten(top, 40), top);
    d.fill_alpha(Rect{0, kTaskbarY, kScreenW, kTaskbarH / 2}, bot, 60);
    d.hline(0, kTaskbarY, kScreenW, lighten(top, 120));
    d.hline(0, kTaskbarY + 1, kScreenW, darken(top, 60));

    // Start orb.
    Rect orb{14, kTaskbarY + 3, 50, 50};
    bool orb_focus = focused(ID_START);
    d.disc(orb.x + 25, orb.y + 25, 25, darken(th_->day.accent, 80));
    d.disc(orb.x + 25, orb.y + 25, 23, menu_open_ || orb_focus ? lighten(th_->day.accent, 60) : th_->day.accent);
    d.disc(orb.x + 25, orb.y + 17, 15, rgb(255, 255, 255), 70);
    glyph(d, orb.x + 25, orb.y + 26, 26, G_RADIO, rgb(255, 255, 255));
    add_item(ID_START, orb, FK_BUTTON);

    // Page buttons (pinned apps).
    int x = 84;
    for (int pgi = 0; pgi < PG_COUNT; ++pgi)
    {
        if (!page_visible(pgi))
            continue;
        Rect b{x, kTaskbarY + 4, 190, 48};
        bool active = pgi == page_;
        bool f = focused(ID_TASK_BASE + pgi);
        if (active || f)
        {
            d.round_vgrad(b, 4, lighten(top, active ? 110 : 70), lighten(bot, active ? 60 : 30), active ? 170 : 120);
            d.round_frame(b, 4, rgb(255, 255, 255), 110);
        }
        glyph(d, b.x + 26, b.y + 24, 26, kPageGlyph[pgi], pal_.taskbar_text);
        d.text_fit(b.x + 48, b.y + 14, kPageNames[pgi], b.w - 54, pal_.taskbar_text, F_BODY);
        add_item(ID_TASK_BASE + pgi, b, FK_BUTTON);
        x += 196;
    }

    // Tray: now playing ticker, volume, clock.
    int tray_x = kScreenW - 520;
    d.fill_alpha(Rect{tray_x, kTaskbarY + 2, 520, kTaskbarH - 2}, rgb(0, 0, 0), 40);
    d.vline(tray_x, kTaskbarY + 6, kTaskbarH - 12, lighten(top, 80));
    char st[160], title[256];
    np_info(st, sizeof(st), title, sizeof(title), nullptr, 0);
    PlayState ps = np_state();
    glyph(d, tray_x + 22, kTaskbarY + 28, 20,
          ps == PlayState::Playing ? G_NOTE : (ps == PlayState::Paused ? G_PAUSE : G_STOP), pal_.taskbar_text);
    const char *line1 = st[0] ? st : "Nothing playing";
    d.text_fit(tray_x + 40, kTaskbarY + 8, line1, 250, pal_.taskbar_text, F_SMALL);
    const char *line2 = title[0] ? title : (ps == PlayState::Buffering ? "Buffering..." : (ps == PlayState::Connecting ? "Connecting..." : ""));
    d.text_fit(tray_x + 40, kTaskbarY + 28, line2, 250, lighten(pal_.taskbar_text, 0), F_SMALL);
    // Volume
    glyph(d, tray_x + 300, kTaskbarY + 28, 22, G_VOL, pal_.taskbar_text);
    int vol = player_.muted() ? 0 : player_.volume();
    for (int i = 0; i < 5; ++i)
    {
        int bh = 6 + i * 4;
        bool on = vol > i * 20;
        d.fill(Rect{tray_x + 322 + i * 7, kTaskbarY + 40 - bh, 5, bh}, on ? pal_.taskbar_text : darken(pal_.taskbar_text, 160));
    }
    // Clock.
    char t1[16], t2[16];
    if (cfg_.clock24)
        std::snprintf(t1, sizeof(t1), "%02d:%02d", now_.hour, now_.minute);
    else
        std::snprintf(t1, sizeof(t1), "%d:%02d %s", (now_.hour + 11) % 12 + 1, now_.minute, now_.hour < 12 ? "AM" : "PM");
    std::snprintf(t2, sizeof(t2), "%d/%d/%04d", now_.month, now_.day, now_.year);
    int cw = Draw::text_width(t1, F_BODY);
    d.text(kScreenW - 20 - 120 + (120 - cw) / 2, kTaskbarY + 6, t1, pal_.taskbar_text, F_BODY);
    int dw = Draw::text_width(t2, F_SMALL);
    d.text(kScreenW - 20 - 120 + (120 - dw) / 2, kTaskbarY + 30, t2, pal_.taskbar_text, F_SMALL);
    // Day/night badge (sun or moon) next to the clock.
    int bxs = tray_x + 372, bys = kTaskbarY + 28;
    if (amb_.night > 128)
    {
        d.disc(bxs, bys, 9, hex(0xeef2ff));
        d.disc(bxs + 4, bys - 3, 8, mix(pal_.taskbar_top, pal_.taskbar_bot, 128));
    }
    else
    {
        d.disc(bxs, bys, 7, hex(0xffd84a));
        for (int i = 0; i < 8; ++i)
        {
            float a = i * kPi / 4;
            d.line(bxs + 9 * mcos(a), bys + 9 * msin(a), bxs + 12 * mcos(a), bys + 12 * msin(a), 1.6f, hex(0xffd84a));
        }
    }
}

// ------------------------------------------------------------------ chrome

Rect App::draw_window(Draw &d, const Rect &o, const char *title) noexcept
{
    const Palette &p = pal_;
    int r = th_->radius;
    switch (th_->chrome)
    {
    case CH_AERO:
    default:
    {
        d.shadow(o, r + 2, 14, 90);
        // Translucent glass frame tinted by the sky.
        d.round_vgrad(o, r + 2, mix(p.title_top, amb_.sky_top, 70), mix(p.title_bot, amb_.sky_bottom, 70), 215);
        d.round_vgrad(Rect{o.x + 1, o.y + 1, o.w - 2, 34}, r + 1, rgb(255, 255, 255), p.title_top, 70);
        d.round_frame(o, r + 2, darken(p.border, 40), 255);
        d.round_frame(o.inset(1), r + 1, rgb(255, 255, 255), 90);
        d.text_shadow(o.x + 46, o.y + 11, title, p.title_text, lighten(p.title_text, 220), F_BOLD);
        glyph(d, o.x + 24, o.y + 21, 20, G_RADIO, p.title_text);
        // Caption buttons.
        int bx = o.x + o.w - 150;
        d.round_vgrad(Rect{bx, o.y + 1, 44, 22}, 4, lighten(p.title_top, 80), p.title_bot, 200);
        d.round_vgrad(Rect{bx + 44, o.y + 1, 44, 22}, 4, lighten(p.title_top, 80), p.title_bot, 200);
        d.round_vgrad(Rect{bx + 88, o.y + 1, 52, 22}, 4, hex(0xe8a093), hex(0xc4402a), 255);
        d.hline(bx + 16, o.y + 15, 12, p.title_text);
        d.frame(Rect{bx + 60, o.y + 7, 12, 10}, p.title_text);
        d.line(static_cast<float>(bx + 108), static_cast<float>(o.y + 6), static_cast<float>(bx + 120), static_cast<float>(o.y + 17), 2.f, rgb(255, 255, 255));
        d.line(static_cast<float>(bx + 120), static_cast<float>(o.y + 6), static_cast<float>(bx + 108), static_cast<float>(o.y + 17), 2.f, rgb(255, 255, 255));
        Rect c{o.x + 8, o.y + 42, o.w - 16, o.h - 50};
        d.fill(c, p.body);
        d.frame(Rect{c.x - 1, c.y - 1, c.w + 2, c.h + 2}, darken(p.border, 20));
        return c;
    }
    case CH_RADIO:
    {
        d.shadow(o, r, 16, 120);
        // Walnut cabinet with procedural grain.
        std::uint32_t wood = mix(hex(0x5b3417), hex(0x2b1709), amb_.night / 3);
        d.round_fill(o, r + 6, wood);
        for (int y = o.y; y < o.y + o.h; y += 3)
        {
            float f = msin(static_cast<float>(y) * 0.045f) * 0.5f + msin(static_cast<float>(y) * 0.13f + 1.3f) * 0.5f;
            int a = static_cast<int>(28 + f * 26);
            d.fill_alpha(Rect{o.x + 6, y, o.w - 12, 1}, f > 0 ? hex(0x8a5a30) : hex(0x1a0d04), a);
        }
        d.round_frame(o, r + 6, hex(0x140a03));
        d.round_frame(o.inset(2), r + 4, hex(0xa5713f), 90);
        // Brass name plate.
        Rect plate{o.x + o.w / 2 - 260, o.y + 8, 520, 34};
        d.round_vgrad(plate, 6, hex(0xf1d58a), hex(0x9b7429));
        d.round_frame(plate, 6, hex(0x5a3f10));
        d.text_center(plate, title, hex(0x3a2405), F_BOLD);
        // Speaker grilles on the cabinet edge.
        for (int i = 0; i < 6; ++i)
        {
            d.disc(o.x + 30 + i * 22, o.y + 25, 5, hex(0x1a0d04));
            d.disc(o.x + o.w - 30 - i * 22, o.y + 25, 5, hex(0x1a0d04));
        }
        Rect c{o.x + 18, o.y + 52, o.w - 36, o.h - 70};
        d.round_fill(Rect{c.x - 4, c.y - 4, c.w + 8, c.h + 8}, 6, hex(0x2b1709));
        // Brushed metal faceplate behind the content.
        d.vgrad(c, lighten(p.body, 30), p.body);
        return c;
    }
    case CH_MSN:
    {
        d.shadow(o, r + 2, 14, 80);
        d.round_vgrad(o, r + 4, p.title_top, mix(p.title_bot, p.body, 60));
        d.round_frame(o, r + 4, p.border);
        // Top band with a soft wave.
        Rect band{o.x + 1, o.y + 1, o.w - 2, 58};
        d.round_vgrad(band, r + 3, lighten(p.title_top, 90), p.title_top);
        for (int x = band.x; x < band.x + band.w; x += 2)
        {
            float fx = static_cast<float>(x - band.x) / band.w;
            int y = band.y + 40 + static_cast<int>(msin(fx * 6.2f) * 8);
            d.fill_alpha(Rect{x, y, 2, band.y + band.h - y}, p.accent, 40);
        }
        d.text(o.x + 20, o.y + 10, "RadioPS5", p.title_text, F_TITLE);
        d.text(o.x + 20 + Draw::text_width("RadioPS5", F_TITLE) + 10, o.y + 18, "Live Radio Messenger", p.text_dim, F_SMALL);
        d.text(o.x + o.w - 30 - Draw::text_width(title, F_SMALL), o.y + 20, title, p.title_text, F_SMALL);
        Rect c{o.x + 10, o.y + 64, o.w - 20, o.h - 74};
        d.round_fill(c, 6, p.body);
        d.round_frame(c, 6, p.panel_line);
        return c;
    }
    case CH_YAHOO:
    {
        d.shadow(o, r, 14, 100);
        d.round_vgrad(o, r + 2, p.title_top, p.title_bot);
        d.round_frame(o, r + 2, p.border);
        // Menu bar.
        const char *menus[] = {"Conversation", "Edit", "View", "Actions", "Help"};
        int mx = o.x + 14;
        for (const char *m : menus)
        {
            d.text(mx, o.y + 8, m, p.title_text, F_SMALL);
            mx += Draw::text_width(m, F_SMALL) + 18;
        }
        d.text(o.x + o.w - 20 - Draw::text_width(title, F_SMALL), o.y + 8, title, lighten(p.title_text, 0), F_SMALL);
        Rect c{o.x + 6, o.y + 30, o.w - 12, o.h - 36};
        d.fill(c, p.body);
        return c;
    }
    case CH_XFIRE:
    {
        d.shadow(o, 6, 16, 140);
        d.round_vgrad(o, 8, hex(0x3a3f45), hex(0x0d0f12));
        d.round_frame(o, 8, hex(0x000000));
        d.round_frame(o.inset(2), 7, hex(0x6b737c), 120);
        // Title + logo-ish wordmark (text only).
        d.text(o.x + 24, o.y + 8, "XFIRE", hex(0xb8c2cc), F_TITLE);
        d.text(o.x + 124, o.y + 16, "mode - chat rooms only", hex(0x7f8a96), F_SMALL);
        Rect mn{o.x + o.w - 54, o.y + 8, 36, 24};
        d.round_vgrad(mn, 4, hex(0x4a525c), hex(0x1b1f24));
        d.round_frame(mn, 4, hex(0x8a96a2));
        d.hline(mn.x + 10, mn.y + 15, 16, hex(0xdfe6ee));
        // Blue accent rails.
        d.fill(Rect{o.x + 10, o.y + 42, o.w - 20, 3}, hex(0x2f6fd0));
        d.fill(Rect{o.x + 10, o.y + o.h - 62, o.w - 20, 3}, hex(0x2f6fd0));
        Rect c{o.x + 12, o.y + 48, o.w - 24, o.h - 114};
        d.fill(c, p.body);
        // Bottom toolbar (decorative buttons).
        for (int i = 0; i < 5; ++i)
        {
            Rect b{o.x + 22 + i * 78, o.y + o.h - 52, 70, 40};
            d.round_vgrad(b, 8, hex(0x4d5560), hex(0x16191d));
            d.round_frame(b, 8, hex(0x000000));
            glyph(d, b.x + 35, b.y + 20, 22, i == 0 ? G_USER : i == 1 ? G_CHAT : i == 2 ? G_GLOBE : i == 3 ? G_MUSIC : G_GEAR,
                  i == 0 ? hex(0xff8a1a) : hex(0xcfd8e2));
        }
        return c;
    }
    case CH_WINAMP:
    {
        d.fill(o, hex(0x2a2a3a));
        d.frame(o, hex(0x0c0c14));
        d.frame(o.inset(1), hex(0x6a6a86));
        // Classic striped title bar.
        Rect tb{o.x + 2, o.y + 2, o.w - 4, 28};
        d.vgrad(tb, hex(0x4a4a66), hex(0x24243a));
        for (int y = tb.y + 8; y < tb.y + 22; y += 3)
        {
            d.hline(tb.x + 10, y, tb.w / 2 - 150, hex(0xc8b860));
            d.hline(tb.x + tb.w / 2 + 140, y, tb.w / 2 - 190, hex(0xc8b860));
        }
        d.text_center(tb, "WINAMP-STYLE  RADIOPS5", hex(0xf0e8b0), F_BOLD);
        for (int i = 0; i < 3; ++i)
        {
            Rect b{tb.x + tb.w - 34 - i * 30, tb.y + 4, 24, 20};
            d.fill(b, hex(0x3a3a52));
            d.frame(b, hex(0x9a9ab0));
        }
        Rect c{o.x + 8, o.y + 36, o.w - 16, o.h - 44};
        d.fill(c, p.body);
        d.frame(Rect{c.x - 1, c.y - 1, c.w + 2, c.h + 2}, hex(0x101018));
        return c;
    }
    case CH_LIME:
    {
        d.shadow(o, r, 14, 100);
        d.round_vgrad(o, r, p.title_top, p.title_bot);
        d.round_frame(o, r, p.border);
        d.fill(Rect{o.x + 1, o.y + 1, o.w - 2, 4}, p.accent);
        // Lime badge + title.
        d.disc(o.x + 30, o.y + 28, 16, p.accent);
        d.disc(o.x + 30, o.y + 23, 10, rgb(255, 255, 255), 60);
        glyph(d, o.x + 30, o.y + 28, 18, G_NOTE, rgb(255, 255, 255));
        d.text(o.x + 56, o.y + 14, title, p.title_text, F_BOLD);
        d.text(o.x + o.w - 260, o.y + 16, "P2P music via Soulseek", lighten(p.text_dim, 120), F_SMALL);
        Rect c{o.x + 6, o.y + 52, o.w - 12, o.h - 58};
        d.fill(c, p.body);
        return c;
    }
    case CH_ITUNES:
    {
        d.shadow(o, r, 14, 90);
        d.round_vgrad(o, r, p.title_top, p.title_bot);
        d.round_frame(o, r, p.border);
        // Traffic lights.
        const std::uint32_t lights[3] = {hex(0xe0443e), hex(0xdea123), hex(0x1aab29)};
        for (int i = 0; i < 3; ++i)
        {
            d.disc(o.x + 22 + i * 24, o.y + 18, 8, lights[i]);
            d.disc(o.x + 22 + i * 24, o.y + 15, 4, rgb(255, 255, 255), 90);
        }
        // Brushed lines.
        for (int y = o.y + 2; y < o.y + 96; y += 2)
            d.fill_alpha(Rect{o.x + 2, y, o.w - 4, 1}, rgb(255, 255, 255), 18);
        // Centre LCD with now playing.
        Rect lcd{o.x + o.w / 2 - 330, o.y + 12, 660, 72};
        d.round_vgrad(lcd, 10, lighten(p.lcd_bg, 40), p.lcd_bg);
        d.round_frame(lcd, 10, darken(p.border, 30));
        char st[160], ti[256];
        np_info(st, sizeof(st), ti, sizeof(ti), nullptr, 0);
        d.text_center(Rect{lcd.x, lcd.y + 6, lcd.w, 26}, ti[0] ? ti : "RadioPS5", p.lcd_text, F_BOLD);
        d.text_center(Rect{lcd.x, lcd.y + 32, lcd.w, 22}, st[0] ? st : title, darken(p.lcd_text, 0), F_SMALL);
        int pct = np_state() == PlayState::Playing ? 100 : player_.buffer_percent();
        d.round_fill(Rect{lcd.x + 60, lcd.y + 56, lcd.w - 120, 8}, 4, darken(p.lcd_bg, 40));
        d.round_fill(Rect{lcd.x + 60, lcd.y + 56, (lcd.w - 120) * pct / 100, 8}, 4, darken(p.lcd_text, 0), 160);
        Rect c{o.x + 4, o.y + 100, o.w - 8, o.h - 104};
        d.fill(c, p.body);
        d.hline(c.x, c.y - 1, c.w, darken(p.border, 20));
        return c;
    }
    case CH_ZUNE:
    {
        d.fill_alpha(o, hex(0x000000), 235);
        d.fill(Rect{o.x, o.y, o.w, 3}, p.accent);
        // Lowercase pivot navigation, the Zune signature.
        const char *pivots[PG_COUNT] = {"radio", "fm", "visuals", "music", "collection", "social", "settings"};
        int x = o.x + 30;
        for (int i = 0; i < PG_COUNT; ++i)
        {
            std::uint32_t c = i == page_ ? rgb(255, 255, 255) : hex(0x5a5a5a);
            x = d.text(x, o.y + 14, pivots[i], c, i == page_ ? F_BIG : F_TITLE) + 28;
        }
        d.text(o.x + o.w - 200, o.y + 26, "radiops5", p.accent, F_BOLD);
        Rect c{o.x + 20, o.y + 70, o.w - 40, o.h - 80};
        d.fill(c, p.body);
        return c;
    }
    }
}

// ------------------------------------------------------------------ overlays

void App::draw_menu(Draw &d) noexcept
{
    Rect m{8, kTaskbarY - 680, 560, 676};
    d.shadow(m, 8, 12, 110);
    d.round_vgrad(m, 8, mix(pal_.taskbar_top, amb_.sky_top, 60), pal_.taskbar_bot, 235);
    d.round_frame(m, 8, rgb(255, 255, 255), 90);
    // User tile.
    Rect u{m.x + 18, m.y + 16, 64, 64};
    avatar(d, u, slsk_.username()[0] ? slsk_.username() : "RadioPS5", 8);
    d.text(m.x + 96, m.y + 22, slsk_.username()[0] ? slsk_.username() : "Guest listener", pal_.taskbar_text, F_TITLE);
    d.text(m.x + 96, m.y + 54, slsk_.server_state() == Server::Online ? "Signed in to Soulseek" : "Soulseek: signed out",
           lighten(pal_.taskbar_text, 0), F_SMALL);
    Rect list{m.x + 12, m.y + 96, m.w - 24, m.h - 140};
    d.round_fill(list, 6, rgb(255, 255, 255), 225);
    for (int i = 0; i < kMenuCount; ++i)
    {
        Rect row{list.x + 6, list.y + 6 + i * 40, list.w - 12, 38};
        bool sel = i == menu_sel_;
        if (sel)
        {
            d.round_vgrad(row, 5, hex(0xe7f1fc), hex(0xc4dcf5));
            d.round_frame(row, 5, hex(0x7da2ce));
        }
        int act = kMenu[i].action;
        int g = act < MA_THEME ? kPageGlyph[act] : act == MA_THEME ? G_STAR : act == MA_DAYNIGHT ? G_GLOBE
                : act == MA_SCREENOFF ? G_POWER : act == MA_VISFULL ? G_VIS : act == MA_HANDOFF ? G_NOTE : G_STOP;
        glyph(d, row.x + 22, row.y + 19, 22, g, hex(0x1e395b));
        d.text(row.x + 46, row.y + 9, kMenu[i].label, hex(0x1e1e1e), F_BODY);
        char val[64] = {};
        if (act == MA_THEME)
            std::snprintf(val, sizeof(val), "< %s >", th_->name);
        else if (act == MA_DAYNIGHT)
            std::snprintf(val, sizeof(val), "< %s >", kDayNight[cfg_.daynight]);
        if (val[0])
            d.text(row.x + row.w - 12 - Draw::text_width(val, F_SMALL), row.y + 11, val, hex(0x3a5f8f), F_SMALL);
    }
    d.text(m.x + 18, m.y + m.h - 34, "Cross select   Left/Right change   Circle close", pal_.taskbar_text, F_SMALL);
}

void App::draw_osd(Draw &d) noexcept
{
    if (ticks_ >= osd_until_ || !osd_text_[0])
        return;
    Rect r{kScreenW / 2 - 200, 60, 400, 70};
    d.round_fill(r, 12, rgb(0, 0, 0), 180);
    d.round_frame(r, 12, rgb(255, 255, 255), 80);
    d.text_center(Rect{r.x, r.y + 4, r.w, 36}, osd_text_, rgb(255, 255, 255), F_BOLD);
    int vol = player_.muted() ? 0 : player_.volume();
    progress(d, Rect{r.x + 30, r.y + 44, r.w - 60, 12}, vol, th_->day.accent);
}

void App::draw_screen_off(Draw &d) noexcept
{
    d.clear(rgb(0, 0, 0));
    // Drift slowly to avoid burn-in.
    int x = 200 + static_cast<int>((ticks_ / 90) % 1200);
    int y = 200 + static_cast<int>((ticks_ / 140) % 600);
    char t[16];
    if (cfg_.clock24)
        std::snprintf(t, sizeof(t), "%02d:%02d", now_.hour, now_.minute);
    else
        std::snprintf(t, sizeof(t), "%d:%02d", (now_.hour + 11) % 12 + 1, now_.minute);
    d.text(x, y, t, hex(0x3a3a3a), F_HUGE);
    char st[160], title[256];
    np_info(st, sizeof(st), title, sizeof(title), nullptr, 0);
    d.text(x, y + 70, st[0] ? st : "Background play", hex(0x2c2c2c), F_BODY);
    d.text(x, y + 96, title, hex(0x262626), F_SMALL);
    d.text(40, kScreenH - 40, "Screen off - music keeps playing. Press any button to wake.", hex(0x1e1e1e), F_SMALL);
}

void App::draw_vis_full(Draw &d) noexcept
{
    d.clear(rgb(0, 0, 0));
    d.vgrad(Rect{0, 0, kScreenW, kScreenH}, darken(amb_.sky_top, 200), rgb(0, 0, 0));
    vis_.draw(d, Rect{80, 140, kScreenW - 160, kScreenH - 260}, cfg_.vis_mode, th_->vis);
    char st[160], title[256];
    np_info(st, sizeof(st), title, sizeof(title), nullptr, 0);
    d.text_shadow(80, 40, title[0] ? title : (st[0] ? st : "RadioPS5"), rgb(255, 255, 255), rgb(0, 0, 0), F_BIG);
    d.text(80, 90, st, hex(0xa0a8b8), F_BODY);
    d.text(80, kScreenH - 70, vis_name(cfg_.vis_mode), th_->vis.bar_high, F_BOLD);
    d.text(80, kScreenH - 44, "Cross: next visualization (ported from VLC)   Circle/Touchpad: exit   L2/R2: volume",
           hex(0x8890a0), F_SMALL);
}

// ------------------------------------------------------------------ widgets

void App::focus_ring(Draw &d, const Rect &r, int radius) noexcept
{
    std::uint32_t c = th_->dark ? th_->day.accent2 : pal_.accent;
    int pulse = 150 + static_cast<int>(msin(static_cast<float>(ticks_ % 1200) / 1200.f * 2 * kPi) * 60);
    d.round_frame(Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6}, radius + 3, c, pulse);
    d.round_frame(Rect{r.x - 2, r.y - 2, r.w + 4, r.h + 4}, radius + 2, c, 255);
}

void App::button(Draw &d, int id, const Rect &r, const char *label, bool primary) noexcept
{
    add_item(id, r, FK_BUTTON);
    bool f = focused(id);
    int rad = th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE ? 0 : (th_->chrome == CH_XFIRE ? 6 : r.h / 4);
    std::uint32_t base = primary ? pal_.accent : pal_.button;
    if (th_->chrome == CH_WINAMP)
    {
        d.vgrad(r, hex(0x6a6a84), hex(0x3a3a50));
        d.frame(r, f ? hex(0xffe060) : hex(0x14141e));
    }
    else if (th_->chrome == CH_ZUNE)
    {
        d.fill(r, f ? pal_.accent : hex(0x2a2a2a));
    }
    else
    {
        d.gloss(r, rad, f ? (primary ? lighten(base, 40) : mix(base, pal_.accent, 70)) : base);
    }
    std::uint32_t tc = primary ? rgb(255, 255, 255) : pal_.button_text;
    if (th_->chrome == CH_WINAMP)
        tc = hex(0xe8e8f0);
    d.text_center(r, label, tc, F_BOLD);
    if (f && th_->chrome != CH_ZUNE)
        focus_ring(d, r, rad);
}

void App::icon_button(Draw &d, int id, const Rect &r, int g, bool primary) noexcept
{
    add_item(id, r, FK_BUTTON);
    bool f = focused(id);
    int rad = th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE ? 0 : r.h / 2;
    std::uint32_t base = primary ? pal_.accent : pal_.button;
    if (th_->chrome == CH_WINAMP)
    {
        d.vgrad(r, hex(0x6a6a84), hex(0x3a3a50));
        d.frame(r, f ? hex(0xffe060) : hex(0x14141e));
    }
    else if (th_->chrome == CH_ZUNE)
        d.ring(r.x + r.w / 2, r.y + r.h / 2, r.h / 2, 2, f ? pal_.accent : hex(0x9a9a9a));
    else
        d.gloss(r, rad, f ? lighten(base, 50) : base);
    std::uint32_t c = primary ? rgb(255, 255, 255) : pal_.button_text;
    if (th_->chrome == CH_WINAMP)
        c = hex(0xe8e8f0);
    if (th_->chrome == CH_ZUNE)
        c = f ? pal_.accent : rgb(255, 255, 255);
    glyph(d, r.x + r.w / 2, r.y + r.h / 2, r.h * 5 / 10, g, c);
    if (f && th_->chrome != CH_ZUNE)
        focus_ring(d, r, rad);
}

void App::field(Draw &d, int id, const Rect &r, const char *text, const char *placeholder, bool password) noexcept
{
    add_item(id, r, FK_FIELD);
    bool f = focused(id);
    int rad = th_->chrome == CH_MSN || th_->chrome == CH_ITUNES ? r.h / 2 : (th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE ? 0 : 3);
    d.round_fill(r, rad, pal_.field);
    d.round_vgrad(Rect{r.x + 1, r.y + 1, r.w - 2, 6}, rad, darken(pal_.field, 20), pal_.field, 160);
    d.round_frame(r, rad, f ? pal_.accent : pal_.field_border);
    std::uint32_t tc = th_->chrome == CH_XFIRE ? hex(0x111111) : pal_.text;
    int ty = r.y + (r.h - Draw::line_height(F_BODY)) / 2;
    int tx = r.x + (rad > 8 ? rad : 10);
    if (text && text[0])
    {
        if (password)
        {
            char stars[64];
            int n = static_cast<int>(std::strlen(text));
            if (n > 63)
                n = 63;
            for (int i = 0; i < n; ++i)
                stars[i] = '*';
            stars[n] = '\0';
            d.text_fit(tx, ty, stars, r.w - 20, tc);
        }
        else
            d.text_fit(tx, ty, text, r.w - 20 - (rad > 8 ? rad : 0), tc);
    }
    else if (placeholder)
        d.text_fit(tx, ty, placeholder, r.w - 20, th_->chrome == CH_XFIRE ? hex(0x777777) : pal_.text_dim);
    if (f)
        focus_ring(d, r, rad);
}

void App::toggle(Draw &d, int id, const Rect &r, const char *label, bool on) noexcept
{
    add_item(id, r, FK_TOGGLE);
    bool f = focused(id);
    Rect box{r.x, r.y + (r.h - 26) / 2, 48, 26};
    d.round_vgrad(box, 13, on ? lighten(pal_.accent, 40) : darken(pal_.button, 30), on ? pal_.accent : pal_.button);
    d.round_frame(box, 13, darken(on ? pal_.accent : pal_.field_border, 40));
    d.disc(on ? box.x + 35 : box.x + 13, box.y + 13, 10, rgb(255, 255, 255));
    d.text(r.x + 60, r.y + (r.h - Draw::line_height(F_BODY)) / 2, label, pal_.text, F_BODY);
    if (f)
        focus_ring(d, r, 6);
}

void App::progress(Draw &d, const Rect &r, int pct, std::uint32_t color) noexcept
{
    pct = clampi(pct, 0, 100);
    int rad = r.h / 2;
    d.round_vgrad(r, rad, darken(pal_.field, 30), pal_.field);
    d.round_frame(r, rad, pal_.field_border);
    if (pct > 0)
    {
        Rect f{r.x + 1, r.y + 1, (r.w - 2) * pct / 100, r.h - 2};
        if (f.w < r.h)
            f.w = r.h - 2 < 2 ? 2 : r.h - 2;
        d.gloss(f, rad, color);
    }
}

void App::panel(Draw &d, const Rect &r, const char *title) noexcept
{
    int rad = th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE ? 0 : 6;
    d.round_fill(r, rad, pal_.panel);
    d.round_frame(r, rad, pal_.panel_line);
    if (title)
    {
        Rect h{r.x + 1, r.y + 1, r.w - 2, 32};
        d.round_vgrad(h, rad, lighten(pal_.header, 40), pal_.header);
        d.hline(r.x + 1, r.y + 33, r.w - 2, pal_.panel_line);
        d.text(r.x + 12, r.y + 6, title, pal_.text_head, F_BOLD);
    }
}

void App::header_row(Draw &d, const Rect &r, const char *const *cols, const int *widths, int n) noexcept
{
    d.vgrad(r, lighten(pal_.header, 50), pal_.header);
    d.hline(r.x, r.y + r.h - 1, r.w, pal_.panel_line);
    int x = r.x;
    for (int i = 0; i < n; ++i)
    {
        d.text_fit(x + 10, r.y + (r.h - Draw::line_height(F_SMALL)) / 2, cols[i], widths[i] - 14, pal_.text_head, F_SMALL);
        x += widths[i];
        if (i + 1 < n)
            d.vline(x, r.y + 4, r.h - 8, pal_.panel_line);
    }
}

void App::scrollbar(Draw &d, const Rect &r, int count, int visible, int scroll) noexcept
{
    d.fill(r, darken(pal_.panel, 10));
    if (count <= visible || count <= 0)
        return;
    int th = r.h * visible / count;
    if (th < 30)
        th = 30;
    int ty = r.y + (r.h - th) * scroll / (count - visible);
    d.round_vgrad(Rect{r.x + 2, ty, r.w - 4, th}, 4, lighten(pal_.button, 30), darken(pal_.button, 20));
    d.round_frame(Rect{r.x + 2, ty, r.w - 4, th}, 4, pal_.field_border);
}

void App::avatar(Draw &d, const Rect &r, const char *name, int radius) noexcept
{
    // Deterministic colour from the name, initials in the middle.
    std::uint32_t h = 2166136261u;
    for (const char *p = name; *p; ++p)
        h = (h ^ static_cast<unsigned char>(*p)) * 16777619u;
    const std::uint32_t hues[] = {hex(0x3b8ad8), hex(0x5fbf3b), hex(0xe0663a), hex(0x9b4fd1),
                                  hex(0xe0b33a), hex(0x2fb3a6), hex(0xd8406e), hex(0x6f7f91)};
    std::uint32_t c = hues[h % 8];
    d.round_vgrad(r, radius, lighten(c, 70), darken(c, 30));
    d.round_vgrad(Rect{r.x + 2, r.y + 2, r.w - 4, r.h / 2}, radius, rgb(255, 255, 255), lighten(c, 70), 90);
    d.round_frame(r, radius, darken(c, 90));
    char ini[3] = {0, 0, 0};
    int n = 0;
    for (const char *p = name; *p && n < 2; ++p)
    {
        char ch = *p;
        bool start = (p == name) || p[-1] == ' ' || p[-1] == '-' || p[-1] == '_';
        if (start && ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')))
            ini[n++] = (ch >= 'a' && ch <= 'z') ? static_cast<char>(ch - 32) : ch;
    }
    if (!n)
        ini[0] = '#';
    d.text_center(r, ini, rgb(255, 255, 255), r.h >= 56 ? F_TITLE : F_BOLD);
}

void App::mini_vis(Draw &d, const Rect &r, int mode) noexcept
{
    vis_.draw(d, r, mode, th_->vis);
}

void App::now_playing_box(Draw &d, const Rect &r, bool compact) noexcept
{
    char st[160], title[256], err[160];
    np_info(st, sizeof(st), title, sizeof(title), err, sizeof(err));
    PlayState ps = np_state();
    std::uint32_t lcd = pal_.lcd_bg, lt = pal_.lcd_text;
    int rad = th_->chrome == CH_WINAMP || th_->chrome == CH_ZUNE ? 0 : 8;
    d.round_vgrad(r, rad, lighten(lcd, 25), lcd);
    d.round_frame(r, rad, darken(pal_.border, 20));
    d.round_vgrad(Rect{r.x + 2, r.y + 2, r.w - 4, r.h / 3}, rad, rgb(255, 255, 255), lcd, 26);
    const char *state_txt = ps == PlayState::Playing ? "PLAYING" : ps == PlayState::Buffering ? "BUFFERING"
                            : ps == PlayState::Connecting ? "CONNECTING" : ps == PlayState::Paused ? "PAUSED"
                            : ps == PlayState::Error ? "ERROR" : "STOPPED";
    if (!player_.audio_ok() && frame_no_ > 90)
        state_txt = "NO AUDIO OUTPUT";
    bool bg = bg_on();
    if (bg)
        state_txt = ps == PlayState::Playing ? "BACKGROUND PLAYER - PLAYING" : "BACKGROUND PLAYER";
    d.text(r.x + 14, r.y + 10, state_txt, mix(lt, lcd, 80), F_SMALL);
    char meta[64] = {};
    if (bg && bgs_.kbps)
        std::snprintf(meta, sizeof(meta), "%d kbps", bgs_.kbps);
    else if (!bg && player_.bitrate_kbps())
        std::snprintf(meta, sizeof(meta), "%d kbps  %d kHz", player_.bitrate_kbps(), player_.source_rate() / 1000);
    d.text(r.x + r.w - 14 - Draw::text_width(meta, F_SMALL), r.y + 10, meta, mix(lt, lcd, 80), F_SMALL);
    d.text_fit(r.x + 14, r.y + 32, st[0] ? st : "Pick a station", r.w - 28, lt, compact ? F_BOLD : F_TITLE);
    int y2 = r.y + (compact ? 58 : 66);
    if (ps == PlayState::Error)
        d.text_fit(r.x + 14, y2, err, r.w - 28, hex(0xff7060), F_SMALL);
    else
        d.text_fit(r.x + 14, y2, title[0] ? title : (ps == PlayState::Playing ? "Live" : ""), r.w - 28, mix(lt, lcd, 40), F_BODY);
    if (!compact)
    {
        Rect vb{r.x + 14, r.y + 96, r.w - 28, r.h - 140};
        if (bg && vb.h > 30)
        {
            char remote[96];
            std::snprintf(remote, sizeof(remote), "Phone remote: http://%s:9037", bgs_.ip);
            d.text_fit(vb.x, vb.y + 8, "Playing in the background player.", vb.w, lt, F_BOLD);
            d.text_fit(vb.x, vb.y + 36, "Safe to start a game - the music keeps going.", vb.w, mix(lt, lcd, 50), F_BODY);
            d.text_fit(vb.x, vb.y + 64, remote, vb.w, mix(lt, lcd, 50), F_BODY);
            d.text_fit(vb.x, vb.y + 92, "Song changes pop up as PS5 notifications.", vb.w, mix(lt, lcd, 90), F_SMALL);
        }
        else if (vb.h > 30)
            mini_vis(d, vb, cfg_.vis_mode == VIS_VUMETER ? VIS_SPECTRUM : cfg_.vis_mode);
        int pct = ps == PlayState::Playing ? player_.buffer_percent() : player_.buffer_percent();
        d.text(r.x + 14, r.y + r.h - 34, "Buffer", mix(lt, lcd, 80), F_SMALL);
        Rect pb{r.x + 80, r.y + r.h - 30, r.w - 100, 10};
        d.round_fill(pb, 5, darken(lcd, 50));
        d.round_fill(Rect{pb.x, pb.y, pb.w * pct / 100, pb.h}, 5, lt, 170);
    }
}

void App::glyph(Draw &d, int cx, int cy, int s, int g, std::uint32_t c) noexcept
{
    float x = static_cast<float>(cx), y = static_cast<float>(cy), h = static_cast<float>(s) / 2.f;
    switch (g)
    {
    case G_PLAY:
        for (int i = 0; i < s; ++i)
        {
            float t = static_cast<float>(i) / s;
            int len = static_cast<int>((1.f - (t > 0.5f ? (t - 0.5f) * 2 : (0.5f - t) * 2)) * s * 0.85f);
            d.fill(Rect{cx - s * 3 / 8, cy - s / 2 + i, len, 1}, c);
        }
        break;
    case G_PAUSE:
        d.fill(Rect{cx - s * 3 / 8, cy - s / 2, s / 4, s}, c);
        d.fill(Rect{cx + s / 8, cy - s / 2, s / 4, s}, c);
        break;
    case G_STOP:
        d.fill(Rect{cx - s * 3 / 8, cy - s * 3 / 8, s * 3 / 4, s * 3 / 4}, c);
        break;
    case G_PREV:
    case G_NEXT:
    {
        int dir = g == G_NEXT ? 1 : -1;
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < s; ++i)
            {
                float t = static_cast<float>(i) / s;
                int len = static_cast<int>((1.f - (t > 0.5f ? (t - 0.5f) * 2 : (0.5f - t) * 2)) * s * 0.45f);
                int bx = cx + (k ? 0 : -s * 45 / 100) * 1;
                if (dir > 0)
                    d.fill(Rect{bx, cy - s / 2 + i, len, 1}, c);
                else
                    d.fill(Rect{bx + s * 45 / 100 - len, cy - s / 2 + i, len, 1}, c);
            }
        d.fill(Rect{dir > 0 ? cx + s * 4 / 10 : cx - s / 2, cy - s / 2, s / 9 + 1, s}, c);
        break;
    }
    case G_STAR:
    case G_STAR_EMPTY:
    {
        float px[10], py[10];
        for (int i = 0; i < 10; ++i)
        {
            float a = -kPi / 2 + i * kPi / 5;
            float rr = (i & 1) ? h * 0.45f : h;
            px[i] = x + rr * mcos(a);
            py[i] = y + rr * msin(a);
        }
        if (g == G_STAR)
        {
            // Fill by scanlines using point-in-polygon.
            for (int yy = cy - s / 2; yy <= cy + s / 2; ++yy)
                for (int xx = cx - s / 2; xx <= cx + s / 2; ++xx)
                {
                    bool in = false;
                    float fx = xx + 0.5f, fy = yy + 0.5f;
                    for (int i = 0, j = 9; i < 10; j = i++)
                        if (((py[i] > fy) != (py[j] > fy)) && (fx < (px[j] - px[i]) * (fy - py[i]) / (py[j] - py[i]) + px[i]))
                            in = !in;
                    if (in)
                        d.put(xx, yy, c);
                }
        }
        else
            for (int i = 0; i < 10; ++i)
                d.line(px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], 1.6f, c);
        break;
    }
    case G_VOL:
    {
        d.fill(Rect{cx - s / 2, cy - s / 6, s / 4, s / 3}, c);
        for (int i = 0; i < s / 4; ++i)
            d.fill(Rect{cx - s / 4 + i, cy - s / 6 - i, 1, s / 3 + 2 * i}, c);
        for (int k = 1; k <= 2; ++k)
        {
            float rr = h * (0.25f + 0.3f * k);
            float px0 = 0, py0 = 0;
            for (int j = 0; j <= 8; ++j)
            {
                float a = -0.8f + 1.6f * j / 8.f;
                float px1 = x + h * 0.05f + rr * mcos(a), py1 = y + rr * msin(a);
                if (j)
                    d.line(px0, py0, px1, py1, 1.8f, c);
                px0 = px1;
                py0 = py1;
            }
        }
        break;
    }
    case G_SEARCH:
        d.ring(cx - s / 8, cy - s / 8, s / 3, s / 10 + 1, c);
        d.line(x + h * 0.15f, y + h * 0.15f, x + h * 0.85f, y + h * 0.85f, s / 7.f + 1, c);
        break;
    case G_RADIO:
    {
        Rect body{cx - s / 2, cy - s / 5, s, s * 3 / 5};
        d.round_frame(body, 3, c);
        d.round_frame(body.inset(1), 2, c);
        d.disc(cx - s / 5, cy + s / 10, s / 7, c);
        d.fill(Rect{cx + s / 10, cy - s / 15, s / 4, 2}, c);
        d.fill(Rect{cx + s / 10, cy + s / 10, s / 4, 2}, c);
        d.line(x - h * 0.4f, y - h * 0.4f, x + h * 0.6f, y - h * 1.0f, 2.f, c);
        break;
    }
    case G_DIAL:
        d.ring(cx, cy, s / 2, 2, c);
        d.line(x, y, x + h * 0.6f, y - h * 0.6f, 2.5f, c);
        d.disc(cx, cy, s / 10 + 1, c);
        for (int i = 0; i < 8; ++i)
        {
            float a = i * kPi / 4;
            d.line(x + h * 0.78f * mcos(a), y + h * 0.78f * msin(a), x + h * 0.95f * mcos(a), y + h * 0.95f * msin(a), 1.5f, c);
        }
        break;
    case G_VIS:
        for (int i = 0; i < 5; ++i)
        {
            int bh = s * (3 + ((i * 7) % 5) * 2) / 14;
            d.fill(Rect{cx - s / 2 + i * s / 5, cy + s / 2 - bh, s / 6, bh}, c);
        }
        break;
    case G_MUSIC:
    case G_NOTE:
        d.disc(cx - s / 4, cy + s / 4, s / 6, c);
        d.fill(Rect{cx - s / 4 + s / 6 - 2, cy - s / 2, 3, s * 3 / 4}, c);
        d.line(x - h * 0.5f + h / 3 + 1, y - h, x + h * 0.6f, y - h * 0.6f, 3.f, c);
        if (g == G_MUSIC)
        {
            d.disc(cx + s / 4, cy + s / 6, s / 6, c);
            d.fill(Rect{cx + s / 4 + s / 6 - 2, cy - s / 2 + s / 5, 3, s * 3 / 5}, c);
        }
        break;
    case G_FOLDER:
        d.round_fill(Rect{cx - s / 2, cy - s / 3, s * 2 / 5, s / 5}, 2, c);
        d.round_fill(Rect{cx - s / 2, cy - s / 5, s, s * 3 / 5}, 3, c);
        break;
    case G_CHAT:
        d.round_frame(Rect{cx - s / 2, cy - s / 2 + 2, s * 3 / 4, s / 2}, 6, c);
        d.round_fill(Rect{cx - s / 4, cy - s / 8, s * 3 / 4, s / 2}, 6, c);
        d.line(x, y + h * 0.7f, x - h * 0.2f, y + h, 2.f, c);
        break;
    case G_GEAR:
        d.ring(cx, cy, s * 3 / 8, s / 6, c);
        for (int i = 0; i < 8; ++i)
        {
            float a = i * kPi / 4;
            d.line(x + h * 0.6f * mcos(a), y + h * 0.6f * msin(a), x + h * 0.98f * mcos(a), y + h * 0.98f * msin(a), s / 7.f + 1, c);
        }
        break;
    case G_HEART:
        d.disc(cx - s / 5, cy - s / 8, s / 4, c);
        d.disc(cx + s / 5, cy - s / 8, s / 4, c);
        for (int i = 0; i < s / 2; ++i)
            d.fill(Rect{cx - s * 9 / 20 + i * 9 / 10, cy + i - s / 20, s * 9 / 10 - i * 18 / 10, 1}, c);
        break;
    case G_USER:
        d.disc(cx, cy - s / 5, s / 5, c);
        d.round_fill(Rect{cx - s * 3 / 8, cy + s / 20, s * 3 / 4, s * 2 / 5}, s / 5, c);
        break;
    case G_DOWN:
        d.fill(Rect{cx - s / 10, cy - s / 2, s / 5, s / 2}, c);
        for (int i = 0; i < s / 2; ++i)
            d.fill(Rect{cx - s / 2 + i, cy + i - s / 20, s - 2 * i, 1}, c);
        break;
    case G_GLOBE:
        d.ring(cx, cy, s / 2, 2, c);
        d.hline(cx - s / 2, cy, s, c);
        d.ring(cx, cy, s / 4, 2, c);
        d.vline(cx, cy - s / 2, s, c);
        break;
    case G_POWER:
        d.ring(cx, cy + 1, s * 2 / 5, s / 9 + 1, c);
        d.fill(Rect{cx - s / 16 - 1, cy - s / 2, s / 8 + 1, s / 2}, c);
        break;
    default:
        break;
    }
}

} // namespace rps

#ifdef RPS_DEBUG
namespace rps
{
void App::debug_setup(int theme_id, int page, float hour) noexcept
{
    (void)hour;
    cfg_.theme = theme_id;
    th_ = &theme(theme_id);
    page_ = page;
    g_wall_key = -1;
    if (page == PG_FM)
    {
        fm_active_ = true;
        fm_build_dial();
    }
}
void App::debug_station_now(const char *station, const char *title) noexcept
{
    Vec<Station> &v = visible_stations();
    if (v.size())
    {
        current_ = v[v.size() > 2 ? 2 : 0];
        has_current_ = true;
    }
    copy_str(current_.name, sizeof(current_.name), station);
    player_.debug_set(PlayState::Playing, station, title, 128);
    TrackLine &a = track_log_.push_blank();
    copy_str(a.time, sizeof(a.time), "1:58 AM");
    copy_str(a.text, sizeof(a.text), "Daft Punk - Digital Love");
    TrackLine &b = track_log_.push_blank();
    copy_str(b.time, sizeof(b.time), "2:03 AM");
    copy_str(b.text, sizeof(b.text), "Justice - D.A.N.C.E.");
    TrackLine &c = track_log_.push_blank();
    copy_str(c.time, sizeof(c.time), "2:07 AM");
    copy_str(c.text, sizeof(c.text), title);
    copy_str(last_title_, sizeof(last_title_), title);
}
void App::debug_logged_in() noexcept
{
}
void App::debug_add_local(const char *name) noexcept
{
    LocalFile &f = local_.push_blank();
    copy_str(f.name, sizeof(f.name), name);
    std::snprintf(f.path, sizeof(f.path), "/data/RadioPS5/Downloads/%s", name);
    f.size = 4200000 + static_cast<long long>(local_.size()) * 731003;
}
void App::debug_fake_audio(std::uint32_t seed) noexcept
{
    debug_audio_ = true;
    Rng r;
    r.s = seed;
    for (int i = 0; i < kVisFrames; ++i)
    {
        float t = static_cast<float>(i);
        float v = msin(t * 0.05f) * 9000.f + msin(t * 0.31f) * 5000.f + msin(t * 1.7f) * 2500.f +
                  static_cast<float>(static_cast<std::int32_t>(r.next()) >> 20);
        vis_samples_[i * 2] = static_cast<std::int16_t>(v);
        vis_samples_[i * 2 + 1] = static_cast<std::int16_t>(v * 0.8f + msin(t * 0.09f) * 3000.f);
    }
}
} // namespace rps
#endif
