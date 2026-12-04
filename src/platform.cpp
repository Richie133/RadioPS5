/*
 * RadioPS5 - platform layer implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The VideoOut bring-up (direct memory, tiled framebuffer, flip) follows the
 * CPU-rendering technique from ps5-native-app-boilerplate (GPL-3.0-or-later,
 * BlackBearReloaded), as first used in SeekerPS5.
 */
#include "platform.hpp"

#include <cstring>

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

extern "C"
{
    std::size_t sceKernelGetDirectMemorySize();
    int sceKernelAllocateDirectMemory(std::int64_t search_start, std::int64_t search_end,
                                      std::size_t length, std::size_t alignment, int memory_type,
                                      std::int64_t *physical_address);
    int sceKernelMapDirectMemory(void **address, std::size_t length, int protection, int flags,
                                 std::int64_t physical_address, std::size_t alignment);
    int sceKernelSendNotificationRequest(std::uint32_t device, void *request, std::size_t size,
                                         int blocking);
    int sceKernelUsleep(std::uint32_t microseconds);
    int sceKernelClockGettime(int clock_id, void *timespec_out);
    int sceKernelConvertUtcToLocaltime(std::int64_t utc, std::int64_t *local_time, void *tz,
                                       void *dst_sec);
    int sceSystemServiceHideSplashScreen();

    int sceVideoOutOpen(std::int32_t user_id, std::int32_t bus_type, std::int32_t index,
                        const void *param);
    int sceVideoOutSetFlipRate(std::int32_t handle, std::int32_t rate);
    int sceVideoOutSubmitFlip(std::int32_t handle, std::int32_t buffer_index,
                              std::uint32_t flip_mode, std::int64_t flip_argument);
    int sceVideoOutWaitVblank(std::int32_t handle);
    void sceVideoOutSetBufferAttribute2(void *attribute, std::uint64_t pixel_format,
                                        std::uint32_t tiling_mode, std::uint32_t width,
                                        std::uint32_t height, std::uint64_t option,
                                        std::uint32_t dcc_control, std::uint64_t dcc_clear_color);
    int sceVideoOutRegisterBuffers2(std::int32_t handle, std::int32_t set_index,
                                    std::int32_t buffer_index_start, void *buffers,
                                    std::int32_t buffer_count, void *attribute, std::int32_t category,
                                    void *option);

    struct SceUserServiceInitializeParams
    {
        std::int32_t priority;
    };
    int sceUserServiceInitialize(const SceUserServiceInitializeParams *params);
    int sceUserServiceGetInitialUser(std::int32_t *user_id);
    int sceUserServiceGetForegroundUser(std::int32_t *user_id);

    int scePadInit();
    int scePadOpen(std::int32_t user_id, std::int32_t type, std::int32_t index, const void *param);
    int scePadReadState(std::int32_t handle, void *data);

    int sceKernelLoadStartModule(const char *path, std::size_t args, const void *argp, std::uint32_t flags,
                                 void *opt, int *res);
    int sceKernelDlsym(int handle, const char *symbol, void **address);
}

namespace
{
using AudioInitFn = int (*)();
using AudioOpenFn = int (*)(std::int32_t, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t, std::uint32_t);
using AudioOutputFn = int (*)(std::int32_t, const void *);
using AudioVolumeFn = int (*)(std::int32_t, std::int32_t, std::int32_t *);
AudioOutputFn g_audio_output = nullptr;
} // namespace

namespace rps
{
namespace
{
constexpr std::size_t kFrameBytes = 0x1000000; // 16 MiB per buffer
constexpr std::size_t kMemoryBytes = kFrameBytes * 2;
constexpr std::size_t kMemoryAlign = 0x200000;
constexpr int kMemoryTypeWcGarlic = 3;
constexpr int kMapProtection = 0x33;
constexpr std::uint64_t kPixelFormatRgba8Srgb = UINT64_C(0x8000000022000000);

struct VideoBuffer
{
    void *data;
    void *metadata;
    void *reserved0;
    void *reserved1;
};

std::int32_t g_video = -1;
std::int32_t g_pad = -1;
std::int32_t g_audio = -1;
std::int32_t g_user = -1;
std::uint8_t *g_tiled[2] = {nullptr, nullptr};
int g_active = 0;
std::uint32_t *g_back = nullptr;
std::uint32_t g_prev_buttons = 0;
std::uint64_t g_repeat_at = 0;
std::uint32_t g_repeat_mask = 0;

std::uint8_t g_notification[0xc30];

// Precomputed tiled offsets for each row/column split (x and y are separable
// under XOR), making the per-frame blit much cheaper.
std::uint32_t g_tile_x[kScreenW];  // low XOR bits
std::uint32_t g_tile_xb[kScreenW]; // block offset
std::uint32_t g_tile_y[kScreenH];
std::uint32_t g_tile_yb[kScreenH];

std::uint32_t tile_x_part(unsigned x) noexcept
{
    const std::uint32_t off = ((x << 2) & 0xcU) ^ ((x << 5) & 0x380U) ^ ((x << 4) & 0x400U) ^
                              ((x << 6) & 0x800U) ^ ((x << 9) & 0xa000U);
    return off;
}
std::uint32_t tile_y_part(unsigned y) noexcept
{
    const std::uint32_t off = ((y << 4) & 0x70U) ^ ((y << 5) & 0xf00U) ^ ((y << 9) & 0x1000U) ^
                              ((y << 8) & 0x4000U);
    return off;
}

void flush_range(void *address, std::size_t length) noexcept
{
    auto *at = static_cast<std::uint8_t *>(address);
    const auto *end = at + length;
    for (; at < end; at += 64)
        __asm__ volatile("clflush (%0)" : : "r"(at) : "memory");
    __asm__ volatile("mfence" ::: "memory");
}

char g_data_dir[64] = {};
char g_download_dir[96] = {};
} // namespace

bool platform_init() noexcept
{
    SceUserServiceInitializeParams params{};
    params.priority = 700;
    sceUserServiceInitialize(&params);

    if (sceUserServiceGetInitialUser(&g_user) < 0 || g_user < 0)
        sceUserServiceGetForegroundUser(&g_user);

    scePadInit();
    g_pad = scePadOpen(g_user, 0, 0, nullptr);

    const std::uint32_t blocks_per_row = (kScreenW + 127U) >> 7;
    for (unsigned x = 0; x < static_cast<unsigned>(kScreenW); ++x)
    {
        g_tile_x[x] = tile_x_part(x);
        g_tile_xb[x] = (x >> 7) << 16;
    }
    for (unsigned y = 0; y < static_cast<unsigned>(kScreenH); ++y)
    {
        g_tile_y[y] = tile_y_part(y);
        g_tile_yb[y] = ((y >> 7) * blocks_per_row) << 16;
    }

    sceSystemServiceHideSplashScreen();
    g_video = sceVideoOutOpen(0xff, 0, 0, nullptr);
    if (g_video < 0)
        return false;

    const std::size_t pool = sceKernelGetDirectMemorySize();
    if (pool < kMemoryBytes)
        return false;

    std::int64_t physical = 0;
    if (sceKernelAllocateDirectMemory(0, static_cast<std::int64_t>(pool), kMemoryBytes,
                                      kMemoryAlign, kMemoryTypeWcGarlic, &physical) < 0)
        return false;

    void *mapped = nullptr;
    if (sceKernelMapDirectMemory(&mapped, kMemoryBytes, kMapProtection, 0, physical, kMemoryAlign) <
        0)
        return false;

    g_tiled[0] = static_cast<std::uint8_t *>(mapped);
    g_tiled[1] = g_tiled[0] + kFrameBytes;
    std::memset(mapped, 0, kMemoryBytes);
    flush_range(mapped, kMemoryBytes);

    g_back = static_cast<std::uint32_t *>(::operator new(kScreenW * kScreenH * sizeof(std::uint32_t)));
    std::memset(g_back, 0, kScreenW * kScreenH * sizeof(std::uint32_t));

    VideoBuffer buffers[2] = {
        {g_tiled[0], nullptr, nullptr, nullptr},
        {g_tiled[1], nullptr, nullptr, nullptr},
    };
    std::uint8_t attribute[80] = {};
    sceVideoOutSetFlipRate(g_video, 0);
    sceVideoOutSetBufferAttribute2(attribute, kPixelFormatRgba8Srgb, 0, kScreenW, kScreenH, 0, 0, 0);
    if (sceVideoOutRegisterBuffers2(g_video, 0, 0, buffers, 2, attribute, 0, nullptr) < 0)
        return false;
    return true;
}

std::uint32_t *back_buffer() noexcept
{
    return g_back;
}

void platform_present() noexcept
{
    std::uint8_t *dst = g_tiled[g_active];
    for (unsigned y = 0; y < static_cast<unsigned>(kScreenH); ++y)
    {
        const std::uint32_t *row = g_back + static_cast<std::size_t>(y) * kScreenW;
        std::uint8_t *base = dst + g_tile_yb[y];
        const std::uint32_t ylo = g_tile_y[y];
        for (unsigned x = 0; x < static_cast<unsigned>(kScreenW); ++x)
            *reinterpret_cast<std::uint32_t *>(base + g_tile_xb[x] + (g_tile_x[x] ^ ylo)) = row[x];
    }
    flush_range(dst, kFrameBytes);
    sceVideoOutSubmitFlip(g_video, g_active, 1, 0);
    sceVideoOutWaitVblank(g_video);
    g_active ^= 1;
}

void pad_poll(PadState &state) noexcept
{
    std::uint8_t buf[256];
    std::memset(buf, 0, sizeof(buf));
    std::uint32_t buttons = 0;
    int lx = 0, ly = 0, rx = 0, ry = 0;
    if (g_pad >= 0 && scePadReadState(g_pad, buf) == 0)
    {
        std::memcpy(&buttons, buf + 0, 4);
        lx = static_cast<int>(buf[4]) - 128;
        ly = static_cast<int>(buf[5]) - 128;
        rx = static_cast<int>(buf[6]) - 128;
        ry = static_cast<int>(buf[7]) - 128;
    }
    // Left stick doubles as a d-pad.
    if (ly < -90)
        buttons |= kPadUp;
    if (ly > 90)
        buttons |= kPadDown;
    if (lx < -90)
        buttons |= kPadLeft;
    if (lx > 90)
        buttons |= kPadRight;

    std::uint32_t pressed = buttons & ~g_prev_buttons;
    // Auto-repeat for directions so long lists scroll comfortably.
    const std::uint32_t dirs = kPadUp | kPadDown | kPadLeft | kPadRight;
    std::uint64_t t = now_ms();
    if (pressed & dirs)
    {
        g_repeat_mask = pressed & dirs;
        g_repeat_at = t + 380;
    }
    else if ((buttons & g_repeat_mask) && t >= g_repeat_at)
    {
        pressed |= buttons & g_repeat_mask;
        g_repeat_at = t + 70;
    }
    else if (!(buttons & g_repeat_mask))
        g_repeat_mask = 0;

    state.pressed = pressed;
    state.released = ~buttons & g_prev_buttons;
    state.buttons = buttons;
    state.lx = lx;
    state.ly = ly;
    state.rx = rx;
    state.ry = ry;
    g_prev_buttons = buttons;
}

std::uint64_t now_ms() noexcept
{
    struct Timespec
    {
        std::int64_t sec;
        std::int64_t nsec;
    } ts{};
    if (sceKernelClockGettime(4, &ts) != 0) // CLOCK_MONOTONIC
        return 0;
    return static_cast<std::uint64_t>(ts.sec) * 1000u + static_cast<std::uint64_t>(ts.nsec) / 1000000u;
}

void sleep_ms(std::uint32_t ms) noexcept
{
    sceKernelUsleep(ms * 1000u);
}

void notify(std::string_view message) noexcept
{
    std::memset(g_notification, 0, sizeof(g_notification));
    std::size_t cap = sizeof(g_notification) - 45 - 1;
    std::size_t n = message.size() < cap ? message.size() : cap;
    std::memcpy(g_notification + 45, message.data(), n);
    sceKernelSendNotificationRequest(0, g_notification, sizeof(g_notification), 0);
}

namespace
{
// Days-from-civil inverse (Howard Hinnant), for converting epoch seconds.
void civil_from_days(std::int64_t z, int &y, int &m, int &d) noexcept
{
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const std::int64_t yy = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yy + (m <= 2));
}
} // namespace

LocalTime local_time() noexcept
{
    timeval tv{};
    gettimeofday(&tv, nullptr);
    std::int64_t utc = tv.tv_sec;
    std::int64_t local = utc;
    std::uint8_t tz[32] = {};
    std::uint8_t dst[16] = {};
    if (sceKernelConvertUtcToLocaltime(utc, &local, tz, dst) != 0)
        local = utc;
    LocalTime lt{};
    std::int64_t days = local / 86400;
    std::int64_t secs = local % 86400;
    if (secs < 0)
    {
        secs += 86400;
        --days;
    }
    civil_from_days(days, lt.year, lt.month, lt.day);
    lt.hour = static_cast<int>(secs / 3600);
    lt.minute = static_cast<int>((secs / 60) % 60);
    lt.second = static_cast<int>(secs % 60);
    lt.weekday = static_cast<int>((days + 4) % 7);
    if (lt.weekday < 0)
        lt.weekday += 7;
    return lt;
}

void *sys_sym(const char *module, const char *symbol) noexcept
{
    struct Loaded
    {
        char name[48];
        int handle;
    };
    static Loaded loaded[8];
    static int count = 0;
    static Mutex lock;
    Lock l(lock);
    int handle = -1;
    for (int i = 0; i < count; ++i)
        if (!std::strcmp(loaded[i].name, module))
            handle = loaded[i].handle;
    if (handle == -1)
    {
        const char *prefixes[] = {"", "/system/common/lib/", "/system/priv/lib/"};
        for (const char *pre : prefixes)
        {
            char path[128];
            std::size_t a = std::strlen(pre), b = std::strlen(module);
            if (a + b + 1 > sizeof(path))
                continue;
            std::memcpy(path, pre, a);
            std::memcpy(path + a, module, b + 1);
            handle = sceKernelLoadStartModule(path, 0, nullptr, 0, nullptr, nullptr);
            if (handle >= 0)
                break;
        }
        if (count < 8)
        {
            std::size_t n = std::strlen(module);
            if (n > 47)
                n = 47;
            std::memcpy(loaded[count].name, module, n);
            loaded[count].name[n] = '\0';
            loaded[count].handle = handle < 0 ? -2 : handle;
            ++count;
        }
    }
    if (handle < 0)
        return nullptr;
    void *addr = nullptr;
    if (sceKernelDlsym(handle, symbol, &addr) != 0)
        return nullptr;
    return addr;
}

bool audio_open() noexcept
{
    auto init = reinterpret_cast<AudioInitFn>(sys_sym("libSceAudioOut.sprx", "sceAudioOutInit"));
    auto open_fn = reinterpret_cast<AudioOpenFn>(sys_sym("libSceAudioOut.sprx", "sceAudioOutOpen"));
    auto vol_fn = reinterpret_cast<AudioVolumeFn>(sys_sym("libSceAudioOut.sprx", "sceAudioOutSetVolume"));
    g_audio_output = reinterpret_cast<AudioOutputFn>(sys_sym("libSceAudioOut.sprx", "sceAudioOutOutput"));
    if (!init || !open_fn || !g_audio_output)
        return false;
    init();
    // 0xff = system user (plays for everyone, like a media app). Type 0 is MAIN,
    // param 1 = S16 stereo.
    g_audio = open_fn(0xff, 0, 0, kAudioGrain, kAudioRate, 1);
    if (g_audio < 0 && g_user >= 0)
        g_audio = open_fn(g_user, 0, 0, kAudioGrain, kAudioRate, 1);
    if (g_audio < 0)
        return false;
    std::int32_t vol[2] = {32768, 32768};
    if (vol_fn)
        vol_fn(g_audio, 0x3, vol);
    return true;
}

void audio_output(const std::int16_t *frames) noexcept
{
    if (g_audio >= 0 && g_audio_output)
        g_audio_output(g_audio, frames);
    else
        sceKernelUsleep(kAudioGrain * 1000000u / kAudioRate);
}

bool thread_start(ThreadFn fn, void *arg, const char *name) noexcept
{
    (void)name;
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
        // /data is the homebrew-writable area; fall back to /download0.
        const char *candidates[] = {"/data/RadioPS5", "/download0/RadioPS5"};
        for (const char *c : candidates)
        {
            mkdir(c, 0777);
            struct stat st;
            if (stat(c, &st) == 0)
            {
                std::size_t n = std::strlen(c);
                std::memcpy(g_data_dir, c, n + 1);
                break;
            }
        }
        if (!g_data_dir[0])
            std::memcpy(g_data_dir, "/data/RadioPS5", 15);
    }
    return g_data_dir;
}

const char *download_dir() noexcept
{
    if (!g_download_dir[0])
    {
        const char *base = data_dir();
        std::size_t n = std::strlen(base);
        std::memcpy(g_download_dir, base, n);
        std::memcpy(g_download_dir + n, "/Downloads", 11);
        mkdir(g_download_dir, 0777);
    }
    return g_download_dir;
}

bool file_read_all(const char *path, char *&out, std::size_t &size) noexcept
{
    out = nullptr;
    size = 0;
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return false;
    off_t len = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    if (len < 0 || len > 64 * 1024 * 1024)
    {
        close(fd);
        return false;
    }
    out = new char[static_cast<std::size_t>(len) + 1];
    std::size_t got = 0;
    while (got < static_cast<std::size_t>(len))
    {
        long n = read(fd, out + got, static_cast<std::size_t>(len) - got);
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
    const auto *p = static_cast<const std::uint8_t *>(data);
    std::size_t left = size;
    while (left)
    {
        long n = write(fd, p, left);
        if (n <= 0)
            break;
        p += n;
        left -= static_cast<std::size_t>(n);
    }
    close(fd);
    return left == 0;
}

} // namespace rps
