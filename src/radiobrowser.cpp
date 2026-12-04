/*
 * RadioPS5 - radio-browser.info directory client implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Uses the public, community-run radio-browser.info API. Please support the
 * project at https://www.radio-browser.info/.
 */
#include "radiobrowser.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "http.hpp"
#include "json.hpp"

namespace rps
{
namespace
{
// Mirrors (radio-browser asks clients to spread load across them). Plain
// HTTP is supported by the API and avoids depending on TLS.
const char *kServers[] = {
    "de1.api.radio-browser.info", "de2.api.radio-browser.info", "nl1.api.radio-browser.info",
    "at1.api.radio-browser.info", "all.api.radio-browser.info",
};
constexpr int kServerCount = 5;
constexpr int kLimit = 200;
} // namespace

RadioBrowser::RadioBrowser() noexcept
{
    copy_str(status_, sizeof(status_), "Ready");
}

void RadioBrowser::start() noexcept
{
    thread_start(&RadioBrowser::thread_main, this, "rps_browser");
}

void *RadioBrowser::thread_main(void *self) noexcept
{
    static_cast<RadioBrowser *>(self)->run();
    return nullptr;
}

void RadioBrowser::request(Browse kind, const char *arg, bool mp3_only) noexcept
{
    Lock l(mutex_);
    req_kind_ = kind;
    copy_str(req_arg_, sizeof(req_arg_), arg ? arg : "");
    req_mp3_ = mp3_only;
    abort_ = 1; // cancel an in-flight fetch
    pending_ = 1;
    state_ = FetchState::Loading;
}

void RadioBrowser::count_click(const char *uuid) noexcept
{
    if (!uuid || !uuid[0])
        return;
    Lock l(mutex_);
    copy_str(click_uuid_, sizeof(click_uuid_), uuid);
    click_pending_ = 1;
}

void RadioBrowser::snapshot(Vec<Station> &out) noexcept
{
    Lock l(mutex_);
    out.clear();
    out.reserve(results_.size());
    for (std::size_t i = 0; i < results_.size(); ++i)
        out.push_back(results_[i]);
}

bool RadioBrowser::fetch(const char *path, Vec<Station> &out) noexcept
{
    ByteBuf body;
    char err[128] = {};
    for (int attempt = 0; attempt < kServerCount; ++attempt)
    {
        char url[1024];
        std::snprintf(url, sizeof(url), "http://%s%s", kServers[server_], path);
        abort_ = 0;
        if (http_get(url, body, &abort_, 4 * 1024 * 1024, err, sizeof(err)))
            break;
        if (abort_ || pending_)
            return false;
        server_ = (server_ + 1) % kServerCount;
        body.clear();
    }
    if (!body.size())
    {
        std::snprintf(status_, sizeof(status_), "Directory unreachable (%s)", err[0] ? err : "?");
        return false;
    }
    JsonReader jr(reinterpret_cast<const char *>(body.data()));
    if (!jr.begin_array())
    {
        copy_str(status_, sizeof(status_), "Unexpected directory response");
        return false;
    }
    char key[32];
    char val[600];
    while (jr.next_object())
    {
        Station s;
        std::memset(&s, 0, sizeof(s));
        char url[512] = {}, url_resolved[512] = {};
        while (jr.next_field(key, sizeof(key), val, sizeof(val)))
        {
            if (!std::strcmp(key, "stationuuid"))
                copy_str(s.uuid, sizeof(s.uuid), val);
            else if (!std::strcmp(key, "name"))
                copy_str(s.name, sizeof(s.name), val);
            else if (!std::strcmp(key, "url"))
                copy_str(url, sizeof(url), val);
            else if (!std::strcmp(key, "url_resolved"))
                copy_str(url_resolved, sizeof(url_resolved), val);
            else if (!std::strcmp(key, "homepage"))
                copy_str(s.homepage, sizeof(s.homepage), val);
            else if (!std::strcmp(key, "country"))
                copy_str(s.country, sizeof(s.country), val);
            else if (!std::strcmp(key, "countrycode"))
                copy_str(s.cc, sizeof(s.cc), val);
            else if (!std::strcmp(key, "tags"))
                copy_str(s.tags, sizeof(s.tags), val);
            else if (!std::strcmp(key, "codec"))
                copy_str(s.codec, sizeof(s.codec), val);
            else if (!std::strcmp(key, "bitrate"))
                s.bitrate = std::atoi(val);
            else if (!std::strcmp(key, "votes"))
                s.votes = std::atoi(val);
            else if (!std::strcmp(key, "clickcount"))
                s.clicks = std::atoi(val);
        }
        copy_str(s.url, sizeof(s.url), url_resolved[0] ? url_resolved : url);
        // Trim surrounding whitespace in names.
        char *n = s.name;
        while (*n == ' ')
            ++n;
        if (n != s.name)
            std::memmove(s.name, n, std::strlen(n) + 1);
        if (s.name[0] && s.url[0])
            out.push_back(s);
    }
    return true;
}

void RadioBrowser::run() noexcept
{
    for (;;)
    {
        if (click_pending_)
        {
            char uuid[40];
            {
                Lock l(mutex_);
                copy_str(uuid, sizeof(uuid), click_uuid_);
                click_pending_ = 0;
            }
            char url[256];
            std::snprintf(url, sizeof(url), "http://%s/json/url/%s", kServers[server_], uuid);
            ByteBuf body;
            int no_abort = 0;
            http_get(url, body, &no_abort, 64 * 1024, nullptr, 0);
        }
        if (!pending_)
        {
            sleep_ms(30);
            continue;
        }
        Browse kind;
        char arg[128];
        bool mp3;
        {
            Lock l(mutex_);
            kind = req_kind_;
            copy_str(arg, sizeof(arg), req_arg_);
            mp3 = req_mp3_;
            pending_ = 0;
            abort_ = 0;
        }
        char enc[400];
        url_encode(arg, enc, sizeof(enc));
        char path[700];
        const char *codec = mp3 ? "&codec=MP3" : "";
        switch (kind)
        {
        case Browse::Top:
            std::snprintf(path, sizeof(path),
                          "/json/stations/search?order=clickcount&reverse=true&hidebroken=true"
                          "&limit=%d%s",
                          kLimit, codec);
            break;
        case Browse::Voted:
            std::snprintf(path, sizeof(path),
                          "/json/stations/search?order=votes&reverse=true&hidebroken=true&limit=%d%s",
                          kLimit, codec);
            break;
        case Browse::Search:
            std::snprintf(path, sizeof(path),
                          "/json/stations/search?name=%s&order=clickcount&reverse=true"
                          "&hidebroken=true&limit=%d%s",
                          enc, kLimit, codec);
            break;
        case Browse::Genre:
            std::snprintf(path, sizeof(path),
                          "/json/stations/search?tag=%s&order=clickcount&reverse=true"
                          "&hidebroken=true&limit=%d%s",
                          enc, kLimit, codec);
            break;
        case Browse::Country:
        default:
            std::snprintf(path, sizeof(path),
                          "/json/stations/search?countrycode=%s&order=clickcount&reverse=true"
                          "&hidebroken=true&limit=%d%s",
                          enc, kLimit, codec);
            break;
        }
        copy_str(status_, sizeof(status_), "Loading stations from radio-browser.info...");
        Vec<Station> list;
        bool ok = fetch(path, list);
        if (pending_)
            continue; // superseded
        {
            Lock l(mutex_);
            if (ok)
            {
                results_.clear();
                for (std::size_t i = 0; i < list.size(); ++i)
                    results_.push_back(list[i]);
                std::snprintf(status_, sizeof(status_), "%u stations", static_cast<unsigned>(list.size()));
                state_ = FetchState::Ready;
            }
            else
                state_ = FetchState::Failed;
            gen_ = gen_ + 1;
        }
    }
}

#ifdef RPS_DEBUG
void RadioBrowser::debug_add(const char *name, const char *country, const char *tags, int bitrate) noexcept
{
    Lock l(mutex_);
    Station s;
    std::memset(&s, 0, sizeof(s));
    copy_str(s.name, sizeof(s.name), name);
    copy_str(s.country, sizeof(s.country), country);
    copy_str(s.tags, sizeof(s.tags), tags);
    copy_str(s.codec, sizeof(s.codec), "MP3");
    copy_str(s.url, sizeof(s.url), "http://example.invalid/stream");
    std::snprintf(s.uuid, sizeof(s.uuid), "dbg-%u", static_cast<unsigned>(results_.size()));
    s.bitrate = bitrate;
    s.votes = 1000 - static_cast<int>(results_.size()) * 7;
    s.clicks = 5000 - static_cast<int>(results_.size()) * 31;
    results_.push_back(s);
    state_ = FetchState::Ready;
    gen_ = gen_ + 1;
}
#endif

} // namespace rps
