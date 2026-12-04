/*
 * RadioPS5 - Soulseek chat rooms: generic layout plus the Xfire (chat rooms
 * only), Yahoo! (IMVironment + Audibles) and MSN messenger layouts.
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
// Word-wraps text into at most max_lines lines of width w. Returns count.
int wrap(const char *text, int w, FontId f, char lines[][300], int max_lines) noexcept
{
    int n = 0;
    const char *p = text;
    while (*p && n < max_lines)
    {
        int len = 0, last_space = -1;
        char buf[300];
        while (p[len] && len < 298)
        {
            buf[len] = p[len];
            buf[len + 1] = '\0';
            if (Draw::text_width(buf, f) > w)
                break;
            if (p[len] == ' ')
                last_space = len;
            ++len;
        }
        int take = len;
        if (p[len] && last_space > 0)
            take = last_space + 1;
        if (take <= 0)
            take = 1;
        std::memcpy(lines[n], p, static_cast<std::size_t>(take));
        lines[n][take] = '\0';
        ++n;
        p += take;
    }
    return n;
}

int room_cmp_users(const RoomInfo &a, const RoomInfo &b) noexcept
{
    return static_cast<int>(b.users) - static_cast<int>(a.users);
}
} // namespace

void App::draw_chat_log(Draw &d, const Rect &r, bool bubbles, std::uint32_t text, std::uint32_t head) noexcept
{
    const Palette &p = pal_;
    std::uint32_t tc = text ? text : p.text;
    std::uint32_t hc = head ? head : p.text_head;
    std::uint32_t dc = text ? mix(text, rgb(255, 255, 255), 90) : p.text_dim;
    Rect old = d.clip();
    d.set_clip(r);
    // Measure from the newest line upward.
    int y = r.y + r.h - 8;
    int count = slsk_.chat_count();
    for (int i = count - 1; i >= 0 && y > r.y; --i)
    {
        const ChatLine &cl = slsk_.chat_line(i);
        bool system = cl.user[0] == '*' && !cl.user[1];
        bool me = !std::strcmp(cl.user, slsk_.username());
        char lines[6][300];
        int n = wrap(cl.text, r.w - (bubbles ? 60 : 40), F_BODY, lines, 6);
        int block = (system ? 0 : 22) + n * 24 + 10;
        y -= block;
        if (system)
        {
            for (int k = 0; k < n; ++k)
                d.text(r.x + 14, y + k * 24, lines[k], dc, F_SMALL);
            continue;
        }
        if (bubbles)
        {
            Rect b{r.x + 10, y - 2, r.w - 20, block - 4};
            d.round_fill(b, 8, me ? mix(p.list, p.accent, 40) : mix(p.list, p.panel, 160), 230);
        }
        char hdr[96];
        std::snprintf(hdr, sizeof(hdr), "%s says:", cl.user);
        d.text(r.x + 18, y, hdr, me ? p.accent : hc, F_BOLD);
        for (int k = 0; k < n; ++k)
            d.text(r.x + 30, y + 22 + k * 24, lines[k], tc, F_BODY);
    }
    if (!count)
        d.text(r.x + 14, r.y + 12, slsk_.active_room()[0] ? "Say hi! Messages appear here." : "Pick a room and press Cross to join.",
               dc, F_BODY);
    d.set_clip(old);
}

void App::draw_chat(Draw &d, const Rect &c) noexcept
{
    if (slsk_.server_state() != Server::Online)
    {
        draw_login(d, c, "Chat rooms use your Soulseek account");
        return;
    }
    // Keep rooms sorted by popularity (cheap bubble pass each frame).
    Vec<RoomInfo> &rooms = slsk_.room_list();
    for (std::size_t i = 1; i < rooms.size(); ++i)
        if (room_cmp_users(rooms[i - 1], rooms[i]) > 0)
        {
            RoomInfo t = rooms[i];
            rooms[i] = rooms[i - 1];
            rooms[i - 1] = t;
        }
    switch (th_->chrome)
    {
    case CH_XFIRE:
        draw_chat_xfire(d, c);
        return;
    case CH_YAHOO:
        draw_chat_yahoo(d, c);
        return;
    case CH_MSN:
        draw_chat_msn(d, c);
        return;
    default:
        break;
    }
    const Palette &p = pal_;
    int pad = 14;
    // Rooms.
    Rect rl{c.x + pad, c.y + pad, 360, c.h - 2 * pad};
    panel(d, rl, "Rooms");
    Rect rows{rl.x + 4, rl.y + 40, rl.w - 8, rl.h - 40 - 120};
    add_item(ID_C_ROOMS, rows, FK_LIST);
    bool rf = focused(ID_C_ROOMS);
    int rh = 36;
    int vis = rows.h / rh;
    room_list_.clamp(static_cast<int>(rooms.size()), vis);
    for (int i = 0; i < vis && room_list_.scroll + i < static_cast<int>(rooms.size()); ++i)
    {
        int idx = room_list_.scroll + i;
        Rect row{rows.x, rows.y + i * rh, rows.w - 10, rh - 2};
        bool sel = idx == room_list_.sel;
        bool active = !std::strcmp(rooms[idx].name, slsk_.active_room());
        if (sel || active)
            d.round_vgrad(row, 4, lighten(p.sel, 40), p.sel, sel && rf ? 255 : 130);
        std::uint32_t tc = sel && rf ? p.sel_text : p.text;
        glyph(d, row.x + 16, row.y + rh / 2, 16, G_CHAT, active ? p.accent2 : p.accent);
        d.text_fit(row.x + 34, row.y + 7, rooms[idx].name, row.w - 110, tc, active ? F_BOLD : F_BODY);
        char u[16];
        std::snprintf(u, sizeof(u), "%u", rooms[idx].users);
        d.text(row.x + row.w - 8 - Draw::text_width(u, F_SMALL), row.y + 9, u, sel && rf ? tc : p.text_dim, F_SMALL);
    }
    if (!rooms.size())
        d.text(rows.x + 10, rows.y + 8, "Loading room list...", p.text_dim, F_SMALL);
    if (rf)
        focus_ring(d, rows, 4);
    scrollbar(d, Rect{rows.x + rows.w - 8, rows.y, 8, rows.h}, static_cast<int>(rooms.size()), vis, room_list_.scroll);
    field(d, ID_C_ROOMFIELD, Rect{rl.x + 12, rl.y + rl.h - 112, rl.w - 24, 44}, room_input_, "Room name");
    button(d, ID_C_JOIN, Rect{rl.x + 12, rl.y + rl.h - 60, rl.w / 2 - 18, 48}, "Join", true);
    button(d, ID_C_REFRESH, Rect{rl.x + rl.w / 2 + 6, rl.y + rl.h - 60, rl.w / 2 - 18, 48}, "Refresh");

    // Users.
    Rect ul{c.x + c.w - pad - 300, c.y + pad, 300, c.h - 2 * pad};
    char ut[64];
    std::snprintf(ut, sizeof(ut), "In room (%u)", static_cast<unsigned>(slsk_.room_users().size()));
    panel(d, ul, ut);
    Rect urows{ul.x + 4, ul.y + 40, ul.w - 8, ul.h - 44};
    add_item(ID_C_USERS, urows, FK_LIST);
    bool uf = focused(ID_C_USERS);
    int uvis = urows.h / 32;
    Vec<RoomUser> &users = slsk_.room_users();
    user_list_.clamp(static_cast<int>(users.size()), uvis);
    for (int i = 0; i < uvis && user_list_.scroll + i < static_cast<int>(users.size()); ++i)
    {
        int idx = user_list_.scroll + i;
        Rect row{urows.x, urows.y + i * 32, urows.w - 10, 30};
        if (idx == user_list_.sel && uf)
            d.round_fill(row, 4, p.sel);
        d.disc(row.x + 14, row.y + 15, 6, p.accent2);
        d.text_fit(row.x + 30, row.y + 5, users[idx].name, row.w - 40, idx == user_list_.sel && uf ? p.sel_text : p.text, F_BODY);
    }
    if (uf)
        focus_ring(d, urows, 4);

    // Log + input.
    Rect mid{rl.x + rl.w + pad, c.y + pad, ul.x - pad - (rl.x + rl.w + pad), c.h - 2 * pad};
    char ttl[96];
    std::snprintf(ttl, sizeof(ttl), "%s", slsk_.active_room()[0] ? slsk_.active_room() : "No room joined");
    panel(d, Rect{mid.x, mid.y, mid.w, mid.h - 70}, ttl);
    draw_chat_log(d, Rect{mid.x + 4, mid.y + 38, mid.w - 8, mid.h - 70 - 42}, true);
    field(d, ID_C_INPUT, Rect{mid.x, mid.y + mid.h - 58, mid.w - 140, 52}, chat_input_, "Type a message (Triangle)");
    button(d, ID_C_SEND, Rect{mid.x + mid.w - 128, mid.y + mid.h - 58, 128, 52}, "Send", true);
}

// ------------------------------------------------------------------ Xfire

void App::draw_chat_xfire(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    Vec<RoomInfo> &rooms = slsk_.room_list();
    // Left pane.
    Rect lp{c.x, c.y, 620, c.h};
    d.fill(lp, hex(0x0b111a));
    // Vertical icon tabs.
    for (int i = 0; i < 7; ++i)
    {
        Rect t{lp.x + 6, lp.y + 60 + i * 64, 54, 58};
        d.round_vgrad(t, 6, i == 1 ? hex(0x35506f) : hex(0x2a323d), i == 1 ? hex(0x1c2c40) : hex(0x14181e));
        d.round_frame(t, 6, hex(0x000000));
        const int g[7] = {G_USER, G_CHAT, G_GLOBE, G_DOWN, G_VIS, G_MUSIC, G_STAR};
        glyph(d, t.x + 27, t.y + 29, 26, g[i], i == 1 ? hex(0xffffff) : hex(0x9aa8b8));
    }
    // Header: user + status.
    Rect hdr{lp.x + 68, lp.y + 8, lp.w - 76, 44};
    d.vgrad(hdr, hex(0x24364c), hex(0x101a26));
    d.text(hdr.x + 12, hdr.y + 10, slsk_.username(), hex(0xffffff), F_BOLD);
    d.text(hdr.x + 260, hdr.y + 12, "Online", hex(0xc9d6e6), F_BODY);
    d.fill(Rect{hdr.x + hdr.w - 34, hdr.y + 8, 26, 26}, hex(0x101820));
    glyph(d, hdr.x + hdr.w - 21, hdr.y + 21, 12, G_DOWN, hex(0xc9d6e6));
    // Rooms list with column header like "Name | Playing".
    Rect list{lp.x + 68, lp.y + 60, lp.w - 76, 360};
    d.fill(list, hex(0x132034));
    d.vgrad(Rect{list.x, list.y, list.w, 28}, hex(0x2f4a6a), hex(0x1b2b40));
    d.text(list.x + 24, list.y + 5, "Name", hex(0xffffff), F_SMALL);
    d.text(list.x + 300, list.y + 5, "Chatting", hex(0xffffff), F_SMALL);
    Rect rows{list.x, list.y + 30, list.w, list.h - 30};
    add_item(ID_C_ROOMS, rows, FK_LIST);
    bool rf = focused(ID_C_ROOMS);
    int rh = 30;
    int vis = rows.h / rh - 1;
    room_list_.clamp(static_cast<int>(rooms.size()), vis);
    d.text(rows.x + 8, rows.y + 4, "Rooms Online", hex(0x8fc0ff), F_BOLD);
    glyph(d, rows.x + 4 + Draw::text_width("Rooms Online", F_BOLD) + 18, rows.y + 14, 10, G_DOWN, hex(0x8fc0ff));
    for (int i = 0; i < vis && room_list_.scroll + i < static_cast<int>(rooms.size()); ++i)
    {
        int idx = room_list_.scroll + i;
        Rect row{rows.x, rows.y + (i + 1) * rh, rows.w - 10, rh};
        bool sel = idx == room_list_.sel;
        bool active = !std::strcmp(rooms[idx].name, slsk_.active_room());
        if (sel)
            d.fill(row, rf ? hex(0x3a6ea8) : hex(0x22406a));
        d.round_vgrad(Rect{row.x + 6, row.y + 5, 20, 20}, 4, active ? hex(0x5fd06a) : hex(0x6f8fb8), active ? hex(0x2a8a3a) : hex(0x34507a));
        d.text_fit(row.x + 34, row.y + 5, rooms[idx].name, 250, active ? hex(0xffffff) : hex(0xd9e4f2), active ? F_BOLD : F_BODY);
        char u[40];
        std::snprintf(u, sizeof(u), "%u users chatting", rooms[idx].users);
        d.text_fit(row.x + 300, row.y + 6, u, row.w - 310, hex(0xb8c8dc), F_SMALL);
    }
    if (!rooms.size())
        d.text(rows.x + 10, rows.y + 36, "Loading rooms...", hex(0x7f93ad), F_SMALL);
    if (rf)
        d.frame(rows, hex(0x6fb2ff));
    scrollbar(d, Rect{rows.x + rows.w - 8, rows.y, 8, rows.h}, static_cast<int>(rooms.size()), vis, room_list_.scroll);
    // Chat log + input under the list.
    Rect log{lp.x + 68, list.y + list.h + 10, lp.w - 76, lp.y + lp.h - (list.y + list.h + 10) - 64};
    d.fill(log, hex(0x0f192a));
    d.frame(log, hex(0x2b3f5a));
    draw_chat_log(d, log.inset(2), false);
    field(d, ID_C_INPUT, Rect{log.x, log.y + log.h + 10, log.w - 120, 48}, chat_input_, "Message the room (Triangle)");
    button(d, ID_C_SEND, Rect{log.x + log.w - 110, log.y + log.h + 10, 110, 48}, "Send", true);

    // Right pane: room "profile".
    Rect rp{lp.x + lp.w + 10, c.y, c.w - lp.w - 10, c.h};
    d.fill(rp, hex(0x0f1722));
    d.frame(rp, hex(0x2b3f5a));
    const char *room = slsk_.active_room()[0] ? slsk_.active_room()
                       : (room_list_.sel < static_cast<int>(rooms.size()) ? rooms[room_list_.sel].name : "No room");
    d.text_fit(rp.x + 16, rp.y + 14, room, rp.w - 32, hex(0xffffff), F_TITLE);
    char un[96];
    std::snprintf(un, sizeof(un), "Room: %s", room);
    d.text_fit(rp.x + 16, rp.y + 50, un, rp.w - 32, hex(0xc9d6e6), F_SMALL);
    d.text(rp.x + 16, rp.y + 72, "Profile", p.accent, F_SMALL);
    // "In Game" block.
    d.round_vgrad(Rect{rp.x + 16, rp.y + 104, 72, 72}, 6, hex(0x2f6fd0), hex(0x123a7a));
    glyph(d, rp.x + 52, rp.y + 140, 34, G_CHAT, hex(0xffffff));
    d.text(rp.x + 104, rp.y + 126, slsk_.active_room()[0] ? "In Room" : "Not in a room", hex(0xd9e4f2), F_BODY);
    d.hline(rp.x + 10, rp.y + 192, rp.w - 20, hex(0x2b3f5a));
    d.text(rp.x + 16, rp.y + 202, "Chatting In", hex(0xffffff), F_TITLE);
    d.text_fit(rp.x + 16, rp.y + 238, slsk_.active_room()[0] ? slsk_.active_room() : "-", rp.w - 32, hex(0x8fc0ff), F_BODY);
    d.hline(rp.x + 10, rp.y + 272, rp.w - 20, hex(0x2b3f5a));
    char mt[48];
    std::snprintf(mt, sizeof(mt), "Members (%u)", static_cast<unsigned>(slsk_.room_users().size()));
    d.text(rp.x + 16, rp.y + 282, mt, hex(0xffffff), F_TITLE);
    Rect urows{rp.x + 10, rp.y + 320, rp.w - 20, rp.h - 320 - 70};
    add_item(ID_C_USERS, urows, FK_LIST);
    bool uf = focused(ID_C_USERS);
    Vec<RoomUser> &users = slsk_.room_users();
    int uvis = urows.h / 30;
    user_list_.clamp(static_cast<int>(users.size()), uvis);
    for (int i = 0; i < uvis && user_list_.scroll + i < static_cast<int>(users.size()); ++i)
    {
        int idx = user_list_.scroll + i;
        Rect row{urows.x, urows.y + i * 30, urows.w - 10, 28};
        if (idx == user_list_.sel && uf)
            d.fill(row, hex(0x3a6ea8));
        d.round_vgrad(Rect{row.x + 6, row.y + 4, 20, 20}, 4, hex(0x6f8fb8), hex(0x34507a));
        d.text_fit(row.x + 34, row.y + 4, users[idx].name, row.w - 44, hex(0xd9e4f2), F_BODY);
    }
    if (uf)
        d.frame(urows, hex(0x6fb2ff));
    // "Web search" box -> join room field.
    field(d, ID_C_ROOMFIELD, Rect{rp.x + 10, rp.y + rp.h - 58, rp.w - 120, 46}, room_input_, "Join room...");
    button(d, ID_C_JOIN, Rect{rp.x + rp.w - 104, rp.y + rp.h - 58, 94, 46}, "Join", true);
    (void)p;
}

// ------------------------------------------------------------------ Yahoo!

void App::draw_chat_yahoo(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    Vec<RoomInfo> &rooms = slsk_.room_list();
    // Toolbar row (Video Call / Voice Call ... IMVironment / Activities / Photos).
    Rect tb{c.x, c.y, c.w, 60};
    d.vgrad(tb, p.title_top, p.title_bot);
    const char *left[2] = {"Rooms", "Refresh"};
    for (int i = 0; i < 2; ++i)
    {
        glyph(d, c.x + 40 + i * 110, c.y + 22, 24, i ? G_GLOBE : G_CHAT, rgb(255, 255, 255));
        d.text(c.x + 40 + i * 110 - Draw::text_width(left[i], F_SMALL) / 2, c.y + 38, left[i], rgb(255, 255, 255), F_SMALL);
    }
    const char *right[3] = {"IMVironment", "Activities", "Photos"};
    const int rg[3] = {G_VIS, G_USER, G_STAR};
    for (int i = 0; i < 3; ++i)
    {
        int x = c.x + c.w - 300 + i * 100;
        glyph(d, x, c.y + 22, 24, rg[i], rgb(255, 255, 255));
        d.text(x - Draw::text_width(right[i], F_SMALL) / 2, c.y + 38, right[i], rgb(255, 255, 255), F_SMALL);
    }
    d.text(c.x + 260, c.y + 18, slsk_.active_room()[0] ? slsk_.active_room() : "Yahoo!-style rooms", rgb(255, 255, 255), F_BOLD);

    // Right column: display images + room list.
    int rw = 300;
    Rect rc{c.x + c.w - rw - 8, c.y + 68, rw, c.h - 76};
    d.fill(rc, p.title_bot);
    Rect img{rc.x + 50, rc.y + 10, 200, 150};
    char st[160];
    player_.info(st, sizeof(st), nullptr, 0, nullptr, 0);
    avatar(d, img, st[0] ? st : "Radio", 4);
    Rect rows{rc.x + 6, img.y + img.h + 14, rc.w - 12, rc.h - (img.h + 14) - 170};
    d.fill(rows, p.list);
    add_item(ID_C_ROOMS, rows, FK_LIST);
    bool rf = focused(ID_C_ROOMS);
    int rh = 30;
    int vis = rows.h / rh;
    room_list_.clamp(static_cast<int>(rooms.size()), vis);
    for (int i = 0; i < vis && room_list_.scroll + i < static_cast<int>(rooms.size()); ++i)
    {
        int idx = room_list_.scroll + i;
        Rect row{rows.x, rows.y + i * rh, rows.w - 8, rh};
        bool sel = idx == room_list_.sel;
        if (sel)
            d.fill(row, rf ? p.sel : mix(p.list, p.sel, 110));
        d.disc(row.x + 14, row.y + 15, 8, !std::strcmp(rooms[idx].name, slsk_.active_room()) ? hex(0xffd21f) : hex(0xd8d0e0));
        d.text_fit(row.x + 30, row.y + 5, rooms[idx].name, row.w - 80, p.text, F_SMALL);
        char u[12];
        std::snprintf(u, sizeof(u), "%u", rooms[idx].users);
        d.text(row.x + row.w - 44, row.y + 6, u, p.text_dim, F_SMALL);
    }
    if (rf)
        focus_ring(d, rows, 2);
    avatar(d, Rect{rc.x + 50, rc.y + rc.h - 150, 200, 140}, slsk_.username(), 4);

    // IMVironment conversation pane.
    Rect conv{c.x + 8, c.y + 68, rc.x - 16 - c.x, c.h - 76 - 230};
    d.fill(conv, hex(0xfbd3d9));
    d.vgrad(conv, hex(0xfde1e5), hex(0xf6b9c3));
    // Visualizer behind the conversation (like an animated IMVironment).
    Rect vb{conv.x + conv.w / 2 - 260, conv.y + 40, 520, conv.h - 80};
    VisColors vc = th_->vis;
    vc.bar_low = hex(0xf7a8b8);
    vc.bar_high = hex(0xf27e94);
    vis_.draw(d, vb, cfg_.vis_mode == VIS_SCOPE ? VIS_SCOPE : VIS_SPECTROMETER, vc);
    for (int i = 0; i < 7; ++i)
    {
        int hx = conv.x + 40 + (i * 211) % (conv.w - 80);
        int hy = conv.y + conv.h - static_cast<int>((ticks_ / 28 + i * 131) % static_cast<unsigned>(conv.h));
        glyph(d, hx, hy, 16 + (i % 3) * 8, G_HEART, hex(0xf06a86));
    }
    d.text(conv.x + 10, conv.y + 6, "Show Recent Messages", hex(0x2a5bd7), F_SMALL);
    d.text(conv.x + 10 + Draw::text_width("Show Recent Messages", F_SMALL) + 8, conv.y + 6, "(F3)", hex(0x7d6a88), F_SMALL);
    draw_chat_log(d, Rect{conv.x + 4, conv.y + 28, conv.w - 8, conv.h - 32}, false, hex(0x2a0a30), hex(0x7a1f8c));

    // Audibles strip -> favourite stations.
    Rect aud{conv.x, conv.y + conv.h, conv.w, 112};
    d.fill(aud, rgb(255, 255, 255));
    d.frame(aud, p.panel_line);
    d.fill(Rect{aud.x, aud.y, aud.w, 26}, p.title_bot);
    d.text(aud.x + 10, aud.y + 4, "Audibles", hex(0xffd21f), F_BOLD);
    d.text(aud.x + 24 + Draw::text_width("Audibles", F_BOLD), aud.y + 5, "Your favorite stations - Cross to play", rgb(255, 255, 255), F_SMALL);
    int na = static_cast<int>(favorites_.size()) < 10 ? static_cast<int>(favorites_.size()) : 10;
    for (int i = 0; i < na; ++i)
    {
        Rect a{aud.x + 14 + i * 80, aud.y + 32, 70, 70};
        add_item(ID_C_AUDIBLE + i, a, FK_BUTTON);
        avatar(d, a, favorites_[i].name, 35);
        if (focused(ID_C_AUDIBLE + i))
            focus_ring(d, a, 35);
    }
    if (!na)
        d.text(aud.x + 14, aud.y + 54, "Add favorites on the Radio page (Square) to fill your Audibles.", hex(0x7d6a88), F_SMALL);
    // Formatting toolbar + input.
    Rect fmt{conv.x, aud.y + aud.h, conv.w, 40};
    d.vgrad(fmt, hex(0xf6f0fa), hex(0xe2d2ec));
    const char *tools[4] = {"B", "I", "U", "Palatino Linotype"};
    int tx = fmt.x + 10;
    for (int i = 0; i < 4; ++i)
    {
        Rect t{tx, fmt.y + 6, i < 3 ? 28 : 180, 28};
        d.fill(t, rgb(255, 255, 255));
        d.frame(t, p.panel_line);
        d.text_center(t, tools[i], p.text, i < 3 ? F_BOLD : F_SMALL);
        tx += t.w + 6;
    }
    char clock[24];
    std::snprintf(clock, sizeof(clock), "%02d:%02d:%02d", now_.hour, now_.minute, now_.second);
    Rect lcd{tx + 20, fmt.y + 5, 150, 30};
    d.fill(lcd, hex(0x0a1a3a));
    d.text_center(lcd, clock, hex(0x9fd0ff), F_BOLD);
    field(d, ID_C_INPUT, Rect{conv.x, fmt.y + fmt.h + 8, conv.w - 130, 60}, chat_input_, "Type here (Triangle)");
    button(d, ID_C_SEND, Rect{conv.x + conv.w - 120, fmt.y + fmt.h + 12, 120, 52}, "Send", true);
    // Users (hidden list for navigation completeness is not needed here).
}

// ------------------------------------------------------------------ MSN

void App::draw_chat_msn(Draw &d, const Rect &c) noexcept
{
    const Palette &p = pal_;
    Vec<RoomInfo> &rooms = slsk_.room_list();
    Rect left{c.x + 10, c.y + 10, 520, c.h - 20};
    d.round_fill(left, 6, p.body);
    d.round_frame(left, 6, p.panel_line);
    Rect pic{left.x + 14, left.y + 14, 80, 80};
    d.round_fill(Rect{pic.x - 4, pic.y - 4, pic.w + 8, pic.h + 8}, 10, p.accent2);
    avatar(d, pic, slsk_.username(), 8);
    d.text(pic.x + pic.w + 16, pic.y + 4, slsk_.username(), p.text, F_TITLE);
    d.text(pic.x + pic.w + 16, pic.y + 40, "(Online)", p.text_dim, F_SMALL);
    char st[160];
    player_.info(nullptr, 0, st, sizeof(st), nullptr, 0);
    d.text_fit(pic.x + pic.w + 16, pic.y + 60, st[0] ? st : "<Share a quick message>", left.w - pic.w - 50, p.text_dim, F_SMALL);
    // Rooms group.
    int y = pic.y + pic.h + 20;
    char g1[48];
    std::snprintf(g1, sizeof(g1), "Chat rooms (%u)", static_cast<unsigned>(rooms.size()));
    glyph(d, left.x + 20, y + 11, 10, G_DOWN, p.text_head);
    d.text(left.x + 34, y, g1, p.text_head, F_BOLD);
    Rect rows{left.x + 8, y + 30, left.w - 16, (left.h - (y + 30 - left.y)) / 2 - 20};
    add_item(ID_C_ROOMS, rows, FK_LIST);
    bool rf = focused(ID_C_ROOMS);
    int rh = 34;
    int vis = rows.h / rh;
    room_list_.clamp(static_cast<int>(rooms.size()), vis);
    for (int i = 0; i < vis && room_list_.scroll + i < static_cast<int>(rooms.size()); ++i)
    {
        int idx = room_list_.scroll + i;
        Rect row{rows.x, rows.y + i * rh, rows.w - 10, rh - 2};
        bool sel = idx == room_list_.sel;
        bool active = !std::strcmp(rooms[idx].name, slsk_.active_room());
        if (sel)
            d.round_vgrad(row, 4, lighten(p.sel, 50), p.sel, rf ? 255 : 120);
        d.disc(row.x + 16, row.y + 16, 8, active ? p.accent2 : hex(0xa9b2bd));
        char lab[96];
        std::snprintf(lab, sizeof(lab), "%s (%u)", rooms[idx].name, rooms[idx].users);
        d.text_fit(row.x + 34, row.y + 6, lab, row.w - 44, p.text, active ? F_BOLD : F_BODY);
    }
    if (rf)
        focus_ring(d, rows, 4);
    // Online group: room members.
    int y2 = rows.y + rows.h + 10;
    char g2[48];
    std::snprintf(g2, sizeof(g2), "Online (%u)", static_cast<unsigned>(slsk_.room_users().size()));
    glyph(d, left.x + 20, y2 + 11, 10, G_DOWN, p.text_head);
    d.text(left.x + 34, y2, g2, p.text_head, F_BOLD);
    Rect urows{left.x + 8, y2 + 30, left.w - 16, left.y + left.h - (y2 + 30) - 8};
    add_item(ID_C_USERS, urows, FK_LIST);
    bool uf = focused(ID_C_USERS);
    Vec<RoomUser> &users = slsk_.room_users();
    int uvis = urows.h / 32;
    user_list_.clamp(static_cast<int>(users.size()), uvis);
    for (int i = 0; i < uvis && user_list_.scroll + i < static_cast<int>(users.size()); ++i)
    {
        int idx = user_list_.scroll + i;
        Rect row{urows.x, urows.y + i * 32, urows.w - 10, 30};
        if (idx == user_list_.sel && uf)
            d.round_fill(row, 4, p.sel);
        d.disc(row.x + 16, row.y + 15, 7, p.accent2);
        d.disc(row.x + 14, row.y + 12, 3, rgb(255, 255, 255), 120);
        d.text_fit(row.x + 34, row.y + 4, users[idx].name, row.w - 44, p.text, F_BODY);
    }
    if (uf)
        focus_ring(d, urows, 4);

    // Conversation.
    Rect conv{left.x + left.w + 12, c.y + 10, c.x + c.w - 10 - (left.x + left.w + 12), c.h - 20};
    d.round_fill(conv, 6, p.body);
    d.round_frame(conv, 6, p.panel_line);
    Rect top{conv.x + 1, conv.y + 1, conv.w - 2, 60};
    d.round_vgrad(top, 6, lighten(p.title_top, 40), p.panel);
    d.text(top.x + 16, top.y + 16, "To:", p.text_dim, F_BODY);
    d.text_fit(top.x + 56, top.y + 14, slsk_.active_room()[0] ? slsk_.active_room() : "(join a room)", top.w - 80, p.text, F_TITLE);
    Rect msgs{conv.x + 14, conv.y + 74, conv.w - 28 - 240, conv.h - 74 - 140};
    d.fill(msgs, p.list);
    d.frame(msgs, p.panel_line);
    d.text(msgs.x + 10, msgs.y + 8, "Never give out your password or credit card number in an instant message conversation.",
           p.text_dim, F_SMALL);
    draw_chat_log(d, Rect{msgs.x + 2, msgs.y + 34, msgs.w - 4, msgs.h - 36}, false);
    Rect dp{msgs.x + msgs.w + 14, msgs.y, 212, 212};
    d.round_fill(Rect{dp.x - 3, dp.y - 3, dp.w + 6, dp.h + 6}, 8, p.panel_line);
    avatar(d, dp, slsk_.active_room()[0] ? slsk_.active_room() : "Room", 8);
    Rect dp2{dp.x, msgs.y + msgs.h - 212, 212, 212};
    d.round_fill(Rect{dp2.x - 3, dp2.y - 3, dp2.w + 6, dp2.h + 6}, 8, p.panel_line);
    avatar(d, dp2, slsk_.username(), 8);
    field(d, ID_C_INPUT, Rect{msgs.x, msgs.y + msgs.h + 50, msgs.w - 130, 70}, chat_input_, "Type a message (Triangle)");
    button(d, ID_C_SEND, Rect{msgs.x + msgs.w - 120, msgs.y + msgs.h + 60, 120, 52}, "Send", true);
    // Emoticon row.
    for (int i = 0; i < 6; ++i)
    {
        int ex = msgs.x + 16 + i * 40, ey = msgs.y + msgs.h + 24;
        d.disc(ex, ey, 13, hex(0xffd21f));
        d.disc(ex - 4, ey - 3, 2, hex(0x5a3a00));
        d.disc(ex + 4, ey - 3, 2, hex(0x5a3a00));
        d.line(static_cast<float>(ex - 6), static_cast<float>(ey + 4), static_cast<float>(ex + 6), static_cast<float>(ey + 4), 1.6f, hex(0x5a3a00));
    }
}

} // namespace rps
