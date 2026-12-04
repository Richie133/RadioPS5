/*
 * RadioPS5 - small blocking HTTP/1.x client for worker threads.
 * Plain http:// uses raw sockets (with Shoutcast/Icecast ICY metadata);
 * https:// goes through the console's libSceHttp2 + libSceSsl.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>

#include "core.hpp"
#include "net.hpp"

namespace rps
{

struct Url
{
    bool https;
    std::uint16_t port;
    char host[256];
    char path[1536];
};

bool url_parse(const char *text, Url &out) noexcept;
// Percent-encodes a query value into out.
void url_encode(const char *in, char *out, int cap) noexcept;

class HttpStream
{
  public:
    HttpStream() noexcept = default;
    ~HttpStream()
    {
        close();
    }
    HttpStream(const HttpStream &) = delete;
    HttpStream &operator=(const HttpStream &) = delete;

    // Opens a GET request, following redirects. abort is polled while
    // waiting; when it becomes non-zero, the call returns false.
    bool open(const char *url, bool want_icy, const volatile int *abort) noexcept;
    // Reads body bytes (de-chunked). >0 bytes, 0 end of stream, -1 error/abort.
    int read(void *buf, int cap) noexcept;
    void close() noexcept;

    int status = 0;
    int icy_metaint = 0;
    long long content_length = -1;
    char content_type[64] = {};
    char icy_name[128] = {};
    char error[128] = {};

  private:
    int raw_read(void *buf, int cap) noexcept;
    bool open_plain(const Url &u, bool want_icy, char *redirect, int redirect_cap) noexcept;
    bool open_tls(const char *url, bool want_icy) noexcept;

    const volatile int *abort_ = nullptr;
    int fd_ = -1;
    int req_ = -1; // libSceHttp2 request id
    bool chunked_ = false;
    long long chunk_left_ = 0;
    bool chunk_done_ = false;
    // Bytes read past the header block.
    std::uint8_t pre_[4096];
    int pre_len_ = 0;
    int pre_pos_ = 0;
};

// Fetches an entire body (for JSON APIs). Returns false on failure.
bool http_get(const char *url, ByteBuf &body, const volatile int *abort, int max_bytes,
              char *err, int errcap) noexcept;

} // namespace rps
