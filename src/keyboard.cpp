/*
 * RadioPS5 - on-screen keyboard implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "keyboard.hpp"

#include <cstring>

#include "core.hpp"
#include "theme.hpp"

namespace rps
{
namespace
{
// Each key is a UTF-8 string; rows are space-separated lists.
const char *const kPages[4][4] = {
    {"1 2 3 4 5 6 7 8 9 0 -", "q w e r t y u i o p '", "a s d f g h j k l : /", "z x c v b n m , . ? !"},
    {"1 2 3 4 5 6 7 8 9 0 _", "Q W E R T Y U I O P \"", "A S D F G H J K L ; /", "Z X C V B N M < > ? !"},
    {"! @ # $ % ^ & * ( ) =", "~ ` + [ ] { } | \\ ; :", "< > \" ' , . ? / - _ *", "\xc2\xa3 \xe2\x82\xac \xc2\xa5 \xc2\xa7 \xc2\xb0 \xc2\xb1 \xc2\xb5 \xc2\xbf \xc2\xa1 & #"},
    {"\xc3\xa0 \xc3\xa1 \xc3\xa2 \xc3\xa4 \xc3\xa3 \xc3\xa5 \xc3\xa6 \xc3\xa7 \xc3\xa8 \xc3\xa9 \xc3\xaa",
     "\xc3\xab \xc3\xac \xc3\xad \xc3\xae \xc3\xaf \xc3\xb1 \xc3\xb2 \xc3\xb3 \xc3\xb4 \xc3\xb6 \xc3\xb5",
     "\xc3\xb8 \xc3\xb9 \xc3\xba \xc3\xbb \xc3\xbc \xc3\xbd \xc3\xbf \xc3\x9f \xc3\x80 \xc3\x89 \xc3\x91",
     "\xc3\x84 \xc3\x96 \xc3\x9c \xc3\x87 \xc3\x85 \xc3\x98 \xc3\x86 \xc2\xab \xc2\xbb . ,"},
};
constexpr int kKeys = 11;

enum FnKey
{
    FN_SHIFT = 0,
    FN_SYM,
    FN_ACCENT,
    FN_SPACE,
    FN_DOTCOM,
    FN_DEL,
    FN_CLEAR,
    FN_OK,
    FN_COUNT,
};
const char *kFnLabel[FN_COUNT] = {"Shift", "#+=", "\xc3\xa0\xc3\xa9\xc3\xbc", "Space", ".com", "Delete", "Clear", "Done"};
const int kFnWidth[FN_COUNT] = {120, 100, 100, 256, 100, 120, 100, 140};

constexpr int kCellW = 92;
constexpr int kCellH = 70;
constexpr int kGap = 8;
constexpr int kPanelW = kKeys * (kCellW + kGap) + 40 - kGap;
constexpr int kPanelH = 5 * (kCellH + kGap) + 190;

// Extracts the col-th space-separated token of row into out.
bool token(const char *row, int col, char *out, int cap) noexcept
{
    int idx = 0;
    const char *p = row;
    while (*p)
    {
        while (*p == ' ')
            ++p;
        const char *start = p;
        while (*p && *p != ' ')
            ++p;
        if (p == start)
            break;
        if (idx == col)
        {
            int n = static_cast<int>(p - start);
            if (n > cap - 1)
                n = cap - 1;
            std::memcpy(out, start, static_cast<std::size_t>(n));
            out[n] = '\0';
            return true;
        }
        ++idx;
    }
    out[0] = '\0';
    return false;
}
} // namespace

void Keyboard::open(const char *title, const char *initial, int max_len, bool password) noexcept
{
    open_ = true;
    done_ = false;
    confirmed_ = false;
    password_ = password;
    show_password_ = false;
    max_len_ = max_len > 0 && max_len < 255 ? max_len : 255;
    page_ = 0;
    sel_row_ = 1;
    sel_col_ = 0;
    copy_str(title_, sizeof(title_), title ? title : "Input");
    copy_str(buffer_, sizeof(buffer_), initial ? initial : "");
    len_ = static_cast<int>(std::strlen(buffer_));
}

int Keyboard::row_len(int row) const noexcept
{
    return row == 4 ? FN_COUNT : kKeys;
}

const char *Keyboard::key_label(int row, int col) const noexcept
{
    static char buf[8];
    token(kPages[page_][row], col, buf, sizeof(buf));
    return buf;
}

void Keyboard::insert(const char *s) noexcept
{
    int n = static_cast<int>(std::strlen(s));
    if (len_ + n > max_len_)
        return;
    std::memcpy(buffer_ + len_, s, static_cast<std::size_t>(n));
    len_ += n;
    buffer_[len_] = '\0';
    if (page_ == 1)
        page_ = 0; // one-shot shift
}

void Keyboard::backspace() noexcept
{
    if (len_ <= 0)
        return;
    // Remove a whole UTF-8 sequence.
    --len_;
    while (len_ > 0 && (static_cast<unsigned char>(buffer_[len_]) & 0xc0) == 0x80)
        --len_;
    buffer_[len_] = '\0';
}

void Keyboard::press_selected() noexcept
{
    if (sel_row_ < 4)
    {
        insert(key_label(sel_row_, sel_col_));
        return;
    }
    switch (sel_col_)
    {
    case FN_SHIFT:
        page_ = page_ == 1 ? 0 : 1;
        break;
    case FN_SYM:
        page_ = page_ == 2 ? 0 : 2;
        break;
    case FN_ACCENT:
        page_ = page_ == 3 ? 0 : 3;
        break;
    case FN_SPACE:
        insert(" ");
        break;
    case FN_DOTCOM:
        insert(".com");
        break;
    case FN_DEL:
        backspace();
        break;
    case FN_CLEAR:
        len_ = 0;
        buffer_[0] = '\0';
        break;
    case FN_OK:
        open_ = false;
        done_ = true;
        confirmed_ = true;
        break;
    default:
        break;
    }
}

void Keyboard::handle(const PadState &pad) noexcept
{
    if (!open_)
        return;
    std::uint32_t pressed = pad.pressed;
    auto fn_col_from_key = [](int col) {
        int x = col * (kCellW + kGap) + kCellW / 2;
        int acc = 0;
        for (int i = 0; i < FN_COUNT; ++i)
        {
            if (x < acc + kFnWidth[i] + kGap)
                return i;
            acc += kFnWidth[i] + kGap;
        }
        return FN_COUNT - 1;
    };
    auto key_col_from_fn = [](int fn) {
        int acc = 0;
        for (int i = 0; i < fn; ++i)
            acc += kFnWidth[i] + kGap;
        int x = acc + kFnWidth[fn] / 2;
        int col = x / (kCellW + kGap);
        return col >= kKeys ? kKeys - 1 : col;
    };
    if (pressed & kPadDown)
    {
        int nr = (sel_row_ + 1) % 5;
        if (nr == 4)
            sel_col_ = fn_col_from_key(sel_col_);
        else if (sel_row_ == 4)
            sel_col_ = key_col_from_fn(sel_col_);
        sel_row_ = nr;
    }
    if (pressed & kPadUp)
    {
        int nr = (sel_row_ + 4) % 5;
        if (nr == 4)
            sel_col_ = fn_col_from_key(sel_col_);
        else if (sel_row_ == 4)
            sel_col_ = key_col_from_fn(sel_col_);
        sel_row_ = nr;
    }
    if (pressed & kPadRight)
        sel_col_ = (sel_col_ + 1) % row_len(sel_row_);
    if (pressed & kPadLeft)
        sel_col_ = (sel_col_ + row_len(sel_row_) - 1) % row_len(sel_row_);
    if (pressed & kPadCross)
        press_selected();
    if (pressed & kPadSquare)
        backspace();
    if (pressed & kPadTriangle)
        insert(" ");
    if (pressed & kPadL1)
        page_ = page_ == 1 ? 0 : 1;
    if (pressed & kPadR1)
        page_ = page_ == 2 ? 0 : 2;
    if (pressed & kPadL3)
        show_password_ = !show_password_;
    if (pressed & (kPadOptions | kPadR2))
    {
        open_ = false;
        done_ = true;
        confirmed_ = true;
    }
    if (pressed & kPadCircle)
    {
        open_ = false;
        done_ = true;
        confirmed_ = false;
    }
}

void Keyboard::draw(Draw &d, const Palette &p, const Theme &t) noexcept
{
    if (!open_)
        return;
    ++blink_;
    d.fill_alpha(Rect{0, 0, kScreenW, kScreenH}, rgb(0, 0, 0), 150);

    int px = (kScreenW - kPanelW) / 2;
    int py = (kScreenH - kPanelH) / 2 + 20;
    Rect panel{px, py, kPanelW, kPanelH};
    int rad = t.radius + 4;
    d.shadow(panel, rad, 16, 140);
    d.round_vgrad(panel, rad, lighten(p.panel, 20), p.body);
    d.round_frame(panel, rad, p.border);
    Rect bar{px + 1, py + 1, kPanelW - 2, 44};
    d.round_vgrad(bar, rad, p.title_top, p.title_bot);
    d.text(px + 20, py + 11, title_, p.title_text, F_BOLD);
    const char *pages[4] = {"abc", "ABC", "#+=", "accents"};
    d.text(px + kPanelW - 120, py + 13, pages[page_], p.title_text, F_SMALL);

    // Text field.
    Rect f{px + 20, py + 58, kPanelW - 40, 56};
    d.round_fill(f, 6, p.field);
    d.round_frame(f, 6, p.accent);
    char shown[256];
    if (password_ && !show_password_)
    {
        int n = 0;
        for (const char *s = buffer_; *s; ++s)
            if ((static_cast<unsigned char>(*s) & 0xc0) != 0x80 && n < 255)
                shown[n++] = '*';
        shown[n] = '\0';
    }
    else
        copy_str(shown, sizeof(shown), buffer_);
    int tw = Draw::text_width(shown, F_BIG);
    int tx = f.x + 14;
    if (tw > f.w - 40)
        tx = f.x + f.w - 26 - tw; // keep the caret visible
    Rect old = d.clip();
    d.set_clip(Rect{f.x + 4, f.y, f.w - 8, f.h});
    int end = d.text(tx, f.y + 8, shown, p.text, F_BIG);
    if ((blink_ / 15) % 2 == 0)
        d.fill(Rect{end + 2, f.y + 10, 3, f.h - 20}, p.accent);
    d.set_clip(old);

    // Key grid.
    int gx = px + 20;
    int gy = f.y + f.h + 18;
    for (int row = 0; row < 4; ++row)
        for (int c = 0; c < kKeys; ++c)
        {
            Rect k{gx + c * (kCellW + kGap), gy + row * (kCellH + kGap), kCellW, kCellH};
            bool selected = sel_row_ == row && sel_col_ == c;
            if (t.chrome == CH_WINAMP || t.chrome == CH_ZUNE)
                d.fill(k, selected ? p.accent : p.button);
            else
                d.gloss(k, 8, selected ? p.accent : p.button);
            if (selected)
                d.round_frame(Rect{k.x - 3, k.y - 3, k.w + 6, k.h + 6}, 10, p.accent);
            d.text_center(k, key_label(row, c), selected ? rgb(255, 255, 255) : p.button_text, F_BIG);
        }
    int fy = gy + 4 * (kCellH + kGap);
    int fx = gx;
    for (int c = 0; c < FN_COUNT; ++c)
    {
        Rect k{fx, fy, kFnWidth[c], kCellH};
        bool selected = sel_row_ == 4 && sel_col_ == c;
        bool primary = c == FN_OK;
        std::uint32_t base = primary ? p.accent : darken(p.button, 20);
        if (selected)
            base = primary ? lighten(p.accent, 60) : p.accent;
        if (t.chrome == CH_WINAMP || t.chrome == CH_ZUNE)
            d.fill(k, base);
        else
            d.gloss(k, 8, base);
        if (selected)
            d.round_frame(Rect{k.x - 3, k.y - 3, k.w + 6, k.h + 6}, 10, p.accent);
        bool active = (c == FN_SHIFT && page_ == 1) || (c == FN_SYM && page_ == 2) || (c == FN_ACCENT && page_ == 3);
        d.text_center(k, kFnLabel[c], (primary || selected || active) ? rgb(255, 255, 255) : p.button_text, F_BOLD);
        fx += kFnWidth[c] + kGap;
    }
    d.text(px + 20, py + kPanelH - 34,
           "Cross type   Square delete   Triangle space   L1 shift   R1 symbols   L3 show password   "
           "Options done   Circle cancel",
           p.text_dim, F_SMALL);
}

} // namespace rps
