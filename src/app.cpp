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
        log_line("platform_init failed - stopping");
        notify("RadioPS5 couldn't start its display. Details: /data/RadioPS5/log.txt");
        for (;;)
            sleep_ms(1000);
    }
    log_line("display ready");
    notify("RadioPS5 (beta) - an AI-assisted homebrew port. Support radio-browser.info, VLC and Soulseek!");

    // Heap objects, not function-local statics: those would import the
    // system's __cxa_guard_* (tools/check_imports.py refuses that mix).
    log_line("starting players and network threads");
    Player &player = *new Player();
    BgPlayer &bg = *new BgPlayer();
    RadioBrowser &browser = *new RadioBrowser();
    SlskClient &slsk = *new SlskClient();
    player.start();
    browser.start();
    bg.start();
    App &app = *new App(player, bg, browser, slsk);
    app.init();
    log_line("first frame");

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
