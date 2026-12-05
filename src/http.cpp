/*
 * RadioPS5 - HTTP client implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "http.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "platform.hpp"

#include <errno.h>

#if defined(__PROSPERO__)
// The app links libSceNet/libSceSsl/libSceHttp2 directly (FBNeo PS5 and
// fceuxs5 load them as native titles); the background-player payload
// (RPS_DAEMON) resolves them with dlopen instead.
#ifndef RPS_DAEMON
extern "C"
{
    int sceNetInit();
    int sceNetPoolCreate(const char *, int, int);
    int sceSslInit(std::size_t);
    int sceHttp2Init(int, int, std::size_t, int);
    int sceHttp2CreateTemplate(int, const char *, int, int);
    int sceHttp2CreateRequestWithURL(int, const char *, const char *, std::uint64_t);
    int sceHttp2DeleteRequest(int);
    int sceHttp2SendRequest(int, const void *, std::size_t);
    int sceHttp2GetStatusCode(int, int *);
    int sceHttp2ReadData(int, void *, std::size_t);
    int sceHttp2AbortRequest(int);
    int sceHttp2AddRequestHeader(int, const char *, const char *, std::uint32_t);
    int sceHttp2GetAllResponseHeaders(int, char **, std::size_t *);
    int sceHttp2SetRecvTimeOut(int, std::uint32_t);
    int sceHttp2SetConnectTimeOut(int, std::uint32_t);
    int sceHttp2SetResolveTimeOut(int, std::uint32_t);
}
#define RPS_SYM(module, name) reinterpret_cast<void *>(&::name)
#else
#define RPS_SYM(module, name) sys_sym(module, #name)
#endif
namespace
{
using NetInitFn = int (*)();
using NetPoolCreateFn = int (*)(const char *, int, int);
using SslInitFn = int (*)(std::size_t);
using H2InitFn = int (*)(int, int, std::size_t, int);
using H2TmplFn = int (*)(int, const char *, int, int);
using H2ReqFn = int (*)(int, const char *, const char *, std::uint64_t);
using H2IdFn = int (*)(int);
using H2SendFn = int (*)(int, const void *, std::size_t);
using H2StatusFn = int (*)(int, int *);
using H2ReadFn = int (*)(int, void *, std::size_t);
using H2HeaderFn = int (*)(int, const char *, const char *, std::uint32_t);
using H2AllHeadersFn = int (*)(int, char **, std::size_t *);
using H2TimeoutFn = int (*)(int, std::uint32_t);
struct H2Api
{
    H2ReqFn create_request = nullptr;
    H2IdFn delete_request = nullptr;
    H2SendFn send = nullptr;
    H2StatusFn status = nullptr;
    H2ReadFn read = nullptr;
    H2IdFn abort = nullptr;
    H2HeaderFn add_header = nullptr;
    H2AllHeadersFn all_headers = nullptr;
    H2TimeoutFn recv_timeout = nullptr;
    H2TimeoutFn connect_timeout = nullptr;
    H2TimeoutFn resolve_timeout = nullptr;
};
H2Api g_h2;
} // namespace
#endif

namespace rps
{
namespace
{
constexpr const char *kUserAgent = "RadioPS5/1.0 (PS5 homebrew)";

// Small DNS cache shared by worker threads.
struct DnsEntry
{
    char host[128];
    Ip4 ip;
    std::uint64_t at;
};
DnsEntry g_dns[16];
int g_dns_next = 0;
Mutex *g_dns_mutex = nullptr;

// Namespace-scope (constructed before main): no __cxa_guard_* imports.
Mutex g_dns_lock;
Mutex &dns_mutex() noexcept
{
    return g_dns_lock;
}

bool resolve_cached(const char *host, Ip4 &ip) noexcept
{
    (void)g_dns_mutex;
    {
        Lock l(dns_mutex());
        std::uint64_t t = now_ms();
        for (auto &e : g_dns)
            if (e.host[0] && std::strcmp(e.host, host) == 0 && t - e.at < 10 * 60 * 1000)
            {
                ip = e.ip;
                return true;
            }
    }
    if (!net_resolve(host, ip))
        return false;
    Lock l(dns_mutex());
    DnsEntry &e = g_dns[g_dns_next];
    g_dns_next = (g_dns_next + 1) % 16;
    copy_str(e.host, sizeof(e.host), host);
    e.ip = ip;
    e.at = now_ms();
    return true;
}

bool ci_prefix(const char *s, const char *prefix) noexcept
{
    while (*prefix)
    {
        char a = *s++, b = *prefix++;
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a + 32);
        if (b >= 'A' && b <= 'Z')
            b = static_cast<char>(b + 32);
        if (a != b)
            return false;
    }
    return true;
}

const char *header_value(const char *line) noexcept
{
    const char *c = std::strchr(line, ':');
    if (!c)
        return "";
    ++c;
    while (*c == ' ' || *c == '\t')
        ++c;
    return c;
}

#if defined(__PROSPERO__)
Mutex g_tls_lock;
Mutex &tls_mutex() noexcept
{
    return g_tls_lock;
}
int g_tls_tmpl = -2; // -2 = not tried, -1 = unavailable

int tls_template() noexcept
{
    Lock l(tls_mutex());
    if (g_tls_tmpl != -2)
        return g_tls_tmpl;
    g_tls_tmpl = -1;
    auto net_init = reinterpret_cast<NetInitFn>(RPS_SYM("libSceNet.sprx", sceNetInit));
    auto pool_create = reinterpret_cast<NetPoolCreateFn>(RPS_SYM("libSceNet.sprx", sceNetPoolCreate));
    auto ssl_init = reinterpret_cast<SslInitFn>(RPS_SYM("libSceSsl.sprx", sceSslInit));
    auto h2_init = reinterpret_cast<H2InitFn>(RPS_SYM("libSceHttp2.sprx", sceHttp2Init));
    auto h2_tmpl = reinterpret_cast<H2TmplFn>(RPS_SYM("libSceHttp2.sprx", sceHttp2CreateTemplate));
    [[maybe_unused]] const char *m = "libSceHttp2.sprx";
    g_h2.create_request = reinterpret_cast<H2ReqFn>(RPS_SYM(m, sceHttp2CreateRequestWithURL));
    g_h2.delete_request = reinterpret_cast<H2IdFn>(RPS_SYM(m, sceHttp2DeleteRequest));
    g_h2.send = reinterpret_cast<H2SendFn>(RPS_SYM(m, sceHttp2SendRequest));
    g_h2.status = reinterpret_cast<H2StatusFn>(RPS_SYM(m, sceHttp2GetStatusCode));
    g_h2.read = reinterpret_cast<H2ReadFn>(RPS_SYM(m, sceHttp2ReadData));
    g_h2.abort = reinterpret_cast<H2IdFn>(RPS_SYM(m, sceHttp2AbortRequest));
    g_h2.add_header = reinterpret_cast<H2HeaderFn>(RPS_SYM(m, sceHttp2AddRequestHeader));
    g_h2.all_headers = reinterpret_cast<H2AllHeadersFn>(RPS_SYM(m, sceHttp2GetAllResponseHeaders));
    g_h2.recv_timeout = reinterpret_cast<H2TimeoutFn>(RPS_SYM(m, sceHttp2SetRecvTimeOut));
    g_h2.connect_timeout = reinterpret_cast<H2TimeoutFn>(RPS_SYM(m, sceHttp2SetConnectTimeOut));
    g_h2.resolve_timeout = reinterpret_cast<H2TimeoutFn>(RPS_SYM(m, sceHttp2SetResolveTimeOut));
    log_line("starting HTTPS (libSceHttp2)");
    if (!net_init || !pool_create || !ssl_init || !h2_init || !h2_tmpl || !g_h2.create_request ||
        !g_h2.delete_request || !g_h2.send || !g_h2.status || !g_h2.read || !g_h2.abort ||
        !g_h2.add_header || !g_h2.all_headers || !g_h2.recv_timeout || !g_h2.connect_timeout ||
        !g_h2.resolve_timeout)
        return -1;
    net_init();
    int pool = pool_create("radiops5", 64 * 1024, 0);
    int ssl = pool >= 0 ? ssl_init(512 * 1024) : -1;
    int ctx = ssl >= 0 ? h2_init(pool, ssl, 512 * 1024, 4) : -1;
    log_line("HTTPS: pool %d, ssl %d, http2 %d", pool, ssl, ctx);
    if (ctx < 0)
        return -1;
    int tmpl = h2_tmpl(ctx, kUserAgent, 3, 1); // HTTP/1.1 allowed
    if (tmpl < 0)
        return -1;
    g_tls_tmpl = tmpl;
    return tmpl;
}
#endif
} // namespace

bool url_parse(const char *text, Url &out) noexcept
{
    std::memset(&out, 0, sizeof(out));
    const char *p = text;
    while (*p == ' ')
        ++p;
    if (ci_prefix(p, "https://"))
    {
        out.https = true;
        out.port = 443;
        p += 8;
    }
    else if (ci_prefix(p, "http://"))
    {
        out.port = 80;
        p += 7;
    }
    else
        return false;
    int n = 0;
    while (*p && *p != '/' && *p != ':' && *p != '?' && n < 255)
        out.host[n++] = *p++;
    out.host[n] = '\0';
    if (!n)
        return false;
    if (*p == ':')
    {
        ++p;
        int port = 0;
        while (*p >= '0' && *p <= '9')
            port = port * 10 + (*p++ - '0');
        if (port > 0 && port < 65536)
            out.port = static_cast<std::uint16_t>(port);
    }
    if (*p != '/')
    {
        out.path[0] = '/';
        copy_str(out.path + 1, sizeof(out.path) - 1, p);
    }
    else
        copy_str(out.path, sizeof(out.path), p);
    // Strip whitespace / fragments.
    for (char *q = out.path; *q; ++q)
        if (*q == '#' || *q == ' ' || *q == '\r' || *q == '\n')
        {
            *q = '\0';
            break;
        }
    return true;
}

void url_encode(const char *in, char *out, int cap) noexcept
{
    static const char *hexd = "0123456789ABCDEF";
    int n = 0;
    for (const char *p = in; *p && n < cap - 4; ++p)
    {
        auto c = static_cast<unsigned char>(*p);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '_' || c == '.' || c == '~')
            out[n++] = static_cast<char>(c);
        else
        {
            out[n++] = '%';
            out[n++] = hexd[c >> 4];
            out[n++] = hexd[c & 15];
        }
    }
    out[n] = '\0';
}

void HttpStream::close() noexcept
{
    if (fd_ >= 0)
        net_close(fd_);
    fd_ = -1;
#if defined(__PROSPERO__)
    if (req_ >= 0)
    {
        g_h2.abort(req_);
        g_h2.delete_request(req_);
    }
#endif
    req_ = -1;
    pre_len_ = pre_pos_ = 0;
    chunked_ = false;
    chunk_left_ = 0;
    chunk_done_ = false;
}

bool HttpStream::open(const char *url, bool want_icy, const volatile int *abort) noexcept
{
    abort_ = abort;
    char current[1600];
    copy_str(current, sizeof(current), url);
    for (int hop = 0; hop < 6; ++hop)
    {
        close();
        status = 0;
        icy_metaint = 0;
        content_length = -1;
        content_type[0] = icy_name[0] = error[0] = '\0';
        Url u;
        if (!url_parse(current, u))
        {
            copy_str(error, sizeof(error), "Unsupported URL");
            return false;
        }
        if (u.https)
        {
            if (open_tls(current, want_icy))
                return true;
            // Fall back to plain HTTP: many Icecast/Shoutcast hosts serve both.
            char plain[1600];
            std::snprintf(plain, sizeof(plain), "http://%s%s", u.host, u.path);
            if (!url_parse(plain, u))
                return false;
            if (abort_ && *abort_)
                return false;
        }
        char redirect[1600] = {};
        if (!open_plain(u, want_icy, redirect, sizeof(redirect)))
            return false;
        if (redirect[0])
        {
            if (redirect[0] == '/')
            {
                char abs[1600];
                std::snprintf(abs, sizeof(abs), "%s://%s:%u%s", u.https ? "https" : "http", u.host,
                              u.port, redirect);
                copy_str(current, sizeof(current), abs);
            }
            else
                copy_str(current, sizeof(current), redirect);
            continue;
        }
        return true;
    }
    copy_str(error, sizeof(error), "Too many redirects");
    return false;
}

bool HttpStream::open_plain(const Url &u, bool want_icy, char *redirect, int redirect_cap) noexcept
{
    Ip4 ip;
    if (!resolve_cached(u.host, ip))
    {
        log_line("http: DNS lookup for %s failed", u.host);
        copy_str(error, sizeof(error), "DNS lookup failed");
        return false;
    }
    fd_ = net_connect(ip, u.port);
    if (fd_ < 0)
    {
        log_line("http: connect to %s failed, errno %d", u.host, errno);
        copy_str(error, sizeof(error), "Connect failed");
        return false;
    }
    std::uint64_t deadline = now_ms() + 8000;
    for (;;)
    {
        int r = net_connect_ready(fd_);
        if (r == 1)
            break;
        if (r < 0 || now_ms() > deadline || (abort_ && *abort_))
        {
            copy_str(error, sizeof(error), r < 0 ? "Connection refused" : "Connect timed out");
            log_line("http: %s %s (errno %d)", u.host, error, errno);
            close();
            return false;
        }
        sleep_ms(10);
    }
    char req[2048];
    char hostport[300];
    if (u.port == 80)
        copy_str(hostport, sizeof(hostport), u.host);
    else
        std::snprintf(hostport, sizeof(hostport), "%s:%u", u.host, u.port);
    int n = std::snprintf(req, sizeof(req),
                          "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\n"
                          "%sConnection: close\r\n\r\n",
                          u.path, hostport, kUserAgent, want_icy ? "Icy-MetaData: 1\r\n" : "");
    int sent = 0;
    deadline = now_ms() + 8000;
    while (sent < n)
    {
        int w = net_send(fd_, req + sent, n - sent);
        if (w < 0 || now_ms() > deadline || (abort_ && *abort_))
        {
            log_line("http: send to %s failed after %d/%d bytes, errno %d", u.host, sent, n, errno);
            copy_str(error, sizeof(error), "Send failed");
            close();
            return false;
        }
        if (w == 0)
            sleep_ms(5);
        sent += w;
    }
    // Read the header block.
    char head[8192];
    int hl = 0;
    int body_at = -1;
    deadline = now_ms() + 10000;
    while (body_at < 0)
    {
        if (hl >= static_cast<int>(sizeof(head)) - 1)
            break;
        int r = net_recv(fd_, head + hl, static_cast<int>(sizeof(head)) - 1 - hl);
        if (r == -1)
        {
            if (now_ms() > deadline || (abort_ && *abort_))
                break;
            sleep_ms(5);
            continue;
        }
        if (r <= 0)
            break;
        hl += r;
        head[hl] = '\0';
        for (int i = 3; i < hl; ++i)
            if (head[i - 3] == '\r' && head[i - 2] == '\n' && head[i - 1] == '\r' && head[i] == '\n')
            {
                body_at = i + 1;
                break;
            }
        if (body_at < 0)
            for (int i = 1; i < hl; ++i)
                if (head[i - 1] == '\n' && head[i] == '\n')
                {
                    body_at = i + 1;
                    break;
                }
    }
    if (body_at < 0)
    {
        copy_str(error, sizeof(error), "No HTTP response");
        close();
        return false;
    }
    // Leftover body bytes.
    pre_len_ = hl - body_at;
    if (pre_len_ > static_cast<int>(sizeof(pre_)))
        pre_len_ = sizeof(pre_);
    std::memcpy(pre_, head + body_at, static_cast<std::size_t>(pre_len_));
    pre_pos_ = 0;
    head[body_at] = '\0';

    // Parse status + headers line by line.
    char *line = head;
    bool first = true;
    while (line && *line)
    {
        char *eol = std::strchr(line, '\n');
        if (eol)
        {
            *eol = '\0';
            if (eol > line && eol[-1] == '\r')
                eol[-1] = '\0';
        }
        if (first)
        {
            // "HTTP/1.1 200 OK" or "ICY 200 OK"
            const char *sp = std::strchr(line, ' ');
            status = sp ? std::atoi(sp + 1) : 0;
            first = false;
        }
        else if (ci_prefix(line, "location:"))
            copy_str(redirect, redirect_cap, header_value(line));
        else if (ci_prefix(line, "transfer-encoding:") && ci_prefix(header_value(line), "chunked"))
            chunked_ = true;
        else if (ci_prefix(line, "content-length:"))
            content_length = std::atoll(header_value(line));
        else if (ci_prefix(line, "content-type:"))
            copy_str(content_type, sizeof(content_type), header_value(line));
        else if (ci_prefix(line, "icy-metaint:"))
            icy_metaint = std::atoi(header_value(line));
        else if (ci_prefix(line, "icy-name:"))
            copy_str(icy_name, sizeof(icy_name), header_value(line));
        line = eol ? eol + 1 : nullptr;
    }
    if (status >= 300 && status < 400 && redirect[0])
        return true;
    redirect[0] = '\0';
    if (status != 200)
    {
        std::snprintf(error, sizeof(error), "HTTP %d", status);
        close();
        return false;
    }
    return true;
}

bool HttpStream::open_tls(const char *url, bool want_icy) noexcept
{
#if defined(__PROSPERO__)
    int tmpl = tls_template();
    if (tmpl < 0)
    {
        copy_str(error, sizeof(error), "HTTPS unavailable");
        return false;
    }
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        bool icy = want_icy && attempt == 0;
        req_ = g_h2.create_request(tmpl, "GET", url, 0);
        if (req_ < 0)
        {
            copy_str(error, sizeof(error), "HTTPS request failed");
            req_ = -1;
            return false;
        }
        g_h2.resolve_timeout(req_, 8 * 1000000);
        g_h2.connect_timeout(req_, 8 * 1000000);
        g_h2.recv_timeout(req_, 4 * 1000000);
        if (icy)
            g_h2.add_header(req_, "Icy-MetaData", "1", 0);
        if (g_h2.send(req_, nullptr, 0) != 0 || (abort_ && *abort_))
        {
            copy_str(error, sizeof(error), "HTTPS send failed");
            g_h2.delete_request(req_);
            req_ = -1;
            return false;
        }
        g_h2.status(req_, &status);
        if (status != 200)
        {
            std::snprintf(error, sizeof(error), "HTTPS %d", status);
            g_h2.delete_request(req_);
            req_ = -1;
            return false;
        }
        char *hdr = nullptr;
        std::size_t hsize = 0;
        bool headers_ok = g_h2.all_headers(req_, &hdr, &hsize) == 0 && hdr;
        if (headers_ok)
        {
            char buf[4096];
            std::size_t n = hsize < sizeof(buf) - 1 ? hsize : sizeof(buf) - 1;
            std::memcpy(buf, hdr, n);
            buf[n] = '\0';
            char *line = buf;
            while (line && *line)
            {
                char *eol = std::strchr(line, '\n');
                if (eol)
                {
                    *eol = '\0';
                    if (eol > line && eol[-1] == '\r')
                        eol[-1] = '\0';
                }
                if (ci_prefix(line, "content-type:"))
                    copy_str(content_type, sizeof(content_type), header_value(line));
                else if (ci_prefix(line, "icy-metaint:"))
                    icy_metaint = std::atoi(header_value(line));
                else if (ci_prefix(line, "icy-name:"))
                    copy_str(icy_name, sizeof(icy_name), header_value(line));
                else if (ci_prefix(line, "content-length:"))
                    content_length = std::atoll(header_value(line));
                line = eol ? eol + 1 : nullptr;
            }
            return true;
        }
        // Without header access we can't find icy-metaint; retry without it.
        g_h2.delete_request(req_);
        req_ = -1;
        if (!icy)
            return false;
    }
    return false;
#else
    (void)url;
    (void)want_icy;
    copy_str(error, sizeof(error), "HTTPS unavailable");
    return false;
#endif
}

int HttpStream::raw_read(void *buf, int cap) noexcept
{
    if (pre_pos_ < pre_len_)
    {
        int n = pre_len_ - pre_pos_;
        if (n > cap)
            n = cap;
        std::memcpy(buf, pre_ + pre_pos_, static_cast<std::size_t>(n));
        pre_pos_ += n;
        return n;
    }
#if defined(__PROSPERO__)
    if (req_ >= 0)
    {
        if (abort_ && *abort_)
            return -1;
        int n = g_h2.read(req_, buf, static_cast<std::size_t>(cap));
        if (n < 0)
            return -1;
        return n;
    }
#endif
    if (fd_ < 0)
        return -1;
    std::uint64_t deadline = now_ms() + 15000;
    for (;;)
    {
        if (abort_ && *abort_)
            return -1;
        int r = net_recv(fd_, buf, cap);
        if (r > 0)
            return r;
        if (r == 0)
            return 0;
        if (r == -2)
            return -1;
        if (now_ms() > deadline)
            return -1;
        sleep_ms(4);
    }
}

int HttpStream::read(void *buf, int cap) noexcept
{
    if (!chunked_)
        return raw_read(buf, cap);
    if (chunk_done_)
        return 0;
    if (chunk_left_ == 0)
    {
        // Read a chunk-size line.
        char line[32];
        int n = 0;
        for (;;)
        {
            char c;
            int r = raw_read(&c, 1);
            if (r <= 0)
                return r;
            if (c == '\n')
            {
                if (n == 0)
                    continue; // CRLF after previous chunk
                break;
            }
            if (c != '\r' && n < 31)
                line[n++] = c;
        }
        line[n] = '\0';
        chunk_left_ = std::strtoll(line, nullptr, 16);
        if (chunk_left_ <= 0)
        {
            chunk_done_ = true;
            return 0;
        }
    }
    int want = cap;
    if (want > chunk_left_)
        want = static_cast<int>(chunk_left_);
    int r = raw_read(buf, want);
    if (r > 0)
        chunk_left_ -= r;
    return r;
}

bool http_get(const char *url, ByteBuf &body, const volatile int *abort, int max_bytes, char *err,
              int errcap) noexcept
{
    body.clear();
    HttpStream s;
    if (!s.open(url, false, abort))
    {
        if (err)
            copy_str(err, errcap, s.error);
        return false;
    }
    std::uint8_t buf[8192];
    for (;;)
    {
        int n = s.read(buf, sizeof(buf));
        if (n < 0)
        {
            if (err)
                copy_str(err, errcap, "Read failed");
            return false;
        }
        if (n == 0)
            break;
        body.raw(buf, static_cast<std::size_t>(n));
        if (static_cast<int>(body.size()) > max_bytes)
            break;
        if (s.content_length > 0 && static_cast<long long>(body.size()) >= s.content_length)
            break;
    }
    body.u8(0); // NUL-terminate for parsers
    return true;
}

} // namespace rps
