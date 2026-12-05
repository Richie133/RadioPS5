/*
 * RadioPS5 - platform layer: VideoOut framebuffer, pad input, audio out,
 * threads, local time and small file helpers.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace rps
{

inline constexpr int kScreenW = 1920;
inline constexpr int kScreenH = 1080;

// ORBIS pad button masks.
enum PadButton : std::uint32_t
{
    kPadL3 = 0x00000002,
    kPadR3 = 0x00000004,
    kPadOptions = 0x00000008,
    kPadUp = 0x00000010,
    kPadRight = 0x00000020,
    kPadDown = 0x00000040,
    kPadLeft = 0x00000080,
    kPadL2 = 0x00000100,
    kPadR2 = 0x00000200,
    kPadL1 = 0x00000400,
    kPadR1 = 0x00000800,
    kPadTriangle = 0x00001000,
    kPadCircle = 0x00002000,
    kPadCross = 0x00004000,
    kPadSquare = 0x00008000,
    kPadTouchpad = 0x00100000,
};

struct PadState
{
    std::uint32_t buttons = 0; // currently held
    std::uint32_t pressed = 0; // edge: newly pressed (plus auto-repeat for d-pad)
    std::uint32_t released = 0;
    int lx = 0, ly = 0; // -128..127
    int rx = 0, ry = 0;
};

bool platform_init() noexcept;
std::uint32_t *back_buffer() noexcept;
void platform_present() noexcept;
void pad_poll(PadState &state) noexcept;

std::uint64_t now_ms() noexcept;
void sleep_ms(std::uint32_t ms) noexcept;
void notify(std::string_view message) noexcept;

// Local wall-clock time from the console clock + time zone.
struct LocalTime
{
    int year, month, day; // month 1..12
    int hour, minute, second;
    int weekday; // 0 = Sunday
};
LocalTime local_time() noexcept;

// ---- audio ----
inline constexpr int kAudioRate = 48000;
inline constexpr int kAudioGrain = 256; // frames per sceAudioOutOutput call
// Opens the main stereo S16 output. Returns false when unavailable.
bool audio_open() noexcept;
// Blocks until the previous grain is consumed, then queues kAudioGrain
// interleaved stereo frames.
void audio_output(const std::int16_t *frames) noexcept;

// ---- system libraries ----
// Background-player payload only (dlopen of a system module). The app links
// its system modules directly, as native titles that run on consoles do.
void *sys_sym(const char *module, const char *symbol) noexcept;

// ---- diagnostics ----
// Appends a line to <data dir>/log.txt (start-up steps and failures), so a
// console that stops the app leaves something to report.
void log_line(const char *fmt, ...) noexcept __attribute__((format(printf, 1, 2)));

// ---- folders ----
// Calls fn(name, is_dir, user) for each entry of a folder (no "." / "..").
// Tries opendir first and falls back to open(O_DIRECTORY) + getdents, which
// works where the console's opendir doesn't (FNF PS5 port 0.1.8).
using DirFn = void (*)(const char *name, bool is_dir, void *user);
bool list_dir(const char *path, DirFn fn, void *user) noexcept;

// ---- threads ----
using ThreadFn = void *(*)(void *);
bool thread_start(ThreadFn fn, void *arg, const char *name) noexcept;

class Mutex
{
  public:
    Mutex() noexcept;
    ~Mutex();
    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    void lock() noexcept;
    void unlock() noexcept;

  private:
    alignas(16) unsigned char storage_[64];
};

class Lock
{
  public:
    explicit Lock(Mutex &m) noexcept : m_(m)
    {
        m_.lock();
    }
    ~Lock()
    {
        m_.unlock();
    }

  private:
    Mutex &m_;
};

// ---- files ----
// App data directory (settings, favourites, downloads). Created on demand.
const char *data_dir() noexcept;
const char *download_dir() noexcept;
bool file_read_all(const char *path, char *&out, std::size_t &size) noexcept; // new[]
bool file_write_all(const char *path, const void *data, std::size_t size) noexcept;
void make_dir(const char *path) noexcept;

} // namespace rps
