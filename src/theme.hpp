/*
 * RadioPS5 - 2009-era themes and the day/night palette cycle.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The themes are original drawings that evoke late-2000s desktop software;
 * no logos or artwork from those products are included.
 */
#pragma once

#include <cstdint>

#include "gfx.hpp"
#include "visual.hpp"

namespace rps
{

enum Chrome : int
{
    CH_AERO = 0, // Windows 7 / Vista glass
    CH_RADIO,    // wood + brushed metal hi-fi tuner
    CH_MSN,      // Windows Live Messenger 2009
    CH_YAHOO,    // Yahoo! Messenger 10
    CH_XFIRE,    // Xfire (chat rooms only)
    CH_WINAMP,   // classic Winamp 2.x skin
    CH_LIME,     // LimeWire 5
    CH_ITUNES,   // iTunes 9
    CH_ZUNE,     // Zune desktop 2009
};

enum ThemeId : int
{
    TH_AERO = 0,
    TH_RADIO,
    TH_MSN,
    TH_YAHOO,
    TH_XFIRE,
    TH_WINAMP,
    TH_LIME,
    TH_ITUNES,
    TH_ZUNE,
    TH_COUNT
};

struct Palette
{
    std::uint32_t title_top, title_bot, title_text; // window title bar
    std::uint32_t border;
    std::uint32_t body;          // window body background
    std::uint32_t panel;         // side panels / cards
    std::uint32_t panel_line;    // separators
    std::uint32_t list, list_alt; // list rows
    std::uint32_t header;        // column headers
    std::uint32_t text, text_dim, text_head;
    std::uint32_t accent, accent2;
    std::uint32_t sel, sel_text;
    std::uint32_t button, button_text;
    std::uint32_t field, field_border;
    std::uint32_t taskbar_top, taskbar_bot, taskbar_text;
    std::uint32_t lcd_bg, lcd_text; // now-playing display
};

struct Theme
{
    const char *name;
    const char *blurb;
    Chrome chrome;
    int radius;
    Palette day;
    bool dark;       // palette already dark (no night conversion)
    bool chat_only;  // Xfire mode
    VisColors vis;
};

const Theme &theme(int id) noexcept;

// Sky / ambient state derived from the local clock.
struct Ambient
{
    float hour;     // 0..24 fractional
    int night;      // 0 (day) .. 256 (night)
    int dusk;       // 0..256 warm sunrise/sunset glow
    std::uint32_t sky_top, sky_bottom, horizon;
};
Ambient ambient_for(float hour, int mode) noexcept; // mode: 0 auto, 1 day, 2 night

// Palette adjusted for the time of day (light themes darken at night).
Palette palette_for(const Theme &t, const Ambient &a) noexcept;

} // namespace rps
