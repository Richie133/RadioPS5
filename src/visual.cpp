/*
 * RadioPS5 - VLC visualization port.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The FFT below is VLC's modules/visualization/visual/fft.c ("Mainly taken
 * from XMMS's code", Richard Boulton and Ralph Loader, GPL-2.0-or-later),
 * and the effect algorithms (band scales, LOG_OFFSET, PEAK_SPEED,
 * BAR_DECREASE_SPEED, needle ballistics) follow VLC's effects.c by the
 * VideoLAN team (GPL-2.0-or-later). Used here under GPL-3.0-or-later.
 */
#include "visual.hpp"

#include <cstring>

#include "mathx.hpp"

namespace rps
{
namespace
{
// ---- VLC fft.c ----
constexpr int FFT_BUFFER_SIZE_LOG = 9;
constexpr int FFT_BUFFER_SIZE = 1 << FFT_BUFFER_SIZE_LOG;
constexpr double FFT_MAX_VALUE_OUTPUT = (FFT_BUFFER_SIZE / 2) * 32767.0;
constexpr double FFT_SCALING_VALUE = FFT_MAX_VALUE_OUTPUT * FFT_MAX_VALUE_OUTPUT * 2;

struct FftState
{
    float real[FFT_BUFFER_SIZE];
    float imag[FFT_BUFFER_SIZE];
    unsigned bit_reverse[FFT_BUFFER_SIZE];
    float sintable[FFT_BUFFER_SIZE / 2];
    float costable[FFT_BUFFER_SIZE / 2];
};
FftState g_fft;
bool g_fft_ready = false;

unsigned reverse_bits(unsigned initial) noexcept
{
    unsigned reversed = 0;
    for (int loop = 0; loop < FFT_BUFFER_SIZE_LOG; loop++)
    {
        reversed <<= 1;
        reversed += (initial & 1);
        initial >>= 1;
    }
    return reversed;
}

void fft_init() noexcept
{
    for (unsigned i = 0; i < FFT_BUFFER_SIZE; i++)
        g_fft.bit_reverse[i] = reverse_bits(i);
    for (unsigned i = 0; i < FFT_BUFFER_SIZE / 2; i++)
    {
        float j = 2 * kPi * static_cast<float>(i) / FFT_BUFFER_SIZE;
        g_fft.costable[i] = mcos(j);
        g_fft.sintable[i] = msin(j);
    }
    g_fft_ready = true;
}

void fft_perform(const std::int16_t *input, float *output) noexcept
{
    float *re = g_fft.real, *im = g_fft.imag;
    for (int i = 0; i < FFT_BUFFER_SIZE; i++)
    {
        re[i] = input[g_fft.bit_reverse[i]];
        im[i] = 0;
    }
    unsigned exchanges = 1;
    unsigned factfact = FFT_BUFFER_SIZE / 2;
    for (int i = FFT_BUFFER_SIZE_LOG; i != 0; i--)
    {
        for (unsigned j = 0; j != exchanges; j++)
        {
            float fact_real = g_fft.costable[j * factfact];
            float fact_imag = g_fft.sintable[j * factfact];
            for (unsigned k = j; k < FFT_BUFFER_SIZE; k += exchanges << 1)
            {
                unsigned k1 = k + exchanges;
                float tmp_real = fact_real * re[k1] - fact_imag * im[k1];
                float tmp_imag = fact_real * im[k1] + fact_imag * re[k1];
                re[k1] = re[k] - tmp_real;
                im[k1] = im[k] - tmp_imag;
                re[k] += tmp_real;
                im[k] += tmp_imag;
            }
        }
        exchanges <<= 1;
        factfact >>= 1;
    }
    for (int i = 0; i <= FFT_BUFFER_SIZE / 2; i++)
        output[i] = re[i] * re[i] + im[i] * im[i];
    output[0] /= 4;
    output[FFT_BUFFER_SIZE / 2] /= 4;
}

// ---- VLC effects.c constants ----
constexpr int PEAK_SPEED = 1;
constexpr int BAR_DECREASE_SPEED = 5;
constexpr float LOG_OFFSET = 0.1f;
constexpr float GRAD_ANGLE_MIN = 0.2f;
constexpr float GRAD_ANGLE_MAX = 0.5f;
constexpr float GRAD_INCR = 0.01f;

const int kXscale1[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 11, 15, 20, 27, 36, 47, 62, 82, 107, 141, 184, 255};
const int kXscale2[] = {0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,
                        14,  15,  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,
                        28,  29,  30,  31,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,
                        42,  43,  44,  45,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,
                        56,  57,  58,  59,  61,  63,  67,  72,  77,  82,  87,  93,  99,  105,
                        110, 115, 121, 130, 141, 152, 163, 174, 185, 200, 255};
constexpr int kVlcHeight = 380; // VLC caps bar heights at 380
} // namespace

const char *vis_name(int mode) noexcept
{
    switch (mode)
    {
    case VIS_SPECTRUM:
        return "VLC Spectrum";
    case VIS_SPECTRUM80:
        return "VLC Spectrum (80 bands)";
    case VIS_SCOPE:
        return "VLC Scope";
    case VIS_VUMETER:
        return "VLC VU Meter";
    case VIS_SPECTROMETER:
        return "VLC Spectrometer";
    default:
        return "Off";
    }
}

Visualizer::Visualizer() noexcept
{
    std::memset(samples_, 0, sizeof(samples_));
    std::memset(dest_, 0, sizeof(dest_));
    if (!g_fft_ready)
        fft_init();
}

void Visualizer::update(const std::int16_t *stereo) noexcept
{
    std::memcpy(samples_, stereo, sizeof(samples_));
    std::int16_t mono[FFT_BUFFER_SIZE];
    // VLC feeds the first channel; take the newest 512 frames.
    const std::int16_t *src = samples_ + (1024 - FFT_BUFFER_SIZE) * 2;
    for (int i = 0; i < FFT_BUFFER_SIZE; ++i)
        mono[i] = src[i * 2];
    float out[FFT_BUFFER_SIZE / 2 + 1];
    fft_perform(mono, out);
    for (int i = 0; i < FFT_BUFFER_SIZE / 2; i++)
    {
        double v = out[i] * 65535.0 / FFT_SCALING_VALUE;
        dest_[i] = static_cast<std::uint16_t>(v > 65535.0 ? 65535.0 : v);
    }
}

void Visualizer::bands(int nb, const int *xscale, int *height, int *peaks, int *prev) noexcept
{
    for (int i = 0; i < nb; i++)
    {
        int y = 0;
        for (int j = xscale[i]; j < xscale[i + 1]; j++)
            if (dest_[j] > y)
                y = dest_[j];
        if (y != 0)
        {
            height[i] = static_cast<int>(mlog(static_cast<float>(y) + LOG_OFFSET) * 30.f);
            if (height[i] > kVlcHeight)
                height[i] = kVlcHeight;
        }
        else
            height[i] = 0;
        if (height[i] > peaks[i])
            peaks[i] = height[i];
        else if (peaks[i] > 0)
        {
            peaks[i] -= PEAK_SPEED;
            if (peaks[i] < height[i])
                peaks[i] = height[i];
            if (peaks[i] < 0)
                peaks[i] = 0;
        }
        if (height[i] <= prev[i] - BAR_DECREASE_SPEED)
        {
            height[i] = prev[i];
            height[i] -= BAR_DECREASE_SPEED;
        }
        prev[i] = height[i];
    }
}

void Visualizer::draw_spectrum(Draw &d, const Rect &r, bool eighty, const VisColors &c) noexcept
{
    int nb = eighty ? 80 : 20;
    int height[80];
    bands(nb, eighty ? kXscale2 : kXscale1, height, eighty ? peaks80_ : peaks20_,
          eighty ? prev80_ : prev20_);
    int *peaks = eighty ? peaks80_ : peaks20_;
    int band_w = r.w / nb;
    int start = r.x + (r.w - band_w * nb) / 2;
    int gap = eighty ? 2 : 4;
    for (int i = 0; i < nb; ++i)
    {
        int h = height[i] * r.h / kVlcHeight;
        if (h > r.h)
            h = r.h;
        int x = start + band_w * i;
        // VLC draws a gradient that heats up with height; segmented LED look.
        for (int y = 0; y < h; y += 4)
        {
            int t = y * 256 / (r.h > 0 ? r.h : 1);
            d.fill(Rect{x, r.y + r.h - y - 3, band_w - gap, 3}, mix(c.bar_low, c.bar_high, t));
        }
        int ph = peaks[i] * r.h / kVlcHeight;
        if (ph > 0)
        {
            if (ph >= r.h)
                ph = r.h - 2;
            d.fill(Rect{x, r.y + r.h - ph - 3, band_w - gap, 3}, c.peak);
        }
    }
}

void Visualizer::draw_scope(Draw &d, const Rect &r, const VisColors &c) noexcept
{
    // VLC scope: left channel around 1/4 height, right around 3/4.
    int n = r.w < 1024 ? r.w : 1024;
    for (int ch = 0; ch < 2; ++ch)
    {
        int mid = r.y + r.h * (ch * 2 + 1) / 4;
        float px = 0, py = 0;
        for (int i = 0; i < n; ++i)
        {
            int idx = i * 1024 / n;
            int v = samples_[idx * 2 + ch];
            float x = static_cast<float>(r.x + i * r.w / n);
            float y = static_cast<float>(mid) - static_cast<float>(v) * static_cast<float>(r.h) / 2.f / 32768.f * 0.9f;
            if (i)
                d.line(px, py, x, y, 2.2f, ch ? c.scope_r : c.scope_l);
            px = x;
            py = y;
        }
    }
}

void Visualizer::draw_vumeter(Draw &d, const Rect &r, const VisColors &c) noexcept
{
    // VLC vuMeter: peak * 256, capped at 200*pi/2, needles fall 6 units/frame.
    float val[2] = {0, 0};
    for (int i = 0; i < 1024; ++i)
        for (int ch = 0; ch < 2; ++ch)
        {
            float s = mabs(static_cast<float>(samples_[i * 2 + ch])) / 32768.f * 256.f;
            if (s > val[ch])
                val[ch] = s;
        }
    for (int ch = 0; ch < 2; ++ch)
    {
        if (val[ch] > 200.f * kPi / 2.f)
            val[ch] = 200.f * kPi / 2.f;
        if (val[ch] > vu_[ch] - 6.f)
            vu_[ch] = val[ch];
        else
            vu_[ch] -= 6.f;
    }
    float scale = static_cast<float>(r.h) / 200.f;
    if (scale > static_cast<float>(r.w) / 520.f)
        scale = static_cast<float>(r.w) / 520.f;
    float cx0 = static_cast<float>(r.x) + static_cast<float>(r.w) / 2.f - 120.f * scale;
    float base_y = static_cast<float>(r.y + r.h) - 20.f * scale;
    for (int j = 0; j < 2; ++j)
    {
        float cx = cx0 + 240.f * scale * static_cast<float>(j);
        // Scale arc with VLC's colour gradation toward the red zone.
        float teta_grad = GRAD_ANGLE_MIN;
        int k = 0;
        for (float teta = -kPi / 4; teta <= kPi / 4; teta += 0.01f)
        {
            if (teta >= teta_grad + GRAD_INCR && teta_grad <= GRAD_ANGLE_MAX)
            {
                teta_grad += GRAD_INCR;
                k += 5;
            }
            std::uint32_t col = mix(c.bar_low, c.bar_high, k > 256 ? 256 : k * 2);
            float x0 = cx + 140.f * scale * msin(teta), y0 = base_y - 140.f * scale * mcos(teta);
            float x1 = cx + 150.f * scale * msin(teta), y1 = base_y - 150.f * scale * mcos(teta);
            d.line(x0, y0, x1, y1, 2.5f, col);
        }
        float teta = vu_[j] / 200.f - kPi / 4;
        d.line(cx, base_y, cx + 150.f * scale * msin(teta), base_y - 150.f * scale * mcos(teta),
               3.f, c.needle);
        d.disc(static_cast<int>(cx), static_cast<int>(base_y), static_cast<int>(10 * scale + 2), c.peak);
    }
}

void Visualizer::draw_spectrometer(Draw &d, const Rect &r, const VisColors &c) noexcept
{
    // VLC spectrometer (spect-radius 42, 80 bands, base circle) - drawn radially.
    int height[80];
    int prev[80];
    for (int i = 0; i < 80; ++i)
        prev[i] = 0;
    bands(80, kXscale2, height, peaks_sp_, prev);
    float cx = static_cast<float>(r.x + r.w / 2);
    float cy = static_cast<float>(r.y + r.h / 2);
    float rad = static_cast<float>(r.h < r.w ? r.h : r.w) * 0.16f;
    float maxlen = static_cast<float>(r.h < r.w ? r.h : r.w) * 0.5f - rad - 6.f;
    d.ring(static_cast<int>(cx), static_cast<int>(cy), static_cast<int>(rad), 3, c.peak);
    for (int i = 0; i < 80; ++i)
    {
        for (int side = 0; side < 2; ++side)
        {
            float a = (static_cast<float>(i) / 80.f) * kPi * (side ? -1.f : 1.f) - kPi / 2.f;
            float len = static_cast<float>(height[i]) / kVlcHeight * maxlen;
            float x0 = cx + rad * mcos(a), y0 = cy + rad * msin(a);
            float x1 = cx + (rad + len) * mcos(a), y1 = cy + (rad + len) * msin(a);
            std::uint32_t col = mix(c.bar_low, c.bar_high, height[i] * 256 / kVlcHeight);
            d.line(x0, y0, x1, y1, 3.f, col);
            float pl = static_cast<float>(peaks_sp_[i]) / kVlcHeight * maxlen;
            d.disc(static_cast<int>(cx + (rad + pl + 4) * mcos(a)),
                   static_cast<int>(cy + (rad + pl + 4) * msin(a)), 2, c.peak);
        }
    }
}

void Visualizer::draw(Draw &d, const Rect &r, int mode, const VisColors &c) noexcept
{
    Rect old = d.clip();
    d.set_clip(r);
    switch (mode)
    {
    case VIS_SPECTRUM:
        draw_spectrum(d, r, false, c);
        break;
    case VIS_SPECTRUM80:
        draw_spectrum(d, r, true, c);
        break;
    case VIS_SCOPE:
        draw_scope(d, r, c);
        break;
    case VIS_VUMETER:
        draw_vumeter(d, r, c);
        break;
    case VIS_SPECTROMETER:
        draw_spectrometer(d, r, c);
        break;
    default:
        break;
    }
    d.set_clip(old);
}

} // namespace rps
