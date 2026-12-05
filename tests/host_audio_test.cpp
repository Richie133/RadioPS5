// RadioPS5 - host integration test for the streaming pipeline (not shipped).
// Runs HttpStream/ICY/minimp3/resampler/ring/audio thread against a local
// test server and checks JSON parsing + FLAC playback.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstring>
#include <ctime>

#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include "audio.hpp"
#include "http.hpp"
#include "json.hpp"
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
static long long g_frames = 0, g_nonzero = 0;
bool audio_open() noexcept
{
    return true;
}
void audio_output(const std::int16_t *f) noexcept
{
    for (int i = 0; i < kAudioGrain * 2; ++i)
        if (f[i] > 200 || f[i] < -200)
            ++g_nonzero;
    g_frames += kAudioGrain;
    usleep(kAudioGrain * 1000000 / kAudioRate);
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
static int failures = 0;
#define CHECK(c, msg)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            std::printf("FAIL: %s\n", msg);                                                                            \
            ++failures;                                                                                                \
        }                                                                                                              \
        else                                                                                                           \
            std::printf("ok:   %s\n", msg);                                                                            \
    } while (0)

int main()
{
    // 1) chunked JSON through http_get + JsonReader.
    ByteBuf body;
    char err[128] = {};
    int no = 0;
    bool got = http_get("http://127.0.0.1:8099/json/stations/search?x=1", body, &no, 1 << 20, err, sizeof(err));
    CHECK(got, "http_get chunked JSON");
    JsonReader jr(reinterpret_cast<const char *>(body.data()));
    CHECK(jr.begin_array(), "json array");
    int objs = 0;
    char key[32], val[600], name[128] = {}, url[600] = {}, br[16] = {};
    while (jr.next_object())
    {
        ++objs;
        while (jr.next_field(key, sizeof(key), val, sizeof(val)))
            if (objs == 1)
            {
                if (!std::strcmp(key, "name"))
                    std::snprintf(name, sizeof(name), "%s", val);
                if (!std::strcmp(key, "url_resolved"))
                    std::snprintf(url, sizeof(url), "%s", val);
                if (!std::strcmp(key, "bitrate"))
                    std::snprintf(br, sizeof(br), "%s", val);
            }
    }
    std::printf("      name=[%s] url=[%s] br=[%s]\n", name, url, br);
    CHECK(objs == 2, "two stations parsed (nested geo skipped)");
    CHECK(!std::strcmp(name, "Caf\xc3\xa9 \xc3\x9cmlaut FM \xf0\x9f\x98\x80"), "unicode escapes + surrogate pair decoded");
    CHECK(!std::strcmp(br, "128"), "number field");

    // 2) ICY MP3 stream via playlist -> redirect -> stream.
    static Player player;
    player.start();
    player.set_volume(100);
    player.play_stream("http://127.0.0.1:8099/list.pls", "");
    std::uint64_t t0 = now_ms();
    char st[160], title[256], e[160];
    while (now_ms() - t0 < 6000)
    {
        usleep(100000);
        if (player.state() == PlayState::Error)
            break;
    }
    player.info(st, sizeof(st), title, sizeof(title), e, sizeof(e));
    std::printf("      state=%d station=[%s] title=[%s] err=[%s] kbps=%d rate=%d frames=%lld nonzero=%lld\n",
                static_cast<int>(player.state()), st, title, e, player.bitrate_kbps(), player.source_rate(),
                g_frames, g_nonzero);
    CHECK(player.state() == PlayState::Playing, "stream reaches Playing");
    CHECK(player.bitrate_kbps() == 128 && player.source_rate() == 44100, "mp3 frame info");
    CHECK(std::strstr(title, "Caf\xc3\xa9 Artist - Song") != nullptr, "ICY StreamTitle parsed (Latin-1 -> UTF-8)");
    CHECK(!std::strcmp(st, "Test Radio"), "icy-name used as station name");
    CHECK(g_nonzero > 10000, "non-silent PCM reached the audio thread");
    std::int16_t vis[kVisFrames * 2];
    player.vis_snapshot(vis);
    int peak = 0;
    for (int i = 0; i < kVisFrames * 2; ++i)
        peak = vis[i] > peak ? vis[i] : peak;
    CHECK(peak > 3000, "visualizer buffer has signal");

    // 3) Pause/stop.
    player.stop();
    usleep(300000);
    long long nz = g_nonzero;
    usleep(500000);
    CHECK(g_nonzero == nz && player.state() == PlayState::Stopped, "stop silences output");

    // 4) Local FLAC file.
    player.play_file("/tmp/rtest/test.flac", "test");
    t0 = now_ms();
    bool saw_playing = false;
    while (now_ms() - t0 < 6000)
    {
        usleep(50000);
        if (player.state() == PlayState::Playing)
            saw_playing = true;
        if (saw_playing && player.state() == PlayState::Stopped)
            break;
    }
    std::printf("      flac duration=%llu ms played=%llu ms\n", static_cast<unsigned long long>(player.duration_ms()),
                static_cast<unsigned long long>(player.played_ms()));
    CHECK(saw_playing && player.duration_ms() >= 2900 && player.duration_ms() <= 3100, "FLAC decodes with duration");
    CHECK(player.state() == PlayState::Stopped, "file ends -> Stopped (auto-advance trigger)");

    // 5) Local MP3 file.
    player.play_file("/tmp/rtest/test.mp3", "test mp3");
    usleep(1500000);
    CHECK(player.state() == PlayState::Playing && player.duration_ms() > 7000, "local MP3 plays with estimated duration");
    player.stop();

    // 6) Error path.
    player.play_stream("http://127.0.0.1:8099/nope", "bad");
    usleep(1500000);
    player.info(nullptr, 0, nullptr, 0, e, sizeof(e));
    std::printf("      err=[%s]\n", e);
    CHECK(player.state() == PlayState::Error, "404 -> Error state");

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
