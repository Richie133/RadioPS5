// RadioPS5 - host test: BgPlayer launches the daemon via a fake payload
// loader on :9021 and controls it over :9037. Not shipped.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstring>
#include <ctime>

#include <pthread.h>
#include <unistd.h>

#include "bgplayer.hpp"
#include "platform.hpp"

namespace rps
{
std::uint64_t now_ms() noexcept
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000 + static_cast<std::uint64_t>(ts.tv_nsec) / 1000000;
}
void sleep_ms(std::uint32_t ms) noexcept
{
    usleep(ms * 1000);
}
bool thread_start(ThreadFn fn, void *arg, const char *) noexcept
{
    pthread_t t;
    return pthread_create(&t, nullptr, fn, arg) == 0;
}
Mutex::Mutex() noexcept
{
    pthread_mutex_init(reinterpret_cast<pthread_mutex_t *>(storage_), nullptr);
}
Mutex::~Mutex()
{
}
void Mutex::lock() noexcept
{
    pthread_mutex_lock(reinterpret_cast<pthread_mutex_t *>(storage_));
}
void Mutex::unlock() noexcept
{
    pthread_mutex_unlock(reinterpret_cast<pthread_mutex_t *>(storage_));
}
void *sys_sym(const char *, const char *) noexcept
{
    return nullptr;
}

void log_line(const char *, ...) noexcept
{
}
bool list_dir(const char *, DirFn, void *) noexcept
{
    return false;
}
} // namespace rps

using namespace rps;
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { std::printf("FAIL: %s\n", m); ++fails; } else std::printf("ok:   %s\n", m); } while (0)

static bool wait_for(BgPlayer &bg, PlayState want, int ms)
{
    std::uint64_t end = now_ms() + ms;
    while (now_ms() < end)
    {
        BgStatus s;
        bg.status(s);
        if (s.reachable && s.state == want)
            return true;
        usleep(100000);
    }
    return false;
}

int main()
{
    BgPlayer bg;
    bg.start();
    usleep(300000);
    CHECK(!bg.reachable(), "daemon not running at start");
    bg.set_notify(false);
    bg.play_url("http://127.0.0.1:8099/stream", "Test Station");
    CHECK(wait_for(bg, PlayState::Playing, 15000), "launched via loader and playing");
    BgStatus s;
    bg.status(s);
    std::printf("      station=[%s] title=[%s] notify=%d ip=%s\n", s.station, s.title, s.notify, s.ip);
    CHECK(!std::strcmp(s.station, "Test Station") && s.title[0], "status carries station + ICY title");
    CHECK(!s.notify, "notify setting forwarded");
    bg.set_volume(42);
    usleep(1500000);
    bg.status(s);
    CHECK(s.volume == 42, "volume forwarded");
    CHECK(bg.active(), "active() while playing");
    bg.toggle_pause();
    CHECK(wait_for(bg, PlayState::Paused, 4000), "pause");
    bg.stop();
    CHECK(wait_for(bg, PlayState::Stopped, 4000), "stop");
    CHECK(!bg.active(), "inactive after stop");
    bg.play_file("/tmp/rpsd/Downloads/song.flac", "Song");
    CHECK(wait_for(bg, PlayState::Playing, 4000), "local file in background");
    bg.quit();
    usleep(2500000);
    CHECK(!bg.reachable(), "quit shuts the daemon down");
    std::printf("%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
