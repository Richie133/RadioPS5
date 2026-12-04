/*
 * RadioPS5 - settings page: theme gallery, day/night, playback options,
 * Soulseek account and credits.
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
const char *kDayNightLabel[3] = {"Day / night: Auto (console clock)", "Day / night: Always day",
                                 "Day / night: Always night"};
}

void App::draw_settings(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    int pad = 16;
    // ---- theme gallery ----
    Rect gal{c.x + pad, c.y + pad, 900, c.h - 2 * pad};
    panel(d, gal, "Themes");
    int cw = (gal.w - 4 * 20) / 3;
    int chh = (gal.h - 60 - 4 * 16) / 3;
    for (int i = 0; i < TH_COUNT; ++i)
    {
        const Theme &t = theme(i);
        Rect card{gal.x + 20 + (i % 3) * (cw + 20), gal.y + 50 + (i / 3) * (chh + 16), cw, chh};
        add_item(ID_S_THEME + i, card, FK_BUTTON);
        bool sel = cfg_.theme == i;
        bool f = focused(ID_S_THEME + i);
        // Mini window preview in the theme's own colours.
        d.round_fill(card, 8, sel ? mix(p.panel, p.accent, 60) : p.list);
        d.round_frame(card, 8, sel ? p.accent : p.panel_line);
        Rect win{card.x + 12, card.y + 12, card.w - 24, card.h - 74};
        d.round_vgrad(win, t.radius, t.day.title_top, t.day.title_bot);
        Rect body{win.x + 4, win.y + 22, win.w - 8, win.h - 26};
        d.fill(body, t.day.body);
        d.fill(Rect{body.x, body.y, body.w / 3, body.h}, t.day.panel);
        for (int k = 0; k < 4; ++k)
            d.fill(Rect{body.x + body.w / 3 + 6, body.y + 6 + k * 16, body.w * 2 / 3 - 12, 12},
                   k == 1 ? t.day.sel : ((k & 1) ? t.day.list_alt : t.day.list));
        for (int b = 0; b < 8; ++b)
        {
            int bh = 6 + ((b * 37 + i * 11) % 22);
            d.fill(Rect{body.x + 6 + b * 9, body.y + body.h - 6 - bh, 7, bh}, mix(t.vis.bar_low, t.vis.bar_high, bh * 9));
        }
        d.fill(Rect{win.x + 8, win.y + 7, 40, 8}, t.day.title_text);
        d.text(card.x + 14, card.y + card.h - 58, t.name, p.text, F_BOLD);
        d.text_fit(card.x + 14, card.y + card.h - 32, t.blurb, card.w - 28, p.text_dim, F_SMALL);
        if (sel)
            glyph(d, card.x + card.w - 26, card.y + card.h - 46, 22, G_STAR, hex(0xf2b01e));
        if (f)
            focus_ring(d, card, 8);
    }

    // ---- options ----
    Rect opt{gal.x + gal.w + pad, c.y + pad, c.x + c.w - pad - (gal.x + gal.w + pad), 400};
    panel(d, opt, "Options");
    int x = opt.x + 18, y = opt.y + 48, w = opt.w - 36;
    button(d, ID_S_DAYNIGHT, Rect{x, y, w, 46}, kDayNightLabel[cfg_.daynight]);
    y += 56;
    char vl[64];
    std::snprintf(vl, sizeof(vl), "Visualizer: %s", vis_name(cfg_.vis_mode));
    button(d, ID_S_VIS, Rect{x, y, w, 46}, vl);
    y += 58;
    toggle(d, ID_S_FMSTATIC, Rect{x, y, w / 2 - 8, 44}, "FM static", cfg_.fm_static);
    toggle(d, ID_S_MP3, Rect{x + w / 2 + 8, y, w / 2 - 8, 44}, "MP3 stations only", cfg_.mp3_only);
    y += 54;
    toggle(d, ID_S_CLOCK, Rect{x, y, w / 2 - 8, 44}, "24-hour clock", cfg_.clock24);
    d.text(x + w / 2 + 8, y + 10, "Local:", p.text, F_BODY);
    field(d, ID_S_COUNTRY, Rect{x + w / 2 + 80, y, w / 2 - 88, 44}, cfg_.country, "US");
    y += 58;
    button(d, ID_S_SCREENOFF, Rect{x, y, w, 46}, "Screen off - keep music playing (R3)");
    y += 58;
    char tz[96];
    std::snprintf(tz, sizeof(tz), "Console time %02d:%02d - %s", now_.hour, now_.minute,
                  amb_.night > 128 ? "night palette" : (amb_.dusk > 100 ? "golden hour" : "day palette"));
    d.text_fit(x, y + 4, tz, w, p.text_dim, F_SMALL);

    // ---- soulseek account ----
    Rect acc{opt.x, opt.y + opt.h + pad, opt.w, 290};
    panel(d, acc, "Soulseek account");
    y = acc.y + 48;
    d.text(x, y + 10, "User", p.text, F_BODY);
    field(d, ID_S_SLSK_USER, Rect{x + 100, y, w - 100, 42}, login_user_, "username");
    y += 52;
    d.text(x, y + 10, "Password", p.text, F_BODY);
    field(d, ID_S_SLSK_PASS, Rect{x + 100, y, w - 100, 42}, login_pass_, "password", true);
    y += 52;
    d.text(x, y + 10, "Server", p.text, F_BODY);
    field(d, ID_S_SLSK_SERVER, Rect{x + 100, y, w - 100, 42}, login_server_, "server.slsknet.org:2242");
    y += 56;
    bool online = slsk_.server_state() == Server::Online;
    button(d, ID_S_SLSK_GO, Rect{x, y, 180, 48}, online ? "Sign out" : "Sign in", !online);
    toggle(d, ID_S_SLSK_AUTO, Rect{x + 196, y + 2, w - 196, 44}, "Sign in at startup", cfg_.slsk_auto);
    d.text_fit(x, acc.y + acc.h - 26, slsk_.status(), w, slsk_.server_state() == Server::Failed ? hex(0xd04040) : p.text_dim, F_SMALL);

    // ---- about ----
    Rect ab{opt.x, acc.y + acc.h + pad, opt.w, c.y + c.h - pad - (acc.y + acc.h + pad)};
    panel(d, ab, "About RadioPS5 (beta)");
    const char *lines[] = {
        "Unofficial, AI-assisted PS5 homebrew. Not affiliated with Sony or any service below.",
        "Stations: radio-browser.info (community run - please support them).",
        "Visualizations ported from VLC media player (VideoLAN, GPL).",
        "Soulseek protocol per the Nicotine+ docs. Support slsknet.org.",
        "MP3: minimp3 (CC0). FLAC: dr_flac. Font: DejaVu Sans.",
        "Only download music you have the right to.",
    };
    for (int i = 0; i < 6; ++i)
        d.text_fit(x, ab.y + 40 + i * 21, lines[i], w, i == 0 ? p.text : p.text_dim, F_SMALL);
    (void)settings_sel_;
}

} // namespace rps
