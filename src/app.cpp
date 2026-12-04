/*
 * RadioPS5 - application entry point.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * RadioPS5 is an unofficial, AI-assisted internet radio + music app for PS5
 * homebrew: radio-browser.info stations, an FM-style tuner, VLC-derived
 * visualizations, and Soulseek search, chat rooms and downloads.
 */
#include "audio.hpp"
#include "bgplayer.hpp"
#include "platform.hpp"
#include "radiobrowser.hpp"
#include "slsk.hpp"
#include "ui.hpp"

namespace rps
{
[[noreturn]] void run_app() noexcept
{
    if (!platform_init())
    {
        for (;;)
            sleep_ms(1000);
    }
    notify("RadioPS5 (beta) - an AI-assisted homebrew port. Support radio-browser.info, VLC and Soulseek!");

    static Player player;
    static BgPlayer bg;
    static RadioBrowser browser;
    static SlskClient slsk;
    player.start();
    browser.start();
    bg.start();
    static App app(player, bg, browser, slsk);
    app.init();

    PadState pad;
    const std::uint64_t frame_target = 1000 / 30; // ~30 fps; audio runs on its own thread
    for (;;)
    {
        std::uint64_t start = now_ms();
        pad_poll(pad);
        slsk.poll();
        app.frame(pad);
        platform_present();
        std::uint64_t elapsed = now_ms() - start;
        if (elapsed < frame_target)
            sleep_ms(static_cast<std::uint32_t>(frame_target - elapsed));
    }
}
} // namespace rps

int main()
{
    rps::run_app();
    return 0;
}
