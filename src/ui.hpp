/*
 * RadioPS5 - the 2009-style desktop shell and all pages.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "audio.hpp"
#include "bgplayer.hpp"
#include "core.hpp"
#include "gfx.hpp"
#include "keyboard.hpp"
#include "platform.hpp"
#include "radiobrowser.hpp"
#include "settings.hpp"
#include "slsk.hpp"
#include "theme.hpp"
#include "visual.hpp"

namespace rps
{

enum Page : int
{
    PG_RADIO = 0,
    PG_FM,
    PG_VIS,
    PG_MUSIC,
    PG_LIBRARY,
    PG_CHAT,
    PG_SETTINGS,
    PG_COUNT
};

enum FocusKind : int
{
    FK_BUTTON = 1,
    FK_FIELD,
    FK_LIST,
    FK_TOGGLE,
    FK_SLIDER,
};

struct FocusItem
{
    int id;
    Rect rect;
    int kind;
};

struct LocalFile
{
    char path[600];
    char name[256];
    long long size;
};

struct TrackLine
{
    char time[12];
    char text[200];
};

// Scrolling list state shared by all list widgets.
struct ListState
{
    int sel = 0;
    int scroll = 0;
    void clamp(int count, int visible) noexcept
    {
        if (count <= 0)
        {
            sel = 0;
            scroll = 0;
            return;
        }
        if (sel >= count)
            sel = count - 1;
        if (sel < 0)
            sel = 0;
        if (sel < scroll)
            scroll = sel;
        if (sel >= scroll + visible)
            scroll = sel - visible + 1;
        if (scroll < 0)
            scroll = 0;
    }
};

class App
{
  public:
    App(Player &player, BgPlayer &bg, RadioBrowser &browser, SlskClient &slsk) noexcept;
    void init() noexcept;                    // load settings, kick off first listing
    void frame(const PadState &pad) noexcept; // input + draw

#ifdef RPS_DEBUG
    // Host preview hooks.
    void debug_setup(int theme, int page, float hour) noexcept;
    void debug_station_now(const char *station, const char *title) noexcept;
    void debug_logged_in() noexcept;
    void debug_open_menu() noexcept
    {
        menu_open_ = true;
    }
    void debug_screen_off() noexcept
    {
        screen_off_ = true;
    }
    void debug_vis_full() noexcept
    {
        vis_full_ = true;
    }
    Keyboard &debug_keyboard() noexcept
    {
        return keyboard_;
    }
    void debug_add_local(const char *name) noexcept;
    void debug_fake_audio(std::uint32_t seed) noexcept;
#endif

  private:
    // ---- shell (ui.cpp) ----
    void handle_input(const PadState &pad) noexcept;
    void navigate(int dir) noexcept;
    void activate(int id) noexcept;
    bool list_move(int id, int delta) noexcept;
    void square_action() noexcept;
    void triangle_action() noexcept;
    void set_page(int p) noexcept;
    bool page_visible(int p) const noexcept;
    void draw_desktop(Draw &d) noexcept;
    void draw_taskbar(Draw &d) noexcept;
    void draw_menu(Draw &d) noexcept;
    void draw_osd(Draw &d) noexcept;
    void draw_screen_off(Draw &d) noexcept;
    void draw_vis_full(Draw &d) noexcept;
    Rect draw_window(Draw &d, const Rect &outer, const char *title) noexcept;
    void draw_page(Draw &d, const Rect &client) noexcept;

    // widgets
    void add_item(int id, const Rect &r, int kind) noexcept;
    FocusItem *find(int id) noexcept;
    bool focused(int id) const noexcept
    {
        return focus_ == id;
    }
    void focus_ring(Draw &d, const Rect &r, int radius) noexcept;
    void button(Draw &d, int id, const Rect &r, const char *label, bool primary = false) noexcept;
    void icon_button(Draw &d, int id, const Rect &r, int glyph, bool primary = false) noexcept;
    void field(Draw &d, int id, const Rect &r, const char *text, const char *placeholder,
               bool password = false) noexcept;
    void toggle(Draw &d, int id, const Rect &r, const char *label, bool on) noexcept;
    void progress(Draw &d, const Rect &r, int pct, std::uint32_t color) noexcept;
    void panel(Draw &d, const Rect &r, const char *title) noexcept;
    void header_row(Draw &d, const Rect &r, const char *const *cols, const int *widths, int n) noexcept;
    void scrollbar(Draw &d, const Rect &r, int count, int visible, int scroll) noexcept;
    void glyph(Draw &d, int cx, int cy, int size, int glyph, std::uint32_t color) noexcept;
    void avatar(Draw &d, const Rect &r, const char *name, int radius) noexcept;
    void now_playing_box(Draw &d, const Rect &r, bool compact) noexcept;
    void mini_vis(Draw &d, const Rect &r, int mode) noexcept;
    void edit(int id, const char *title, char *buf, int cap, bool password) noexcept;
    void apply_keyboard() noexcept;

    // ---- radio (ui_radio.cpp) ----
    void draw_radio(Draw &d, const Rect &r) noexcept;
    void draw_radio_messenger(Draw &d, const Rect &r, bool yahoo) noexcept;
    void draw_fm(Draw &d, const Rect &r) noexcept;
    void fm_update() noexcept;
    void fm_build_dial() noexcept;
    void radio_category(int cat) noexcept;
    Vec<Station> &visible_stations() noexcept;
    void play_station(const Station &s) noexcept;
    void toggle_favorite(const Station &s) noexcept;
    bool is_favorite(const char *url) const noexcept;
    void step_station(int delta) noexcept;

    // ---- media (ui_media.cpp) ----
    void draw_vis(Draw &d, const Rect &r) noexcept;
    void draw_winamp(Draw &d, const Rect &r) noexcept;
    void draw_music(Draw &d, const Rect &r) noexcept;
    void draw_library(Draw &d, const Rect &r) noexcept;
    void draw_login(Draw &d, const Rect &r, const char *why) noexcept;
    void scan_library() noexcept;
    void play_local(int index) noexcept;
    void rebuild_results() noexcept;

    // ---- chat (ui_chat.cpp) ----
    void draw_chat(Draw &d, const Rect &r) noexcept;
    void draw_chat_xfire(Draw &d, const Rect &r) noexcept;
    void draw_chat_yahoo(Draw &d, const Rect &r) noexcept;
    void draw_chat_msn(Draw &d, const Rect &r) noexcept;
    void draw_chat_log(Draw &d, const Rect &r, bool bubbles, std::uint32_t text = 0, std::uint32_t head = 0) noexcept;
    void send_chat() noexcept;

    // ---- settings (ui_settings.cpp) ----
    void draw_settings(Draw &d, const Rect &r) noexcept;
    void slsk_sign_in() noexcept;

    void poll_state() noexcept;
    void save() noexcept;

    // ---- background player routing (ui_bg.cpp) ----
    bool bg_on() noexcept; // background player is playing what we hear
    PlayState np_state() noexcept;
    void np_info(char *station, int scap, char *title, int tcap, char *err, int ecap) noexcept;
    void set_vol(int v) noexcept;
    void handoff() noexcept;
    void draw_bg_panel(Draw &d, const Rect &r) noexcept;

    Player &player_;
    BgPlayer &bg_;
    BgStatus bgs_{};
    RadioBrowser &browser_;
    SlskClient &slsk_;
    Keyboard keyboard_;
    Visualizer vis_;
    Settings cfg_;

    Palette pal_{};
    Ambient amb_{};
    const Theme *th_ = nullptr;
    LocalTime now_{};
    std::uint64_t ticks_ = 0;
    std::uint64_t frame_no_ = 0;

    int page_ = PG_RADIO;
    int focus_ = 0;
    int editing_ = 0;
    Vec<FocusItem> items_;

    bool menu_open_ = false;
    int menu_sel_ = 0;
    bool screen_off_ = false;
    bool vis_full_ = false;
    std::uint64_t osd_until_ = 0;
    char osd_text_[96] = {};

    // radio
    int radio_cat_ = 1; // 0 favourites, 1 top, 2 voted, 3 genres, 4 local, 5 search, 6 recent
    int genre_sel_ = 0;
    char radio_query_[128] = {};
    Vec<Station> listing_;
    Vec<Station> favorites_;
    Vec<Station> recent_;
    int listing_gen_ = -1;
    ListState station_list_;
    ListState cat_list_;
    Station current_{};
    bool has_current_ = false;
    Vec<TrackLine> track_log_;
    char last_title_[256] = {};

    // fm
    struct DialStation
    {
        int freq10;
        Station st;
    };
    Vec<DialStation> dial_;
    int fm_freq10_ = 1013;
    int fm_tuned_ = -1;    // dial index currently streaming
    std::uint64_t fm_settle_ = 0;
    bool fm_active_ = false;
    int fm_gen_ = -1;

    // music / soulseek
    char music_query_[128] = {};
    ListState result_list_;
    Vec<int> result_order_;
    std::size_t result_seen_ = 0;
    char login_user_[64] = {};
    char login_pass_[64] = {};
    char login_server_[128] = {};

    // library
    Vec<LocalFile> local_;
    ListState local_list_;
    ListState xfer_list_;
    int playing_local_ = -1;
    std::uint64_t last_scan_ = 0;
    int last_play_gen_ = -1;

    // chat
    char chat_input_[256] = {};
    char room_input_[32] = {};
    ListState room_list_;
    ListState user_list_;

    // settings
    int settings_sel_ = 0;

    // visualizer sample cache
    std::int16_t vis_samples_[kVisFrames * 2] = {};
#ifdef RPS_DEBUG
    bool debug_audio_ = false;
#endif
};

} // namespace rps
