/*
 * RadioPS5 - background player client implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "bgplayer.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core.hpp"
#include "http.hpp"
#include "json.hpp"
#include "net.hpp"

#if __has_include("generated/daemon_elf.h")
#include "generated/daemon_elf.h" // kDaemonElf / kDaemonElfLen (built by tools/build-daemon.sh)
#else
static const unsigned char kDaemonElf[1] = {0};
static const unsigned kDaemonElfLen = 0;
#endif

namespace rps
{
namespace
{
constexpr std::uint16_t kDaemonPort = 9037;
constexpr std::uint16_t kLoaderPort = 9021;

Ip4 localhost() noexcept
{
    Ip4 ip;
    net_parse_ip("127.0.0.1", ip);
    return ip;
}

// Connects to 127.0.0.1:port with a short timeout. Returns fd or -1.
int connect_local(std::uint16_t port, int timeout_ms) noexcept
{
    int fd = net_connect(localhost(), port);
    if (fd < 0)
        return -1;
    std::uint64_t deadline = now_ms() + static_cast<std::uint64_t>(timeout_ms);
    for (;;)
    {
        int r = net_connect_ready(fd);
        if (r == 1)
            return fd;
        if (r < 0 || now_ms() > deadline)
        {
            net_close(fd);
            return -1;
        }
        sleep_ms(5);
    }
}

bool send_all(int fd, const void *data, std::size_t len, int timeout_ms) noexcept
{
    const auto *p = static_cast<const std::uint8_t *>(data);
    std::uint64_t deadline = now_ms() + static_cast<std::uint64_t>(timeout_ms);
    while (len)
    {
        int chunk = len > 65536 ? 65536 : static_cast<int>(len);
        int w = net_send(fd, p, chunk);
        if (w < 0 || now_ms() > deadline)
            return false;
        if (w == 0)
        {
            sleep_ms(2);
            continue;
        }
        p += w;
        len -= static_cast<std::size_t>(w);
    }
    return true;
}
} // namespace

void BgPlayer::start() noexcept
{
    thread_start(&BgPlayer::thread_main, this, "rps_bgclient");
}

void *BgPlayer::thread_main(void *self) noexcept
{
    static_cast<BgPlayer *>(self)->run();
    return nullptr;
}

void BgPlayer::set_message(const char *m) noexcept
{
    Lock l(mutex_);
    copy_str(message_, sizeof(message_), m);
}

void BgPlayer::message(char *out, int cap) noexcept
{
    Lock l(mutex_);
    copy_str(out, cap, message_);
}

void BgPlayer::status(BgStatus &out) noexcept
{
    Lock l(mutex_);
    out = status_;
}

bool BgPlayer::active() noexcept
{
    Lock l(mutex_);
    if (!status_.reachable)
        return false;
    PlayState s = status_.state;
    return s == PlayState::Connecting || s == PlayState::Buffering || s == PlayState::Playing ||
           s == PlayState::Paused;
}

void BgPlayer::push(const char *path) noexcept
{
    Lock l(mutex_);
    if (q_count_ >= 16)
    {
        // Drop the oldest command rather than block the UI.
        q_head_ = (q_head_ + 1) % 16;
        --q_count_;
    }
    copy_str(queue_[(q_head_ + q_count_) % 16], sizeof(queue_[0]), path);
    ++q_count_;
}

void BgPlayer::play_url(const char *url, const char *name) noexcept
{
    char eu[700], en[300], path[900];
    url_encode(url, eu, sizeof(eu));
    url_encode(name ? name : "", en, sizeof(en));
    std::snprintf(path, sizeof(path), "/api/play?url=%s&name=%s", eu, en);
    push(path);
}

void BgPlayer::play_file(const char *file, const char *name) noexcept
{
    char eu[700], en[160], path[900];
    url_encode(file, eu, sizeof(eu));
    url_encode(name ? name : "", en, sizeof(en));
    std::snprintf(path, sizeof(path), "/api/playfile?path=%s&name=%s", eu, en);
    push(path);
}

void BgPlayer::stop() noexcept
{
    if (reachable_)
        push("/api/stop");
}

void BgPlayer::toggle_pause() noexcept
{
    push("/api/pause");
}

void BgPlayer::next() noexcept
{
    push("/api/next");
}

void BgPlayer::prev() noexcept
{
    push("/api/prev");
}

void BgPlayer::set_volume(int v) noexcept
{
    if (!reachable_)
        return;
    char path[32];
    std::snprintf(path, sizeof(path), "/api/vol?v=%d", v);
    push(path);
}

void BgPlayer::set_notify(bool on) noexcept
{
    push(on ? "/api/notify?on=1" : "/api/notify?on=0");
}

void BgPlayer::quit() noexcept
{
    if (reachable_)
        push("/api/quit");
}

bool BgPlayer::request(const char *path, char *body, int cap) noexcept
{
    int fd = connect_local(kDaemonPort, 400);
    if (fd < 0)
        return false;
    char req[1024];
    int n = std::snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n", path);
    if (!send_all(fd, req, static_cast<std::size_t>(n), 1500))
    {
        net_close(fd);
        return false;
    }
    char buf[8192];
    int len = 0;
    std::uint64_t deadline = now_ms() + 2500;
    for (;;)
    {
        int r = net_recv(fd, buf + len, static_cast<int>(sizeof(buf)) - 1 - len);
        if (r > 0)
        {
            len += r;
            if (len >= static_cast<int>(sizeof(buf)) - 1)
                break;
            continue;
        }
        if (r == 0 || r == -2 || now_ms() > deadline)
            break;
        sleep_ms(3);
    }
    net_close(fd);
    buf[len] = '\0';
    if (std::strncmp(buf, "HTTP/1.", 7) != 0 || std::atoi(buf + 9) != 200)
        return false;
    const char *b = std::strstr(buf, "\r\n\r\n");
    if (body && cap > 0)
        copy_str(body, cap, b ? b + 4 : "");
    return true;
}

bool BgPlayer::ensure_running() noexcept
{
    char body[32];
    if (request("/api/ping", body, sizeof(body)))
    {
        reachable_ = 1;
        return true;
    }
    if (kDaemonElfLen == 0)
    {
        set_message("This build has no background player inside");
        return false;
    }
    launching_ = 1;
    set_message("Starting the background player...");
    int fd = connect_local(kLoaderPort, 1500);
    if (fd < 0)
    {
        launching_ = 0;
        set_message("No payload loader on port 9021 - load radiops5d.elf with your loader");
        return false;
    }
    bool sent = send_all(fd, kDaemonElf, kDaemonElfLen, 8000);
    net_close(fd);
    if (!sent)
    {
        launching_ = 0;
        set_message("Couldn't send the background player to the payload loader");
        return false;
    }
    for (int i = 0; i < 40; ++i)
    {
        sleep_ms(250);
        if (request("/api/ping", body, sizeof(body)))
        {
            reachable_ = 1;
            launching_ = 0;
            set_message("Background player running");
            return true;
        }
    }
    launching_ = 0;
    set_message("Background player didn't start - try loading radiops5d.elf manually");
    return false;
}

void BgPlayer::poll_status() noexcept
{
    char body[4096];
    if (!request("/api/status", body, sizeof(body)))
    {
        reachable_ = 0;
        Lock l(mutex_);
        status_.reachable = false;
        return;
    }
    reachable_ = 1;
    BgStatus s{};
    s.reachable = true;
    JsonReader jr(body);
    char key[32], val[600];
    if (jr.begin_array() && jr.next_object())
        while (jr.next_field(key, sizeof(key), val, sizeof(val)))
        {
            if (!std::strcmp(key, "state"))
                s.state = static_cast<PlayState>(std::atoi(val));
            else if (!std::strcmp(key, "volume"))
                s.volume = std::atoi(val);
            else if (!std::strcmp(key, "kbps"))
                s.kbps = std::atoi(val);
            else if (!std::strcmp(key, "notify"))
                s.notify = std::atoi(val) != 0;
            else if (!std::strcmp(key, "file"))
                s.file = std::atoi(val) != 0;
            else if (!std::strcmp(key, "audio"))
                s.audio = std::atoi(val) != 0;
            else if (!std::strcmp(key, "ip"))
                copy_str(s.ip, sizeof(s.ip), val);
            else if (!std::strcmp(key, "station"))
                copy_str(s.station, sizeof(s.station), val);
            else if (!std::strcmp(key, "title"))
                copy_str(s.title, sizeof(s.title), val);
            else if (!std::strcmp(key, "error"))
                copy_str(s.error, sizeof(s.error), val);
            else if (!std::strcmp(key, "url"))
                copy_str(s.url, sizeof(s.url), val);
        }
    Lock l(mutex_);
    status_ = s;
}

void BgPlayer::run() noexcept
{
    // A daemon from an earlier session may still be playing.
    poll_status();
    std::uint64_t next_poll = now_ms() + 1000;
    for (;;)
    {
        char path[900];
        bool have = false;
        {
            Lock l(mutex_);
            if (q_count_)
            {
                copy_str(path, sizeof(path), queue_[q_head_]);
                q_head_ = (q_head_ + 1) % 16;
                --q_count_;
                have = true;
            }
        }
        if (have)
        {
            bool needs_daemon = std::strncmp(path, "/api/play", 9) == 0 || std::strncmp(path, "/api/pause", 10) == 0 ||
                                std::strncmp(path, "/api/next", 9) == 0 || std::strncmp(path, "/api/prev", 9) == 0 ||
                                std::strncmp(path, "/api/notify", 11) == 0;
            if (needs_daemon ? ensure_running() : reachable_ != 0)
                request(path, nullptr, 0);
            poll_status();
            next_poll = now_ms() + 1000;
            continue;
        }
        if (now_ms() >= next_poll)
        {
            // Poll often while it's known to run, rarely otherwise.
            poll_status();
            next_poll = now_ms() + (reachable_ ? 1000 : 5000);
        }
        sleep_ms(30);
    }
}

} // namespace rps
