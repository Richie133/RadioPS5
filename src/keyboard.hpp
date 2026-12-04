/*
 * RadioPS5 - custom controller-driven on-screen keyboard, skinned by the
 * active theme (no system IME needed).
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "gfx.hpp"
#include "platform.hpp"

namespace rps
{

struct Palette;
struct Theme;

class Keyboard
{
  public:
    void open(const char *title, const char *initial, int max_len, bool password) noexcept;
    void cancel() noexcept
    {
        open_ = false;
        done_ = true;
        confirmed_ = false;
    }
    bool is_open() const noexcept
    {
        return open_;
    }
    // True for exactly one frame after confirm/cancel.
    bool consume_done(bool &confirmed) noexcept
    {
        if (!done_)
            return false;
        done_ = false;
        confirmed = confirmed_;
        return true;
    }
    const char *text() const noexcept
    {
        return buffer_;
    }

    void handle(const PadState &pad) noexcept;
    void draw(Draw &d, const Palette &p, const Theme &t) noexcept;

  private:
    void insert(const char *s) noexcept;
    void backspace() noexcept;
    void press_selected() noexcept;
    const char *key_label(int row, int col) const noexcept;
    int row_len(int row) const noexcept;

    bool open_ = false;
    bool done_ = false;
    bool confirmed_ = false;
    bool password_ = false;
    bool show_password_ = false;
    int max_len_ = 255;
    int page_ = 0; // 0 lower, 1 upper, 2 symbols, 3 accents
    int sel_row_ = 1;
    int sel_col_ = 0;
    char title_[64] = {};
    char buffer_[256] = {};
    int len_ = 0;
    std::uint64_t blink_ = 0;
};

} // namespace rps
