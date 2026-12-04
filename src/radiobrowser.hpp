/*
 * RadioPS5 - radio-browser.info directory client (background thread).
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>

#include "core.hpp"
#include "platform.hpp"

namespace rps
{

struct Station
{
    char uuid[40];
    char name[128];
    char url[512]; // url_resolved preferred
    char homepage[160];
    char country[48];
    char cc[4];
    char tags[128];
    char codec[12];
    int bitrate;
    int votes;
    int clicks;
};

enum class Browse : int
{
    Top = 0,     // most clicked
    Voted,       // most voted
    Search,      // by name
    Genre,       // by tag
    Country,     // by country code
};

enum class FetchState : int
{
    Idle,
    Loading,
    Ready,
    Failed,
};

class RadioBrowser
{
  public:
    RadioBrowser() noexcept;
    void start() noexcept; // spawns the worker thread

    // Queues a new listing request (replaces any pending one).
    void request(Browse kind, const char *arg, bool mp3_only) noexcept;
    // Records a play click on radio-browser (counts toward popularity).
    void count_click(const char *uuid) noexcept;

    // UI side: copy out the latest list when the generation changes.
    int generation() const noexcept
    {
        return gen_;
    }
    FetchState state() const noexcept
    {
        return state_;
    }
    const char *status() const noexcept
    {
        return status_;
    }
    // Copies the current results into out (out is cleared). Thread safe.
    void snapshot(Vec<Station> &out) noexcept;

#ifdef RPS_DEBUG
    void debug_add(const char *name, const char *country, const char *tags, int bitrate) noexcept;
#endif

  private:
    static void *thread_main(void *self) noexcept;
    void run() noexcept;
    bool fetch(const char *path, Vec<Station> &out) noexcept;

    Mutex mutex_;
    Vec<Station> results_;
    volatile int gen_ = 0;
    volatile FetchState state_ = FetchState::Idle;
    char status_[160] = {};

    // pending request
    volatile int pending_ = 0;
    Browse req_kind_ = Browse::Top;
    char req_arg_[128] = {};
    bool req_mp3_ = true;
    char click_uuid_[40] = {};
    volatile int click_pending_ = 0;
    volatile int abort_ = 0;
    int server_ = 0;
};

} // namespace rps
