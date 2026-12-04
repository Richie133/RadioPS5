/*
 * RadioPS5 - theme palettes and the day/night cycle.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "theme.hpp"

namespace rps
{
namespace
{
#define H(x) hex(0x##x)
// Field order: title_top, title_bot, title_text, border, body, panel, panel_line,
// list, list_alt, header, text, text_dim, text_head, accent, accent2, sel,
// sel_text, button, button_text, field, field_border, taskbar_top, taskbar_bot,
// taskbar_text, lcd_bg, lcd_text.
const Theme kThemes[TH_COUNT] = {
    {"Aero", "Windows 7-era glass, the all-rounder", CH_AERO, 8,
     {H(a9c8ea), H(6d9bd1), H(14304f), H(3c6ea5), H(f0f4f9), H(e2ebf6), H(c5d5e8), H(ffffff),
      H(f4f8fc), H(e9eff7), H(1e1e1e), H(65748a), H(1e395b), H(3a7bd5), H(7cc1ff), H(cde6fc),
      H(000000), H(eaf0f7), H(1e1e1e), H(ffffff), H(a7bad3), H(3a6595), H(13243a), H(ffffff),
      H(17222f), H(cfe7ff)},
     false, false,
     {H(2a7fff), H(9fe3ff), H(ffffff), H(5fb6ff), H(9fe3ff), H(e8f4ff)}},
    {"Radio", "Classic hi-fi tuner: walnut, brushed metal, amber dial", CH_RADIO, 6,
     {H(6b3f1f), H(3e220f), H(f3e3c3), H(2a170a), H(e9dfc8), H(d8ccb0), H(b9a982), H(f6efdd),
      H(ece2c9), H(cbbd9a), H(2b1d0e), H(7a6648), H(5a3a16), H(c2401c), H(e7a33a), H(e7a33a),
      H(1a1007), H(c9b994), H(2b1d0e), H(fffaf0), H(9c8a62), H(4a2e18), H(1f1209), H(f3e3c3),
      H(1c1408), H(ffb340)},
     false, false,
     {H(ff8a1a), H(ffd27a), H(fff3d6), H(ffb340), H(ffd27a), H(c2401c)}},
    {"MSN", "Messenger mode: stations are your contacts", CH_MSN, 6,
     {H(e3eff9), H(bcd7f0), H(1d3557), H(8eb4dc), H(ffffff), H(eef5fc), H(c9dcef), H(ffffff),
      H(f7fbff), H(e4eef9), H(1b1b1b), H(6f7f91), H(1d5dab), H(3b8ad8), H(5fbf3b), H(d7e9fb),
      H(000000), H(f1f6fc), H(1b1b1b), H(ffffff), H(9bbbe0), H(3a6ea8), H(173a63), H(ffffff),
      H(eaf3fc), H(1d5dab)},
     false, false,
     {H(3b8ad8), H(8fd0ff), H(5fbf3b), H(3b8ad8), H(5fbf3b), H(1d5dab)}},
    {"Yahoo!", "Messenger mode with an IMVironment visualizer and Audibles", CH_YAHOO, 6,
     {H(7a3a9e), H(4b1a66), H(ffffff), H(3a1050), H(f4eef8), H(e7dbef), H(c9b2d9), H(ffffff),
      H(faf6fc), H(e2d2ec), H(1e1024), H(7d6a88), H(5b2a7a), H(7b2fa3), H(ff4f8b), H(e6d3f1),
      H(000000), H(efe6f5), H(2e1840), H(ffffff), H(b394c9), H(6a2c8c), H(2e0f40), H(ffffff),
      H(f9c9cf), H(8c1b4d)},
     false, false,
     {H(e05a8a), H(ffb3cf), H(ffffff), H(ff4f8b), H(b44be0), H(ffffff)}},
    {"Xfire", "Chat rooms only - gamer-night blue, music keeps playing", CH_XFIRE, 4,
     {H(2e3e52), H(121923), H(c9d6e6), H(000000), H(0f1722), H(16233a), H(2b3f5a), H(132034),
      H(0f192a), H(1d2c42), H(d9e4f2), H(7f93ad), H(ffffff), H(3f7fd8), H(a01d2b), H(3a6ea8),
      H(ffffff), H(22324a), H(d9e4f2), H(eef2f7), H(000000), H(1b2533), H(090d13), H(c9d6e6),
      H(0b1220), H(6fb2ff)},
     true, true,
     {H(3f7fd8), H(a8d0ff), H(ffffff), H(6fb2ff), H(e04050), H(ffffff)}},
    {"Winamp", "It really whips: classic player skin + VLC visuals", CH_WINAMP, 0,
     {H(55557a), H(2c2c40), H(e0d8a0), H(0c0c14), H(2a2a3a), H(232331), H(3e3e52), H(000000),
      H(06060e), H(1c1c28), H(00e000), H(5f9a5f), H(ffffff), H(e0c040), H(00e000), H(0000c6),
      H(ffffff), H(5c5c74), H(e8e8f0), H(000000), H(5c5c74), H(33334a), H(14141e), H(d8d8e8),
      H(000000), H(00e000)},
     true, false,
     {H(18b818), H(ffe000), H(c0c0c0), H(00e000), H(00e000), H(e0e0e0)}},
    {"LimeWire", "Green P2P look for Soulseek search and downloads", CH_LIME, 5,
     {H(555555), H(2f2f2f), H(ffffff), H(1f1f1f), H(f2f2f2), H(e4e9df), H(c8cdc2), H(ffffff),
      H(f3f7ef), H(dfe5d8), H(1f1f1f), H(6c7764), H(2e5d1d), H(5b9b2f), H(9ed36a), H(cfe8b8),
      H(000000), H(e8ece4), H(1f1f1f), H(ffffff), H(9aa88d), H(3c3c3c), H(1a1a1a), H(ffffff),
      H(24331b), H(b9f07d)},
     false, false,
     {H(5b9b2f), H(c8f08f), H(ffffff), H(9ed36a), H(5b9b2f), H(2e5d1d)}},
    {"iTunes", "Brushed-aluminium jukebox with an LCD now-playing panel", CH_ITUNES, 6,
     {H(d9d9d9), H(a6a6a6), H(222222), H(6b6b6b), H(ffffff), H(d3dae4), H(b5bdc8), H(ffffff),
      H(eef3fa), H(e6e6e6), H(111111), H(6a6a6a), H(3d4b5c), H(3875d7), H(9bb8e3), H(3875d7),
      H(ffffff), H(e6e6e6), H(222222), H(ffffff), H(8d8d8d), H(5a5a5a), H(2b2b2b), H(ffffff),
      H(e7ecd6), H(25261f)},
     false, false,
     {H(3875d7), H(9bc4ff), H(25261f), H(3875d7), H(7a8ca0), H(25261f)}},
    {"Zune", "Late-2009 dark media player with magenta accents", CH_ZUNE, 0,
     {H(2a2a2a), H(141414), H(ffffff), H(000000), H(161616), H(1f1f1f), H(333333), H(161616),
      H(1c1c1c), H(1f1f1f), H(f1f1f1), H(8c8c8c), H(ffffff), H(ec008c), H(f37021), H(ec008c),
      H(ffffff), H(2b2b2b), H(f1f1f1), H(2a2a2a), H(555555), H(1e1e1e), H(000000), H(ffffff),
      H(000000), H(ec008c)},
     true, false,
     {H(ec008c), H(f37021), H(ffffff), H(ec008c), H(f37021), H(ffffff)}},
};
#undef H

struct SkyKey
{
    float h;
    std::uint32_t top, bottom;
};
const SkyKey kSky[] = {
    {0.0f, hex(0x060a1c), hex(0x18213f)},  {4.8f, hex(0x0a1030), hex(0x26305a)},
    {5.8f, hex(0x1d2a5e), hex(0x6d5585)},  {6.6f, hex(0x3a64a8), hex(0xf2a05a)},
    {8.0f, hex(0x3d84d4), hex(0xa8d3f4)},  {12.0f, hex(0x2c7bd4), hex(0xc0e4ff)},
    {16.5f, hex(0x3577c8), hex(0xcadff0)}, {18.2f, hex(0x34509c), hex(0xf4894a)},
    {19.3f, hex(0x1d2759), hex(0x7a4a7e)}, {20.6f, hex(0x0b1232), hex(0x222c56)},
    {24.0f, hex(0x060a1c), hex(0x18213f)},
};

int ramp(float x, float a, float b) noexcept
{
    if (x <= a)
        return 0;
    if (x >= b)
        return 256;
    return static_cast<int>((x - a) / (b - a) * 256.f);
}
} // namespace

const Theme &theme(int id) noexcept
{
    if (id < 0 || id >= TH_COUNT)
        id = 0;
    return kThemes[id];
}

Ambient ambient_for(float hour, int mode) noexcept
{
    if (mode == 1)
        hour = 12.5f;
    else if (mode == 2)
        hour = 23.0f;
    Ambient a{};
    a.hour = hour;
    int k = 0;
    while (k + 1 < static_cast<int>(sizeof(kSky) / sizeof(kSky[0])) - 1 && hour >= kSky[k + 1].h)
        ++k;
    float span = kSky[k + 1].h - kSky[k].h;
    int t = span > 0 ? static_cast<int>((hour - kSky[k].h) / span * 256.f) : 0;
    a.sky_top = mix(kSky[k].top, kSky[k + 1].top, t);
    a.sky_bottom = mix(kSky[k].bottom, kSky[k + 1].bottom, t);
    // Night: full before 5:00 and after 20:30, ramps around dawn/dusk.
    if (hour < 12.f)
        a.night = 256 - ramp(hour, 5.0f, 7.2f);
    else
        a.night = ramp(hour, 18.4f, 20.6f);
    auto glow = [](float h, float c) {
        float d = h - c;
        if (d < 0)
            d = -d;
        return d >= 1.2f ? 0 : static_cast<int>((1.2f - d) / 1.2f * 256.f);
    };
    int g1 = glow(hour, 6.6f), g2 = glow(hour, 18.4f);
    a.dusk = g1 > g2 ? g1 : g2;
    a.horizon = mix(a.sky_bottom, hex(0xffb070), a.dusk / 2);
    return a;
}

Palette palette_for(const Theme &t, const Ambient &a) noexcept
{
    Palette p = t.day;
    // Taskbars always pick up a little of the sky.
    if (t.dark || a.night <= 0)
        return p;
    int n = a.night * 7 / 8;
    // Night surfaces keep a hint of the theme's own hue (warm for the walnut
    // radio, purple for Yahoo!, blue for Aero...).
    const std::uint32_t hue = t.day.title_bot;
    const std::uint32_t dark_bg = mix(hex(0x161c28), darken(hue, 170), 150);
    const std::uint32_t dark_panel = mix(hex(0x1d2533), darken(hue, 150), 150);
    const std::uint32_t light_text = hex(0xe6edf6);
    auto bg = [&](std::uint32_t c, std::uint32_t target) { return mix(c, mix(target, c, 40), n); };
    p.body = bg(p.body, dark_bg);
    p.panel = bg(p.panel, dark_panel);
    p.list = bg(p.list, dark_bg);
    p.list_alt = bg(p.list_alt, lighten(dark_bg, 12));
    p.header = bg(p.header, lighten(dark_panel, 20));
    p.field = bg(p.field, darken(dark_bg, 60));
    p.button = bg(p.button, lighten(dark_panel, 30));
    p.panel_line = mix(p.panel_line, hex(0x323d50), n);
    p.field_border = mix(p.field_border, hex(0x45536b), n);
    p.text = mix(p.text, light_text, n);
    p.text_head = mix(p.text_head, lighten(p.accent, 150), n);
    p.button_text = mix(p.button_text, light_text, n);
    p.text_dim = mix(p.text_dim, hex(0x8d9bb0), n);
    p.sel = mix(p.sel, mix(p.accent, hex(0x1c2a44), 120), n);
    p.sel_text = mix(p.sel_text, hex(0xffffff), n);
    p.title_top = mix(p.title_top, darken(p.title_top, 150), n);
    p.title_bot = mix(p.title_bot, darken(p.title_bot, 150), n);
    p.title_text = mix(p.title_text, light_text, n);
    p.border = mix(p.border, hex(0x0a0d14), n / 2);
    return p;
}

} // namespace rps
