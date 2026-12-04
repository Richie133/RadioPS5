/*
 * RadioPS5 - settings persistence.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "platform.hpp"

namespace rps
{
namespace
{
void path_for(const char *file, char *out, int cap) noexcept
{
    std::snprintf(out, static_cast<std::size_t>(cap), "%s/%s", data_dir(), file);
}

// Copies the next tab/newline-terminated field.
const char *field(const char *p, char *out, int cap) noexcept
{
    int n = 0;
    while (*p && *p != '\t' && *p != '\n' && *p != '\r')
    {
        if (n < cap - 1)
            out[n++] = *p;
        ++p;
    }
    out[n] = '\0';
    if (*p == '\t')
        ++p;
    return p;
}

void sanitize(const char *in, char *out, int cap) noexcept
{
    int n = 0;
    for (const char *p = in; *p && n < cap - 1; ++p)
        out[n++] = (*p == '\t' || *p == '\n' || *p == '\r') ? ' ' : *p;
    out[n] = '\0';
}
} // namespace

void settings_load(Settings &s) noexcept
{
    char path[160];
    path_for("settings.ini", path, sizeof(path));
    char *text = nullptr;
    std::size_t size = 0;
    if (!file_read_all(path, text, size))
        return;
    char *line = text;
    while (line && *line)
    {
        char *eol = std::strchr(line, '\n');
        if (eol)
            *eol = '\0';
        char *eq = std::strchr(line, '=');
        if (eq)
        {
            *eq = '\0';
            const char *k = line;
            const char *v = eq + 1;
            std::size_t vl = std::strlen(v);
            char val[160];
            copy_str(val, sizeof(val), v);
            if (vl && val[vl - 1] == '\r')
                val[vl - 1] = '\0';
            if (!std::strcmp(k, "theme"))
                s.theme = std::atoi(val);
            else if (!std::strcmp(k, "daynight"))
                s.daynight = std::atoi(val);
            else if (!std::strcmp(k, "vis"))
                s.vis_mode = std::atoi(val);
            else if (!std::strcmp(k, "volume"))
                s.volume = std::atoi(val);
            else if (!std::strcmp(k, "fm"))
                s.fm_freq10 = std::atoi(val);
            else if (!std::strcmp(k, "fm_static"))
                s.fm_static = std::atoi(val) != 0;
            else if (!std::strcmp(k, "mp3_only"))
                s.mp3_only = std::atoi(val) != 0;
            else if (!std::strcmp(k, "clock24"))
                s.clock24 = std::atoi(val) != 0;
            else if (!std::strcmp(k, "slsk_auto"))
                s.slsk_auto = std::atoi(val) != 0;
            else if (!std::strcmp(k, "bg_always"))
                s.bg_always = std::atoi(val) != 0;
            else if (!std::strcmp(k, "bg_notify"))
                s.bg_notify = std::atoi(val) != 0;
            else if (!std::strcmp(k, "country"))
                copy_str(s.country, sizeof(s.country), val);
            else if (!std::strcmp(k, "slsk_user"))
                copy_str(s.slsk_user, sizeof(s.slsk_user), val);
            else if (!std::strcmp(k, "slsk_pass"))
                copy_str(s.slsk_pass, sizeof(s.slsk_pass), val);
            else if (!std::strcmp(k, "slsk_server"))
                copy_str(s.slsk_server, sizeof(s.slsk_server), val);
        }
        line = eol ? eol + 1 : nullptr;
    }
    delete[] text;
    if (s.fm_freq10 < 875 || s.fm_freq10 > 1080)
        s.fm_freq10 = 1013;
    if (s.volume < 0 || s.volume > 100)
        s.volume = 70;
}

void settings_save(const Settings &s) noexcept
{
    char path[160];
    path_for("settings.ini", path, sizeof(path));
    char buf[1024];
    int n = std::snprintf(buf, sizeof(buf),
                          "theme=%d\ndaynight=%d\nvis=%d\nvolume=%d\nfm=%d\nfm_static=%d\nmp3_only=%d\n"
                          "clock24=%d\nslsk_auto=%d\ncountry=%s\nslsk_user=%s\nslsk_pass=%s\n"
                          "slsk_server=%s\nbg_always=%d\nbg_notify=%d\n",
                          s.theme, s.daynight, s.vis_mode, s.volume, s.fm_freq10, s.fm_static ? 1 : 0,
                          s.mp3_only ? 1 : 0, s.clock24 ? 1 : 0, s.slsk_auto ? 1 : 0, s.country,
                          s.slsk_user, s.slsk_pass, s.slsk_server, s.bg_always ? 1 : 0, s.bg_notify ? 1 : 0);
    if (n > 0)
        file_write_all(path, buf, static_cast<std::size_t>(n));
}

void stations_load(const char *file, Vec<Station> &out) noexcept
{
    out.clear();
    char path[160];
    path_for(file, path, sizeof(path));
    char *text = nullptr;
    std::size_t size = 0;
    if (!file_read_all(path, text, size))
        return;
    const char *p = text;
    while (*p)
    {
        Station s;
        std::memset(&s, 0, sizeof(s));
        char br[16];
        p = field(p, s.name, sizeof(s.name));
        p = field(p, s.url, sizeof(s.url));
        p = field(p, s.uuid, sizeof(s.uuid));
        p = field(p, s.country, sizeof(s.country));
        p = field(p, s.tags, sizeof(s.tags));
        p = field(p, br, sizeof(br));
        p = field(p, s.cc, sizeof(s.cc));
        s.bitrate = std::atoi(br);
        copy_str(s.codec, sizeof(s.codec), "MP3");
        while (*p && *p != '\n')
            ++p;
        if (*p == '\n')
            ++p;
        if (s.name[0] && s.url[0])
            out.push_back(s);
    }
    delete[] text;
}

void stations_save(const char *file, const Vec<Station> &list) noexcept
{
    ByteBuf b;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const Station &s = list[i];
        char name[128], tags[128], country[48];
        sanitize(s.name, name, sizeof(name));
        sanitize(s.tags, tags, sizeof(tags));
        sanitize(s.country, country, sizeof(country));
        char line[1200];
        int n = std::snprintf(line, sizeof(line), "%s\t%s\t%s\t%s\t%s\t%d\t%s\n", name, s.url, s.uuid,
                              country, tags, s.bitrate, s.cc);
        if (n > 0)
            b.raw(line, static_cast<std::size_t>(n));
    }
    char path[160];
    path_for(file, path, sizeof(path));
    file_write_all(path, b.data() ? b.data() : reinterpret_cast<const std::uint8_t *>(""), b.size());
}

} // namespace rps
