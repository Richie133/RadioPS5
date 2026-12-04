/*
 * RadioPS5 - CPU 2D drawing implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "gfx.hpp"

#include <cstring>

#include "fonts_aa.h"
#include "mathx.hpp"

namespace rps
{
namespace
{
const AaFont *const kFonts[F_COUNT] = {&kFontSmall, &kFontBody, &kFontBold,
                                       &kFontTitle, &kFontBig,  &kFontHuge};

// Coverage of a rounded-rect corner pixel (0..256); r>0.
int corner_cov(int px, int py, const Rect &rc, int r) noexcept
{
    // Distance from the pixel centre to the nearest corner circle centre.
    float cx, cy;
    float fx = static_cast<float>(px) + 0.5f;
    float fy = static_cast<float>(py) + 0.5f;
    if (px < rc.x + r)
        cx = static_cast<float>(rc.x + r);
    else if (px >= rc.x + rc.w - r)
        cx = static_cast<float>(rc.x + rc.w - r);
    else
        return 256;
    if (py < rc.y + r)
        cy = static_cast<float>(rc.y + r);
    else if (py >= rc.y + rc.h - r)
        cy = static_cast<float>(rc.y + rc.h - r);
    else
        return 256;
    float dx = fx - cx, dy = fy - cy;
    float d = msqrt(dx * dx + dy * dy);
    float cov = static_cast<float>(r) - d + 0.5f;
    if (cov <= 0.f)
        return 0;
    if (cov >= 1.f)
        return 256;
    return static_cast<int>(cov * 256.f);
}
} // namespace

unsigned utf8_next(const char *&s) noexcept
{
    auto c = static_cast<unsigned char>(*s);
    if (!c)
        return 0;
    ++s;
    if (c < 0x80)
        return c;
    int extra = 0;
    unsigned cp = 0;
    if ((c & 0xe0) == 0xc0)
    {
        extra = 1;
        cp = c & 0x1f;
    }
    else if ((c & 0xf0) == 0xe0)
    {
        extra = 2;
        cp = c & 0x0f;
    }
    else if ((c & 0xf8) == 0xf0)
    {
        extra = 3;
        cp = c & 0x07;
    }
    else
        return 0xfffd; // stray continuation / Latin-1 byte
    for (int i = 0; i < extra; ++i)
    {
        auto n = static_cast<unsigned char>(*s);
        if ((n & 0xc0) != 0x80)
            return 0xfffd;
        cp = (cp << 6) | (n & 0x3f);
        ++s;
    }
    return cp;
}

void Draw::set_clip(const Rect &r) noexcept
{
    int x0 = r.x < 0 ? 0 : r.x;
    int y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.w > kScreenW ? kScreenW : r.x + r.w;
    int y1 = r.y + r.h > kScreenH ? kScreenH : r.y + r.h;
    clip_ = Rect{x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
}

void Draw::clear(std::uint32_t color) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t>(kScreenW) * kScreenH; ++i)
        pixels_[i] = color;
}

void Draw::fill(const Rect &r, std::uint32_t color) noexcept
{
    int x0 = r.x < clip_.x ? clip_.x : r.x;
    int y0 = r.y < clip_.y ? clip_.y : r.y;
    int x1 = r.x + r.w;
    int y1 = r.y + r.h;
    if (x1 > clip_.x + clip_.w)
        x1 = clip_.x + clip_.w;
    if (y1 > clip_.y + clip_.h)
        y1 = clip_.y + clip_.h;
    for (int y = y0; y < y1; ++y)
    {
        std::uint32_t *row = pixels_ + static_cast<std::size_t>(y) * kScreenW;
        for (int x = x0; x < x1; ++x)
            row[x] = color;
    }
}

void Draw::fill_alpha(const Rect &r, std::uint32_t color, int alpha) noexcept
{
    if (alpha >= 255)
    {
        fill(r, color);
        return;
    }
    if (alpha <= 0)
        return;
    int x0 = r.x < clip_.x ? clip_.x : r.x;
    int y0 = r.y < clip_.y ? clip_.y : r.y;
    int x1 = r.x + r.w;
    int y1 = r.y + r.h;
    if (x1 > clip_.x + clip_.w)
        x1 = clip_.x + clip_.w;
    if (y1 > clip_.y + clip_.h)
        y1 = clip_.y + clip_.h;
    int t = alpha + (alpha >> 7);
    for (int y = y0; y < y1; ++y)
    {
        std::uint32_t *row = pixels_ + static_cast<std::size_t>(y) * kScreenW;
        for (int x = x0; x < x1; ++x)
            row[x] = mix(row[x], color, t);
    }
}

void Draw::hline(int x, int y, int w, std::uint32_t color) noexcept
{
    fill(Rect{x, y, w, 1}, color);
}

void Draw::vline(int x, int y, int h, std::uint32_t color) noexcept
{
    fill(Rect{x, y, 1, h}, color);
}

void Draw::frame(const Rect &r, std::uint32_t color) noexcept
{
    hline(r.x, r.y, r.w, color);
    hline(r.x, r.y + r.h - 1, r.w, color);
    vline(r.x, r.y, r.h, color);
    vline(r.x + r.w - 1, r.y, r.h, color);
}

void Draw::vgrad(const Rect &r, std::uint32_t top, std::uint32_t bottom) noexcept
{
    if (r.h <= 0)
        return;
    for (int i = 0; i < r.h; ++i)
        fill(Rect{r.x, r.y + i, r.w, 1}, mix(top, bottom, r.h > 1 ? i * 256 / (r.h - 1) : 0));
}

void Draw::hgrad(const Rect &r, std::uint32_t left, std::uint32_t right) noexcept
{
    if (r.w <= 0)
        return;
    for (int i = 0; i < r.w; ++i)
        fill(Rect{r.x + i, r.y, 1, r.h}, mix(left, right, r.w > 1 ? i * 256 / (r.w - 1) : 0));
}

void Draw::round_vgrad(const Rect &r, int radius, std::uint32_t top, std::uint32_t bottom,
                       int alpha) noexcept
{
    if (r.w <= 0 || r.h <= 0)
        return;
    if (radius * 2 > r.h)
        radius = r.h / 2;
    if (radius * 2 > r.w)
        radius = r.w / 2;
    int y0 = r.y < clip_.y ? clip_.y : r.y;
    int y1 = r.y + r.h > clip_.y + clip_.h ? clip_.y + clip_.h : r.y + r.h;
    int x0 = r.x < clip_.x ? clip_.x : r.x;
    int x1 = r.x + r.w > clip_.x + clip_.w ? clip_.x + clip_.w : r.x + r.w;
    int a = alpha + (alpha >> 7);
    for (int y = y0; y < y1; ++y)
    {
        std::uint32_t c = mix(top, bottom, r.h > 1 ? (y - r.y) * 256 / (r.h - 1) : 0);
        bool corner_row = radius > 0 && (y < r.y + radius || y >= r.y + r.h - radius);
        std::uint32_t *row = pixels_ + static_cast<std::size_t>(y) * kScreenW;
        for (int x = x0; x < x1; ++x)
        {
            int cov = 256;
            if (corner_row && (x < r.x + radius || x >= r.x + r.w - radius))
                cov = corner_cov(x, y, r, radius);
            if (!cov)
                continue;
            int t = (cov * a) >> 8;
            row[x] = t >= 256 ? c : mix(row[x], c, t);
        }
    }
}

void Draw::round_fill(const Rect &r, int radius, std::uint32_t color, int alpha) noexcept
{
    round_vgrad(r, radius, color, color, alpha);
}

void Draw::round_frame(const Rect &r, int radius, std::uint32_t color, int alpha) noexcept
{
    if (r.w <= 2 || r.h <= 2)
        return;
    if (radius * 2 > r.h)
        radius = r.h / 2;
    if (radius * 2 > r.w)
        radius = r.w / 2;
    Rect in{r.x + 1, r.y + 1, r.w - 2, r.h - 2};
    int ir = radius > 1 ? radius - 1 : 0;
    int a = alpha + (alpha >> 7);
    int y0 = r.y < clip_.y ? clip_.y : r.y;
    int y1 = r.y + r.h > clip_.y + clip_.h ? clip_.y + clip_.h : r.y + r.h;
    for (int y = y0; y < y1; ++y)
    {
        bool edge_row = (y == r.y || y == r.y + r.h - 1);
        bool corner_row = (y < r.y + radius || y >= r.y + r.h - radius);
        if (edge_row && !corner_row)
            continue;
        if (!corner_row)
        {
            blend(r.x, y, color, alpha);
            blend(r.x + r.w - 1, y, color, alpha);
            continue;
        }
        for (int x = r.x; x < r.x + r.w; ++x)
        {
            bool in_corner_col = (x < r.x + radius || x >= r.x + r.w - radius);
            int outer, inner;
            if (in_corner_col)
            {
                outer = corner_cov(x, y, r, radius);
                inner = in.contains(x, y) ? (ir > 0 ? corner_cov(x, y, in, ir) : 256) : 0;
            }
            else
            {
                outer = 256;
                inner = in.contains(x, y) ? 256 : 0;
            }
            int cov = outer - inner;
            if (cov <= 0)
                continue;
            int t = (cov * a) >> 8;
            if (x >= clip_.x && x < clip_.x + clip_.w)
            {
                std::uint32_t &p = pixels_[static_cast<std::size_t>(y) * kScreenW + x];
                p = mix(p, color, t);
            }
        }
    }
    // Straight top/bottom edges.
    for (int x = r.x + radius; x < r.x + r.w - radius; ++x)
    {
        blend(x, r.y, color, alpha);
        blend(x, r.y + r.h - 1, color, alpha);
    }
}

void Draw::gloss(const Rect &r, int radius, std::uint32_t base, int alpha) noexcept
{
    int half = r.h / 2;
    int luma = (cr(base) * 3 + cg(base) * 6 + cb(base)) / 10;
    // Dark bases (night palettes, dark themes) get a subtler sheen so light
    // text on them stays readable.
    int hi_top = luma < 150 ? 70 : 200;
    int hi_bot = luma < 150 ? 25 : 90;
    int hi_a = luma < 150 ? alpha / 2 : alpha * 3 / 4;
    round_vgrad(r, radius, lighten(base, luma < 150 ? 25 : 60), darken(base, 30), alpha);
    // Glassy highlight over the top half.
    Rect top{r.x + 1, r.y + 1, r.w - 2, half};
    round_vgrad(top, radius > 1 ? radius - 1 : 0, lighten(base, hi_top), lighten(base, hi_bot), hi_a);
    // Lower glow.
    Rect low{r.x + 2, r.y + r.h - r.h / 3, r.w - 4, r.h / 3 - 1};
    round_vgrad(low, radius / 2, base, lighten(base, 70), alpha / 3);
    round_frame(r, radius, darken(base, 110), alpha);
}

void Draw::shadow(const Rect &r, int radius, int spread, int strength) noexcept
{
    for (int i = spread; i > 0; --i)
    {
        int a = strength * (spread - i + 1) / (spread * spread / 2 + 1);
        if (a <= 0)
            continue;
        Rect s{r.x - i + spread / 3, r.y - i + spread / 2, r.w + 2 * i, r.h + 2 * i};
        round_frame(s, radius + i, rgb(0, 0, 0), a);
    }
}

void Draw::disc(int cx, int cy, int radius, std::uint32_t color, int alpha) noexcept
{
    if (radius <= 0)
        return;
    int a = alpha + (alpha >> 7);
    float rf = static_cast<float>(radius);
    for (int y = cy - radius - 1; y <= cy + radius + 1; ++y)
        for (int x = cx - radius - 1; x <= cx + radius + 1; ++x)
        {
            float dx = static_cast<float>(x - cx) + 0.5f, dy = static_cast<float>(y - cy) + 0.5f;
            float d = msqrt(dx * dx + dy * dy);
            float cov = rf - d + 0.5f;
            if (cov <= 0.f)
                continue;
            int c = cov >= 1.f ? 256 : static_cast<int>(cov * 256.f);
            int t = (c * a) >> 8;
            if (x >= clip_.x && y >= clip_.y && x < clip_.x + clip_.w && y < clip_.y + clip_.h)
            {
                std::uint32_t &p = pixels_[static_cast<std::size_t>(y) * kScreenW + x];
                p = mix(p, color, t);
            }
        }
}

void Draw::ring(int cx, int cy, int radius, int thickness, std::uint32_t color, int alpha) noexcept
{
    int a = alpha + (alpha >> 7);
    float ro = static_cast<float>(radius);
    float ri = static_cast<float>(radius - thickness);
    for (int y = cy - radius - 1; y <= cy + radius + 1; ++y)
        for (int x = cx - radius - 1; x <= cx + radius + 1; ++x)
        {
            float dx = static_cast<float>(x - cx) + 0.5f, dy = static_cast<float>(y - cy) + 0.5f;
            float d = msqrt(dx * dx + dy * dy);
            float co = ro - d + 0.5f;
            float ci = d - ri + 0.5f;
            float cov = co < ci ? co : ci;
            if (cov <= 0.f)
                continue;
            int c = cov >= 1.f ? 256 : static_cast<int>(cov * 256.f);
            int t = (c * a) >> 8;
            if (x >= clip_.x && y >= clip_.y && x < clip_.x + clip_.w && y < clip_.y + clip_.h)
            {
                std::uint32_t &p = pixels_[static_cast<std::size_t>(y) * kScreenW + x];
                p = mix(p, color, t);
            }
        }
}

void Draw::line(float x0, float y0, float x1, float y1, float width, std::uint32_t color,
                int alpha) noexcept
{
    float hw = width * 0.5f;
    int minx = static_cast<int>((x0 < x1 ? x0 : x1) - hw - 1);
    int maxx = static_cast<int>((x0 > x1 ? x0 : x1) + hw + 1);
    int miny = static_cast<int>((y0 < y1 ? y0 : y1) - hw - 1);
    int maxy = static_cast<int>((y0 > y1 ? y0 : y1) + hw + 1);
    if (minx < clip_.x)
        minx = clip_.x;
    if (miny < clip_.y)
        miny = clip_.y;
    if (maxx >= clip_.x + clip_.w)
        maxx = clip_.x + clip_.w - 1;
    if (maxy >= clip_.y + clip_.h)
        maxy = clip_.y + clip_.h - 1;
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    int a = alpha + (alpha >> 7);
    for (int y = miny; y <= maxy; ++y)
        for (int x = minx; x <= maxx; ++x)
        {
            float px = static_cast<float>(x) + 0.5f - x0, py = static_cast<float>(y) + 0.5f - y0;
            float t = len2 > 0.f ? (px * vx + py * vy) / len2 : 0.f;
            if (t < 0.f)
                t = 0.f;
            if (t > 1.f)
                t = 1.f;
            float dx = px - vx * t, dy = py - vy * t;
            float d = msqrt(dx * dx + dy * dy);
            float cov = hw - d + 0.5f;
            if (cov <= 0.f)
                continue;
            int c = cov >= 1.f ? 256 : static_cast<int>(cov * 256.f);
            std::uint32_t &p = pixels_[static_cast<std::size_t>(y) * kScreenW + x];
            p = mix(p, color, (c * a) >> 8);
        }
}

int Draw::text(int x, int y, const char *s, std::uint32_t color, FontId font, int alpha) noexcept
{
    if (!s)
        return x;
    const AaFont &f = *kFonts[font];
    int a = alpha + (alpha >> 7);
    int cx = x;
    while (unsigned cp = utf8_next(s))
    {
        int gi = aa_glyph_index(cp);
        if (gi < 0)
            gi = aa_glyph_index('?');
        const AaGlyph &g = f.glyphs[gi];
        const std::uint8_t *bits = f.bits + g.off;
        int gx = cx + g.x;
        int gy = y + g.y;
        for (int ry = 0; ry < g.h; ++ry)
        {
            int py = gy + ry;
            if (py < clip_.y || py >= clip_.y + clip_.h)
                continue;
            std::uint32_t *row = pixels_ + static_cast<std::size_t>(py) * kScreenW;
            for (int rx = 0; rx < g.w; ++rx)
            {
                int cov = bits[ry * g.w + rx];
                if (!cov)
                    continue;
                int px = gx + rx;
                if (px < clip_.x || px >= clip_.x + clip_.w)
                    continue;
                int t = ((cov + (cov >> 7)) * a) >> 8;
                row[px] = mix(row[px], color, t);
            }
        }
        cx += g.adv;
    }
    return cx;
}

int Draw::text_width(const char *s, FontId font) noexcept
{
    if (!s)
        return 0;
    const AaFont &f = *kFonts[font];
    int w = 0;
    while (unsigned cp = utf8_next(s))
    {
        int gi = aa_glyph_index(cp);
        if (gi < 0)
            gi = aa_glyph_index('?');
        w += f.glyphs[gi].adv;
    }
    return w;
}

int Draw::line_height(FontId font) noexcept
{
    return kFonts[font]->line_h;
}

int Draw::text_fit(int x, int y, const char *s, int max_w, std::uint32_t color, FontId font) noexcept
{
    if (!s)
        return x;
    if (text_width(s, font) <= max_w)
        return text(x, y, s, color, font);
    const AaFont &f = *kFonts[font];
    int dots = f.glyphs[aa_glyph_index('.')].adv * 3;
    char buf[512];
    int n = 0, w = 0;
    const char *p = s;
    while (n < 500)
    {
        const char *start = p;
        unsigned cp = utf8_next(p);
        if (!cp)
            break;
        int gi = aa_glyph_index(cp);
        if (gi < 0)
            gi = aa_glyph_index('?');
        if (w + f.glyphs[gi].adv + dots > max_w)
            break;
        w += f.glyphs[gi].adv;
        int len = static_cast<int>(p - start);
        std::memcpy(buf + n, start, static_cast<std::size_t>(len));
        n += len;
    }
    buf[n++] = '.';
    buf[n++] = '.';
    buf[n++] = '.';
    buf[n] = '\0';
    return text(x, y, buf, color, font);
}

int Draw::text_center(const Rect &r, const char *s, std::uint32_t color, FontId font) noexcept
{
    int w = text_width(s, font);
    int h = line_height(font);
    return text(r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, s, color, font);
}

int Draw::text_shadow(int x, int y, const char *s, std::uint32_t color, std::uint32_t shadow,
                      FontId font) noexcept
{
    text(x + 1, y + 1, s, shadow, font, 160);
    return text(x, y, s, color, font);
}

} // namespace rps
