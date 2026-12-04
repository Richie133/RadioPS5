/*
 * RadioPS5 - client for the background player payload (radiops5d), which
 * keeps music playing while you play games. The app launches it through the
 * payload loader (elfldr, 127.0.0.1:9021) and talks to it over HTTP on
 * 127.0.0.1:9037 from a worker thread.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "audio.hpp"
#include "platform.hpp"

namespace rps
{

struct BgStatus
{
    bool reachable = false;
    bool audio = true;
    PlayState state = PlayState::Stopped;
    int volume = 70;
    int kbps = 0;
    bool notify = true;
    bool file = false;
    char ip[32] = {};
    char station[160] = {};
    char title[256] = {};
    char error[160] = {};
    char url[600] = {};
};

class BgPlayer
{
  public:
    void start() noexcept; // spawns the worker thread (also detects a running daemon)

    void play_url(const char *url, const char *name) noexcept;
    void play_file(const char *path, const char *name) noexcept;
    void stop() noexcept;
    void toggle_pause() noexcept;
    void next() noexcept;
    void prev() noexcept;
    void set_volume(int v) noexcept;
    void set_notify(bool on) noexcept;
    void quit() noexcept;

    void status(BgStatus &out) noexcept;
    // True when the daemon is reachable and playing / tuning / paused.
    bool active() noexcept;
    bool reachable() const noexcept
    {
        return reachable_ != 0;
    }
    bool launching() const noexcept
    {
        return launching_ != 0;
    }
    void message(char *out, int cap) noexcept;
#ifdef RPS_DEBUG
    void debug_set_status(const BgStatus &s) noexcept
    {
        Lock l(mutex_);
        status_ = s;
        reachable_ = s.reachable ? 1 : 0;
    }
#endif

  private:
    static void *thread_main(void *self) noexcept;
    void run() noexcept;
    void push(const char *path) noexcept;
    bool request(const char *path, char *body, int cap) noexcept;
    bool ensure_running() noexcept;
    void set_message(const char *m) noexcept;
    void poll_status() noexcept;

    Mutex mutex_;
    char queue_[16][900];
    int q_head_ = 0;
    int q_count_ = 0;
    BgStatus status_{};
    char message_[200] = {};
    volatile int reachable_ = 0;
    volatile int launching_ = 0;
};

} // namespace rps
