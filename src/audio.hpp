/*
 * RadioPS5 - audio engine: network stream / local file decoding (MP3 via
 * minimp3, FLAC via dr_flac), 48 kHz resampling, ring buffer, AudioOut
 * thread (keeps playing in the background while you browse), FM static.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>

#include "platform.hpp"

namespace rps
{

enum class PlayState : int
{
    Stopped = 0,
    Connecting,
    Buffering,
    Playing,
    Paused,
    Error,
};

inline constexpr int kVisFrames = 1024;

class Player
{
  public:
    Player() noexcept;
    void start() noexcept; // spawns decoder + audio threads

    void play_stream(const char *url, const char *station) noexcept;
    void play_file(const char *path, const char *title) noexcept;
    void stop() noexcept;
    void toggle_pause() noexcept;

    void set_volume(int percent) noexcept; // 0..100
    int volume() const noexcept
    {
        return volume_;
    }
    void set_muted(bool m) noexcept
    {
        muted_ = m ? 1 : 0;
    }
    bool muted() const noexcept
    {
        return muted_ != 0;
    }
    // FM tuner: 0 = clean signal, 256 = pure static. enabled toggles the hiss
    // even when nothing is playing (dial between stations).
    void set_fm(bool enabled, int noise) noexcept
    {
        fm_enabled_ = enabled ? 1 : 0;
        fm_noise_ = noise;
    }

    PlayState state() const noexcept
    {
        return static_cast<PlayState>(state_);
    }
    // Copies strings under the lock.
    void info(char *station, int scap, char *title, int tcap, char *err, int ecap) noexcept;
    int bitrate_kbps() const noexcept
    {
        return bitrate_;
    }
    int source_rate() const noexcept
    {
        return src_rate_;
    }
    int buffer_percent() const noexcept;
    bool is_file() const noexcept
    {
        return is_file_ != 0;
    }
    std::uint64_t played_ms() const noexcept
    {
        return played_frames_ * 1000ull / kAudioRate;
    }
    std::uint64_t duration_ms() const noexcept
    {
        return duration_ms_;
    }
    int generation() const noexcept
    {
        return gen_;
    }
    bool audio_ok() const noexcept
    {
        return audio_ok_ != 0;
    }

    // Latest kVisFrames output frames (interleaved stereo), for visualizers.
    void vis_snapshot(std::int16_t *out) const noexcept;
    // Peak levels 0..32767 of the last grain.
    int peak_left() const noexcept
    {
        return peak_l_;
    }
    int peak_right() const noexcept
    {
        return peak_r_;
    }

#ifdef RPS_DEBUG
    void debug_set(PlayState st, const char *station, const char *title, int kbps) noexcept
    {
        state_ = static_cast<int>(st);
        Lock l(mutex_);
        copy_str_dbg(station_, sizeof(station_), station);
        copy_str_dbg(title_, sizeof(title_), title);
        bitrate_ = kbps;
        src_rate_ = 44100;
        ring_w_ = kAudioRate * 2;
    }
    static void copy_str_dbg(char *d, int cap, const char *s) noexcept
    {
        int i = 0;
        for (; s && s[i] && i < cap - 1; ++i)
            d[i] = s[i];
        d[i] = 0;
    }
#endif

  private:
    static void *decode_main(void *self) noexcept;
    static void *audio_main(void *self) noexcept;
    void decode_loop() noexcept;
    void audio_loop() noexcept;

    void run_stream(int gen) noexcept;
    void run_file(int gen) noexcept;
    bool push_pcm(const std::int16_t *pcm, int frames, int channels, int rate, int gen) noexcept;
    void set_error(const char *text) noexcept;
    void set_title(const char *text) noexcept;
    void parse_icy(const char *meta, int len) noexcept;

    std::size_t ring_fill() const noexcept;

    Mutex mutex_;
    char url_[1600] = {};
    char station_[160] = {};
    char title_[256] = {};
    char error_[160] = {};

    volatile int gen_ = 0;
    volatile int cmd_gen_ = 0; // gen of the command the decoder should run
    volatile int state_ = 0;
    volatile int is_file_ = 0;
    volatile int paused_ = 0;
    volatile int abort_ = 0;
    volatile int volume_ = 70;
    volatile int muted_ = 0;
    volatile int fm_enabled_ = 0;
    volatile int fm_noise_ = 0;
    volatile int bitrate_ = 0;
    volatile int src_rate_ = 0;
    volatile int audio_ok_ = 0;
    volatile int flush_req_ = 0;
    volatile int flush_ack_ = 0; // audio thread has applied flush_req_
    volatile int prebuffer_ = 0;
    volatile std::uint64_t played_frames_ = 0;
    volatile std::uint64_t duration_ms_ = 0;

    // SPSC ring (frames of interleaved stereo int16).
    std::int16_t *ring_ = nullptr;
    std::size_t ring_cap_ = 0; // frames
    volatile std::size_t ring_w_ = 0;
    volatile std::size_t ring_r_ = 0;

    // resampler state (decoder thread)
    double rs_pos_ = 0.0;
    std::int16_t rs_last_[2] = {0, 0};
    int rs_rate_ = 0;

    // visualizer copy (audio thread writes)
    std::int16_t vis_[kVisFrames * 2] = {};
    volatile int peak_l_ = 0;
    volatile int peak_r_ = 0;
};

} // namespace rps
