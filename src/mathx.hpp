/*
 * RadioPS5 - small self-contained float math (no libm dependency).
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>
#include <cstring>

namespace rps
{
inline constexpr float kPi = 3.14159265358979f;

inline float msqrt(float x) noexcept
{
    if (x <= 0.f)
        return 0.f;
#if defined(__x86_64__)
    float r;
    __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x));
    return r;
#else
    float r = x;
    for (int i = 0; i < 20; ++i)
        r = 0.5f * (r + x / r);
    return r;
#endif
}

inline float mfloor(float x) noexcept
{
    int i = static_cast<int>(x);
    return static_cast<float>(x < static_cast<float>(i) ? i - 1 : i);
}

// sin with range reduction + 7th-order minimax-ish polynomial (~1e-4 error).
inline float msin(float x) noexcept
{
    const float two_pi = 2.f * kPi;
    x = x - two_pi * mfloor(x / two_pi + 0.5f); // [-pi, pi]
    // fold to [-pi/2, pi/2]
    if (x > kPi * 0.5f)
        x = kPi - x;
    else if (x < -kPi * 0.5f)
        x = -kPi - x;
    float x2 = x * x;
    return x * (1.f - x2 * (1.f / 6.f - x2 * (1.f / 120.f - x2 * (1.f / 5040.f))));
}
inline float mcos(float x) noexcept
{
    return msin(x + kPi * 0.5f);
}

// Natural log via exponent extraction + series on the mantissa.
inline float mlog(float x) noexcept
{
    if (x <= 0.f)
        return -1e30f;
    std::uint32_t bits;
    std::memcpy(&bits, &x, 4);
    int e = static_cast<int>((bits >> 23) & 0xff) - 127;
    bits = (bits & 0x7fffff) | 0x3f800000; // mantissa in [1,2)
    float m;
    std::memcpy(&m, &bits, 4);
    if (m > 1.41421356f)
    {
        m *= 0.5f;
        ++e;
    }
    float t = (m - 1.f) / (m + 1.f);
    float t2 = t * t;
    float s = 2.f * t * (1.f + t2 * (1.f / 3.f + t2 * (1.f / 5.f + t2 * (1.f / 7.f))));
    return s + static_cast<float>(e) * 0.69314718f;
}

inline float mlog10(float x) noexcept
{
    return mlog(x) * 0.4342944819f;
}

inline float mabs(float x) noexcept
{
    return x < 0.f ? -x : x;
}

inline int clampi(int v, int lo, int hi) noexcept
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// Tiny xorshift PRNG (for FM static, stars).
struct Rng
{
    std::uint32_t s = 0x9e3779b9u;
    std::uint32_t next() noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
};
} // namespace rps
