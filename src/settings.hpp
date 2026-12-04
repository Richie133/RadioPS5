/*
 * RadioPS5 - persisted settings, favourites and recently played stations.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "core.hpp"
#include "radiobrowser.hpp"

namespace rps
{

struct Settings
{
    int theme = 0;
    int daynight = 0; // 0 auto (console clock), 1 always day, 2 always night
    int vis_mode = 0;
    int volume = 70;
    int fm_freq10 = 1013; // 101.3 MHz
    bool fm_static = true;
    bool mp3_only = true;
    bool clock24 = false;
    bool slsk_auto = false;
    bool bg_always = false; // route playback through the background player
    bool bg_notify = true;  // song pop-ups from the background player
    char country[4] = "US";
    char slsk_user[64] = {};
    char slsk_pass[64] = {};
    char slsk_server[128] = {};
};

void settings_load(Settings &s) noexcept;
void settings_save(const Settings &s) noexcept;

// Station lists stored as tab-separated lines.
void stations_load(const char *file, Vec<Station> &out) noexcept;
void stations_save(const char *file, const Vec<Station> &list) noexcept;

} // namespace rps
