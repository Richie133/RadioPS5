/*
 * RadioPS5 - minimal JSON reader implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "json.hpp"

namespace rps
{
namespace
{
int put_utf8(char *out, int pos, int cap, unsigned cp) noexcept
{
    char tmp[4];
    int n;
    if (cp < 0x80)
    {
        tmp[0] = static_cast<char>(cp);
        n = 1;
    }
    else if (cp < 0x800)
    {
        tmp[0] = static_cast<char>(0xc0 | (cp >> 6));
        tmp[1] = static_cast<char>(0x80 | (cp & 0x3f));
        n = 2;
    }
    else if (cp < 0x10000)
    {
        tmp[0] = static_cast<char>(0xe0 | (cp >> 12));
        tmp[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        tmp[2] = static_cast<char>(0x80 | (cp & 0x3f));
        n = 3;
    }
    else
    {
        tmp[0] = static_cast<char>(0xf0 | (cp >> 18));
        tmp[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
        tmp[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        tmp[3] = static_cast<char>(0x80 | (cp & 0x3f));
        n = 4;
    }
    if (pos + n >= cap)
        return pos;
    for (int i = 0; i < n; ++i)
        out[pos + i] = tmp[i];
    return pos + n;
}

int hexval(char c) noexcept
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
} // namespace

void JsonReader::ws() noexcept
{
    while (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')
        ++p_;
}

bool JsonReader::begin_array() noexcept
{
    ws();
    if (*p_ != '[')
        return false;
    ++p_;
    return true;
}

bool JsonReader::next_object() noexcept
{
    // Finish any object we are inside.
    if (in_object_)
    {
        char k[8], v[8];
        while (next_field(k, sizeof(k), v, sizeof(v)))
        {
        }
    }
    for (;;)
    {
        ws();
        if (*p_ == ',')
        {
            ++p_;
            continue;
        }
        if (*p_ == '{')
        {
            ++p_;
            in_object_ = true;
            return true;
        }
        if (*p_ == ']' || *p_ == '\0')
            return false;
        skip_value();
    }
}

bool JsonReader::read_string(char *out, int cap) noexcept
{
    int n = 0;
    if (*p_ != '"')
        return false;
    ++p_;
    while (*p_ && *p_ != '"')
    {
        char c = *p_++;
        if (c == '\\')
        {
            char e = *p_++;
            unsigned cp = 0;
            switch (e)
            {
            case 'n':
                cp = '\n';
                break;
            case 't':
                cp = '\t';
                break;
            case 'r':
                cp = '\r';
                break;
            case 'b':
            case 'f':
                cp = ' ';
                break;
            case 'u':
            {
                for (int i = 0; i < 4; ++i)
                {
                    int h = hexval(*p_);
                    if (h < 0)
                        break;
                    cp = cp * 16 + static_cast<unsigned>(h);
                    ++p_;
                }
                if (cp >= 0xd800 && cp < 0xdc00 && p_[0] == '\\' && p_[1] == 'u')
                {
                    unsigned lo = 0;
                    const char *q = p_ + 2;
                    bool ok = true;
                    for (int i = 0; i < 4; ++i)
                    {
                        int h = hexval(q[i]);
                        if (h < 0)
                        {
                            ok = false;
                            break;
                        }
                        lo = lo * 16 + static_cast<unsigned>(h);
                    }
                    if (ok && lo >= 0xdc00 && lo < 0xe000)
                    {
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                        p_ = q + 4;
                    }
                }
                break;
            }
            case '\0':
                --p_;
                cp = 0;
                break;
            default:
                cp = static_cast<unsigned char>(e);
                break;
            }
            if (cp && out)
                n = put_utf8(out, n, cap, cp);
        }
        else if (out && n < cap - 1)
            out[n++] = c;
    }
    if (*p_ == '"')
        ++p_;
    if (out && cap > 0)
        out[n < cap ? n : cap - 1] = '\0';
    return true;
}

void JsonReader::skip_value() noexcept
{
    ws();
    if (*p_ == '"')
    {
        read_string(nullptr, 0);
        return;
    }
    if (*p_ == '{' || *p_ == '[')
    {
        int depth = 0;
        while (*p_)
        {
            if (*p_ == '"')
            {
                read_string(nullptr, 0);
                continue;
            }
            if (*p_ == '{' || *p_ == '[')
                ++depth;
            else if (*p_ == '}' || *p_ == ']')
            {
                --depth;
                if (depth == 0)
                {
                    ++p_;
                    return;
                }
            }
            ++p_;
        }
        return;
    }
    while (*p_ && *p_ != ',' && *p_ != '}' && *p_ != ']')
        ++p_;
}

bool JsonReader::next_field(char *key, int key_cap, char *value, int value_cap) noexcept
{
    if (!in_object_)
        return false;
    for (;;)
    {
        ws();
        if (*p_ == ',')
        {
            ++p_;
            continue;
        }
        if (*p_ == '}')
        {
            ++p_;
            in_object_ = false;
            return false;
        }
        if (*p_ == '\0')
        {
            in_object_ = false;
            return false;
        }
        if (*p_ != '"')
        {
            skip_value();
            continue;
        }
        read_string(key, key_cap);
        ws();
        if (*p_ == ':')
            ++p_;
        ws();
        value[0] = '\0';
        if (*p_ == '"')
            read_string(value, value_cap);
        else if (*p_ == '{' || *p_ == '[')
            skip_value();
        else
        {
            int n = 0;
            while (*p_ && *p_ != ',' && *p_ != '}' && *p_ != ']' && *p_ != ' ' && *p_ != '\n')
            {
                if (n < value_cap - 1)
                    value[n++] = *p_;
                ++p_;
            }
            value[n] = '\0';
        }
        return true;
    }
}

} // namespace rps
