/*
 * RadioPS5 background player (radiops5d) - platform layer for the payload
 * build. Implements the subset of platform.hpp used by the shared audio,
 * HTTP and settings code, on top of the ps5-payload-sdk (FreeBSD libc +
 * dlopen of system modules).
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform.hpp"

#ifdef RPS_HOST_TEST
// Host test build: print notifications instead of sending them.
static int sceKernelSendNotificationRequest(int, void *request, std::size_t, int)
{
    std::printf("[notify] %s\n", static_cast<char *>(request) + 45);
    return 0;
}
#else
extern "C" int sceKernelSendNotificationRequest(int device, void *request, std::size_t size, int blocking);
#endif

namespace rps
{
namespace
{
using AudioInitFn = int (*)();
using AudioOpenFn = int (*)(std::int32_t, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t, std::uint32_t);
using AudioOutputFn = int (*)(std::int32_t, const void *);
using AudioVolumeFn = int (*)(std::int32_t, std::int32_t, std::int32_t *);
using UserInitFn = int (*)(const void *);
using UserGetFn = int (*)(std::int32_t *);

AudioOutputFn g_output = nullptr;
int g_port = -1;
char g_data_dir[64] = {};
char g_download_dir[96] = {};
std::uint8_t g_notification[0xc30];
} // namespace

std::uint64_t now_ms() noexcept
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000u + static_cast<std::uint64_t>(ts.tv_nsec) / 1000000u;
}

void sleep_ms(std::uint32_t ms) noexcept
{
    usleep(ms * 1000u);
}

void notify(std::string_view message) noexcept
{
    std::memset(g_notification, 0, sizeof(g_notification));
    std::size_t cap = sizeof(g_notification) - 45 - 1;
    std::size_t n = message.size() < cap ? message.size() : cap;
    std::memcpy(g_notification + 45, message.data(), n);
    sceKernelSendNotificationRequest(0, g_notification, sizeof(g_notification), 0);
}

void *sys_sym(const char *module, const char *symbol) noexcept
{
    void *h = dlopen(module, RTLD_LAZY);
    if (!h)
    {
        char path[128];
        std::snprintf(path, sizeof(path), "/system/common/lib/%s", module);
        h = dlopen(path, RTLD_LAZY);
    }
    return h ? dlsym(h, symbol) : nullptr;
}

bool audio_open() noexcept
{
#ifdef RPS_HOST_TEST
    return true;
#endif
    const char *m = "libSceAudioOut.sprx";
    auto init = reinterpret_cast<AudioInitFn>(sys_sym(m, "sceAudioOutInit"));
    auto open_fn = reinterpret_cast<AudioOpenFn>(sys_sym(m, "sceAudioOutOpen"));
    auto vol_fn = reinterpret_cast<AudioVolumeFn>(sys_sym(m, "sceAudioOutSetVolume"));
    g_output = reinterpret_cast<AudioOutputFn>(sys_sym(m, "sceAudioOutOutput"));
    if (!init || !open_fn || !g_output)
        return false;
    init();
    std::int32_t user = -1;
    auto uinit = reinterpret_cast<UserInitFn>(sys_sym("libSceUserService.sprx", "sceUserServiceInitialize"));
    auto ufg = reinterpret_cast<UserGetFn>(sys_sym("libSceUserService.sprx", "sceUserServiceGetForegroundUser"));
    if (uinit && ufg)
    {
        std::int32_t prio = 700;
        uinit(&prio);
        ufg(&user);
    }
    // Port type 0 = MAIN, 1 = BGM (the system's background-music port).
    // Try the system user first, then the signed-in user.
    const std::int32_t users[2] = {0xff, user};
    const std::int32_t types[2] = {0, 1};
    for (std::int32_t type : types)
        for (std::int32_t u : users)
        {
            if (u < 0 || g_port >= 0)
                continue;
            g_port = open_fn(u, type, 0, kAudioGrain, kAudioRate, 1);
            if (g_port < 0)
                g_port = -1;
        }
    if (g_port < 0)
        return false;
    std::int32_t vol[2] = {32768, 32768};
    if (vol_fn)
        vol_fn(g_port, 0x3, vol);
    return true;
}

void audio_output(const std::int16_t *frames) noexcept
{
    if (g_port >= 0 && g_output)
        g_output(g_port, frames);
    else
        usleep(kAudioGrain * 1000000u / kAudioRate);
}

bool thread_start(ThreadFn fn, void *arg, const char *) noexcept
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t t;
    int rc = pthread_create(&t, &attr, fn, arg);
    pthread_attr_destroy(&attr);
    return rc == 0;
}

static_assert(sizeof(pthread_mutex_t) <= 64, "mutex storage too small");
Mutex::Mutex() noexcept
{
    pthread_mutex_init(reinterpret_cast<pthread_mutex_t *>(storage_), nullptr);
}
Mutex::~Mutex()
{
    pthread_mutex_destroy(reinterpret_cast<pthread_mutex_t *>(storage_));
}
void Mutex::lock() noexcept
{
    pthread_mutex_lock(reinterpret_cast<pthread_mutex_t *>(storage_));
}
void Mutex::unlock() noexcept
{
    pthread_mutex_unlock(reinterpret_cast<pthread_mutex_t *>(storage_));
}

void make_dir(const char *path) noexcept
{
    mkdir(path, 0777);
}

const char *data_dir() noexcept
{
    if (!g_data_dir[0])
    {
        // Same locations as the app, so favourites are shared.
#ifdef RPS_HOST_TEST
        const char *candidates[] = {"/tmp/rpsd"};
#else
        const char *candidates[] = {"/data/RadioPS5", "/download0/RadioPS5"};
#endif
        for (const char *c : candidates)
        {
            struct stat st;
            if (stat(c, &st) == 0)
            {
                std::snprintf(g_data_dir, sizeof(g_data_dir), "%s", c);
                break;
            }
        }
        if (!g_data_dir[0])
        {
            mkdir("/data/RadioPS5", 0777);
            std::snprintf(g_data_dir, sizeof(g_data_dir), "/data/RadioPS5");
        }
    }
    return g_data_dir;
}

const char *download_dir() noexcept
{
    if (!g_download_dir[0])
        std::snprintf(g_download_dir, sizeof(g_download_dir), "%s/Downloads", data_dir());
    return g_download_dir;
}

bool file_read_all(const char *path, char *&out, std::size_t &size) noexcept
{
    out = nullptr;
    size = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return false;
    off_t len = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    if (len < 0 || len > 16 * 1024 * 1024)
    {
        close(fd);
        return false;
    }
    out = new char[static_cast<std::size_t>(len) + 1];
    std::size_t got = 0;
    while (got < static_cast<std::size_t>(len))
    {
        ssize_t n = read(fd, out + got, static_cast<std::size_t>(len) - got);
        if (n <= 0)
            break;
        got += static_cast<std::size_t>(n);
    }
    close(fd);
    out[got] = '\0';
    size = got;
    return true;
}

bool file_write_all(const char *path, const void *data, std::size_t size) noexcept
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return false;
    bool ok = write(fd, data, size) == static_cast<ssize_t>(size);
    close(fd);
    return ok;
}

void log_line(const char *fmt, ...) noexcept
{
    char path[96];
    std::snprintf(path, sizeof(path), "%s/radiops5d.log", data_dir());
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(line, sizeof(line) - 2, fmt, ap);
    va_end(ap);
    if (n < 0)
        n = 0;
    if (n > static_cast<int>(sizeof(line)) - 2)
        n = sizeof(line) - 2;
    line[n++] = '\n';
    ssize_t w = write(fd, line, static_cast<std::size_t>(n));
    (void)w;
    close(fd);
}

} // namespace rps
