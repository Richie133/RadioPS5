/*
 * RadioPS5 - audio visualizations ported from VLC's "visual" module
 * (modules/visualization/visual: fft.c + effects.c - spectrum, scope,
 * vuMeter, spectrometer), redrawn for the RGB back buffer.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>

#include "gfx.hpp"

namespace rps
{

enum VisMode : int
{
    VIS_SPECTRUM = 0, // VLC "spectrum" 20 bands with peaks
    VIS_SPECTRUM80,   // VLC "spectrum" with visual-80-bands
    VIS_SCOPE,        // VLC "scope"
    VIS_VUMETER,      // VLC "vuMeter"
    VIS_SPECTROMETER, // VLC "spectrometer" (radial)
    VIS_COUNT
};

const char *vis_name(int mode) noexcept;

struct VisColors
{
    std::uint32_t bar_low;
    std::uint32_t bar_high;
    std::uint32_t peak;
    std::uint32_t scope_l;
    std::uint32_t scope_r;
    std::uint32_t needle;
};

class Visualizer
{
  public:
    Visualizer() noexcept;
    // Feeds the newest 1024 interleaved stereo frames; runs the FFT.
    void update(const std::int16_t *stereo) noexcept;
    void draw(Draw &d, const Rect &r, int mode, const VisColors &c) noexcept;

  private:
    void bands(int nb, const int *xscale, int *height, int *peaks, int *prev) noexcept;
    void draw_spectrum(Draw &d, const Rect &r, bool eighty, const VisColors &c) noexcept;
    void draw_scope(Draw &d, const Rect &r, const VisColors &c) noexcept;
    void draw_vumeter(Draw &d, const Rect &r, const VisColors &c) noexcept;
    void draw_spectrometer(Draw &d, const Rect &r, const VisColors &c) noexcept;

    std::int16_t samples_[1024 * 2];
    std::uint16_t dest_[512];
    // VLC-style persistent state.
    int peaks20_[80] = {}, prev20_[80] = {};
    int peaks80_[80] = {}, prev80_[80] = {};
    int peaks_sp_[80] = {};
    float vu_[2] = {0.f, 0.f};
};

} // namespace rps
