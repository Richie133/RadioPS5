/*
 * RadioPS5 - CPU 2D drawing: gradients, rounded "glass" chrome, anti-aliased
 * text, lines and circles on the linear back buffer.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>

#include "platform.hpp"

namespace rps
{

// Pixel layout is RGBA8 in memory (0xAABBGGRR as a little-endian uint32).
inline constexpr std::uint32_t rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept
{
    return 0xff000000u | (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(g) << 8) |
           static_cast<std::uint32_t>(r);
}
inline constexpr std::uint32_t hex(std::uint32_t rrggbb) noexcept
{
    return rgb(static_cast<std::uint8_t>(rrggbb >> 16), static_cast<std::uint8_t>(rrggbb >> 8),
               static_cast<std::uint8_t>(rrggbb));
}
inline constexpr int cr(std::uint32_t c) noexcept
{
    return static_cast<int>(c & 0xff);
}
inline constexpr int cg(std::uint32_t c) noexcept
{
    return static_cast<int>((c >> 8) & 0xff);
}
inline constexpr int cb(std::uint32_t c) noexcept
{
    return static_cast<int>((c >> 16) & 0xff);
}
// t in 0..256
inline std::uint32_t mix(std::uint32_t a, std::uint32_t b, int t) noexcept
{
    if (t <= 0)
        return a;
    if (t >= 256)
        return b;
    int it = 256 - t;
    return rgb(static_cast<std::uint8_t>((cr(a) * it + cr(b) * t) >> 8),
               static_cast<std::uint8_t>((cg(a) * it + cg(b) * t) >> 8),
               static_cast<std::uint8_t>((cb(a) * it + cb(b) * t) >> 8));
}
inline std::uint32_t lighten(std::uint32_t c, int t) noexcept
{
    return mix(c, rgb(255, 255, 255), t);
}
inline std::uint32_t darken(std::uint32_t c, int t) noexcept
{
    return mix(c, rgb(0, 0, 0), t);
}

enum FontId : int
{
    F_SMALL = 0,
    F_BODY,
    F_BOLD,
    F_TITLE,
    F_BIG,
    F_HUGE,
    F_COUNT
};

struct Rect
{
    int x, y, w, h;
    bool contains(int px, int py) const noexcept
    {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    Rect inset(int d) const noexcept
    {
        return Rect{x + d, y + d, w - 2 * d, h - 2 * d};
    }
};

class Draw
{
  public:
    Draw() noexcept : pixels_(back_buffer()), clip_{0, 0, kScreenW, kScreenH}
    {
    }

    void set_clip(const Rect &r) noexcept;
    void reset_clip() noexcept
    {
        clip_ = Rect{0, 0, kScreenW, kScreenH};
    }
    Rect clip() const noexcept
    {
        return clip_;
    }

    void clear(std::uint32_t color) noexcept;
    void fill(const Rect &r, std::uint32_t color) noexcept;
    void fill(int x, int y, int w, int h, std::uint32_t color) noexcept
    {
        fill(Rect{x, y, w, h}, color);
    }
    void fill_alpha(const Rect &r, std::uint32_t color, int alpha) noexcept; // alpha 0..255
    void frame(const Rect &r, std::uint32_t color) noexcept;
    void hline(int x, int y, int w, std::uint32_t color) noexcept;
    void vline(int x, int y, int h, std::uint32_t color) noexcept;
    void vgrad(const Rect &r, std::uint32_t top, std::uint32_t bottom) noexcept;
    void hgrad(const Rect &r, std::uint32_t left, std::uint32_t right) noexcept;

    // Rounded shapes with anti-aliased corners.
    void round_fill(const Rect &r, int radius, std::uint32_t color, int alpha = 255) noexcept;
    void round_vgrad(const Rect &r, int radius, std::uint32_t top, std::uint32_t bottom,
                     int alpha = 255) noexcept;
    void round_frame(const Rect &r, int radius, std::uint32_t color, int alpha = 255) noexcept;
    // 2009 glossy pill/button: light upper half, saturated lower half.
    void gloss(const Rect &r, int radius, std::uint32_t base, int alpha = 255) noexcept;
    void shadow(const Rect &r, int radius, int spread, int strength) noexcept;

    void disc(int cx, int cy, int radius, std::uint32_t color, int alpha = 255) noexcept;
    void ring(int cx, int cy, int radius, int thickness, std::uint32_t color, int alpha = 255) noexcept;
    void line(float x0, float y0, float x1, float y1, float width, std::uint32_t color,
              int alpha = 255) noexcept;

    void blend(int x, int y, std::uint32_t color, int alpha) noexcept
    {
        if (x < clip_.x || y < clip_.y || x >= clip_.x + clip_.w || y >= clip_.y + clip_.h)
            return;
        std::uint32_t &p = pixels_[static_cast<std::size_t>(y) * kScreenW + x];
        p = mix(p, color, alpha + (alpha >> 7));
    }
    void put(int x, int y, std::uint32_t color) noexcept
    {
        if (x < clip_.x || y < clip_.y || x >= clip_.x + clip_.w || y >= clip_.y + clip_.h)
            return;
        pixels_[static_cast<std::size_t>(y) * kScreenW + x] = color;
    }
    std::uint32_t get(int x, int y) const noexcept
    {
        if (x < 0 || y < 0 || x >= kScreenW || y >= kScreenH)
            return 0;
        return pixels_[static_cast<std::size_t>(y) * kScreenW + x];
    }

    // UTF-8 text. y is the top of the line box. Returns the x after the text.
    int text(int x, int y, const char *s, std::uint32_t color, FontId font = F_BODY,
             int alpha = 255) noexcept;
    // Draws text, truncated with "..." to fit max_w.
    int text_fit(int x, int y, const char *s, int max_w, std::uint32_t color,
                 FontId font = F_BODY) noexcept;
    int text_center(const Rect &r, const char *s, std::uint32_t color, FontId font = F_BODY) noexcept;
    int text_shadow(int x, int y, const char *s, std::uint32_t color, std::uint32_t shadow,
                    FontId font = F_BODY) noexcept;
    static int text_width(const char *s, FontId font = F_BODY) noexcept;
    static int line_height(FontId font) noexcept;

  private:
    std::uint32_t *pixels_;
    Rect clip_;
};

// Decodes one UTF-8 code point and advances s. Returns 0 at end.
unsigned utf8_next(const char *&s) noexcept;

} // namespace rps
