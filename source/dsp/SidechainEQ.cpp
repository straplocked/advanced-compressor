/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "SidechainEQ.h"
#include <algorithm>
#include <complex>

namespace
{
    // Butterworth Q of the cascaded sections of a cut, least resonant first
    constexpr double kButterworth2[]  = { 0.7071 };
    constexpr double kButterworth4[]  = { 0.5412, 1.3066 };
    constexpr double kButterworth8[]  = { 0.5098, 0.6013, 0.8999, 2.5629 };
    constexpr double kButterworth16[] = { 0.5024, 0.5224, 0.5669, 0.6468, 0.7845, 1.0353, 1.6056, 5.1258 };

    /** 14th-order elliptic low pass, 0.02 dB ripple, 100 dB rejection:
        pole frequency, pole Q, zero frequency (passband edge = 1). The same
        filter as the brickwall of Advanced EQ. */
    constexpr double kBrickwall[][3] = {
        { 0.4060557187,  0.5614678135, 6.6847495897 },
        { 0.5869264036,  1.0057908111, 2.3740613607 },
        { 0.7636207418,  1.9221142797, 1.5931499816 },
        { 0.8839210094,  3.6716063500, 1.3088637106 },
        { 0.9549739777,  7.1463392644, 1.1834023565 },
        { 0.9927288599, 15.1687877010, 1.1255565623 },
        { 1.0088134763, 51.7994960343, 1.1024669654 },
    };

    double warp (double sampleRate, double hz)
    {
        return std::tan (juce::MathConstants<double>::pi * std::clamp (hz, 10.0, sampleRate * 0.49) / sampleRate);
    }
}

void SidechainEQ::Section::set (double sampleRate, double hz, double damping, double lp, double bp, double hp)
{
    onePole = false;
    g = warp (sampleRate, hz);
    k = damping;
    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    n0 = lp; n1 = bp; n2 = hp;
    m0 = n2;
    m1 = n1 - k * n2;
    m2 = n0 - n2;
}

void SidechainEQ::Section::setOnePole (double sampleRate, double hz, bool highPass)
{
    onePole = true;
    g = warp (sampleRate, hz);
    n0 = highPass ? 0.0 : 1.0;
    n1 = 0.0;
    n2 = highPass ? 1.0 : 0.0;
}

double SidechainEQ::Section::process (double x, size_t channel)
{
    double& z1 = s1[channel];
    double& z2 = s2[channel];
    if (onePole)
    {
        const double v = (x - z1) * g / (1.0 + g);
        const double lp = v + z1;
        z1 = lp + v;
        return n2 * (x - lp) + n0 * lp;
    }
    const double v3 = x - z2;
    const double v1 = a1 * z1 + a2 * v3;
    const double v2 = z2 + a2 * z1 + a3 * v3;
    z1 = 2.0 * v1 - z1;
    z2 = 2.0 * v2 - z2;
    return m0 * x + m1 * v1 + m2 * v2;
}

double SidechainEQ::Section::magnitude (double sampleRate, double hz) const
{
    // The bilinear transform maps the frequency to s = j * tan (pi f / fs) / g
    const std::complex<double> s (0.0, std::tan (juce::MathConstants<double>::pi * std::min (hz / sampleRate, 0.4999)) / g);
    if (onePole)
        return std::abs ((n2 * s + n0) / (s + 1.0));
    return std::abs ((n2 * s * s + n1 * s + n0) / (s * s + k * s + 1.0));
}

double SidechainEQ::Band::process (double x, size_t channel)
{
    for (int i = 0; i < numSections; ++i)
        x = sections[(size_t) i].process (x, channel);
    return x * gain;
}

void SidechainEQ::prepare (double sampleRate)
{
    currentSampleRate = sampleRate;
    for (auto& band : bands)
        configure (band);
    reset();
}

void SidechainEQ::reset()
{
    for (auto& band : bands)
        for (auto& section : band.sections)
            section.reset();
}

void SidechainEQ::setBand (int index, const SidechainBand& settings)
{
    auto& band = bands[(size_t) index];
    if (band.configured && band.settings == settings)
        return;

    // A band that was off holds whatever it last filtered
    const bool restart = ! band.settings.isActive() || band.settings.channel != settings.channel;
    const int previousSections = band.numSections;
    band.settings = settings;
    configure (band);
    for (int i = restart ? 0 : previousSections; i < band.numSections; ++i)
        band.sections[(size_t) i].reset();
    updateActive();
}

void SidechainEQ::updateActive()
{
    numActive = 0;
    for (int i = 0; i < kNumBands; ++i)
        if (bands[(size_t) i].settings.isActive())
            active[(size_t) numActive++] = i;
}

void SidechainEQ::configure (Band& band)
{
    const auto& b = band.settings;
    const double sr = currentSampleRate, freq = b.freq, q = std::max (0.1, (double) b.q);
    const double A = std::pow (10.0, b.gain / 40.0);
    band.configured = true;
    band.gain = 1.0;
    band.numSections = 1;
    auto& first = band.sections[0];

    auto cut = [&] (bool highPass)
    {
        const double* qs = nullptr;
        switch (b.slope)
        {
            case 0:
                first.setOnePole (sr, freq, highPass);
                return;
            case 2:  qs = kButterworth4;  band.numSections = 2; break;
            case 3:  qs = kButterworth8;  band.numSections = 4; break;
            case 4:  qs = kButterworth16; band.numSections = 8; break;
            default: qs = kButterworth2;  break;
        }
        for (int i = 0; i < band.numSections; ++i)
        {
            const double resonance = i == band.numSections - 1 ? q : 1.0;
            band.sections[(size_t) i].set (sr, freq, 1.0 / (qs[i] * resonance), highPass ? 0.0 : 1.0, 0.0, highPass ? 1.0 : 0.0);
        }
    };

    auto brickwall = [&] (bool highPass)
    {
        band.numSections = (int) std::size (kBrickwall);
        for (int i = 0; i < band.numSections; ++i)
        {
            const auto& [poleFreq, poleQ, zeroFreq] = kBrickwall[i];
            const double zero = (poleFreq / zeroFreq) * (poleFreq / zeroFreq);
            band.sections[(size_t) i].set (sr, highPass ? freq / poleFreq : freq * poleFreq, 1.0 / poleQ,
                                           highPass ? zero : 1.0, 0.0, highPass ? 1.0 : zero);
        }
    };

    switch (b.shape)
    {
        case SidechainBand::LowShelf:   first.set (sr, freq, 1.0 / q, A * A, A / q, 1.0); break;
        case SidechainBand::HighShelf:  first.set (sr, freq, 1.0 / q, 1.0, A / q, A * A); break;
        case SidechainBand::TiltShelf:  first.set (sr, freq, 1.0 / q, 1.0, A / q, A * A); band.gain = 1.0 / A; break;
        case SidechainBand::LowCut:     cut (true); break;
        case SidechainBand::HighCut:    cut (false); break;
        case SidechainBand::Notch:      first.set (sr, freq, 1.0 / q, 1.0, 0.0, 1.0); break;
        case SidechainBand::BandPass:   first.set (sr, freq, 1.0 / q, 0.0, 1.0 / q, 0.0); break;
        case SidechainBand::AllPass:    first.set (sr, freq, 1.0 / q, 1.0, -1.0 / q, 1.0); break;
        case SidechainBand::BrickwallLowCut:  brickwall (true); break;
        case SidechainBand::BrickwallHighCut: brickwall (false); break;
        case SidechainBand::Bell:
        default:                        first.set (sr, freq, 1.0 / (q * A), 1.0, A / q, 1.0); break;
    }
}

void SidechainEQ::processStereo (float& left, float& right)
{
    if (numActive == 0)
        return;
    double l = left, r = right;
    for (int i = 0; i < numActive; ++i)
    {
        auto& band = bands[(size_t) active[(size_t) i]];
        switch (band.settings.channel)
        {
            case SidechainBand::Left:   l = band.process (l, 0); break;
            case SidechainBand::Right:  r = band.process (r, 1); break;
            case SidechainBand::Mid:
            case SidechainBand::Side:
            {
                double mid = 0.5 * (l + r), side = 0.5 * (l - r);
                if (band.settings.channel == SidechainBand::Mid)
                    mid = band.process (mid, 0);
                else
                    side = band.process (side, 1);
                l = mid + side;
                r = mid - side;
                break;
            }
            default:
                l = band.process (l, 0);
                r = band.process (r, 1);
                break;
        }
    }
    left = (float) l;
    right = (float) r;
}

float SidechainEQ::processMono (float input)
{
    // A mono signal is all left and all mid: right and side bands have nothing to do
    double x = input;
    for (int i = 0; i < numActive; ++i)
    {
        auto& band = bands[(size_t) active[(size_t) i]];
        if (band.settings.channel != SidechainBand::Right && band.settings.channel != SidechainBand::Side)
            x = band.process (x, 0);
    }
    return (float) x;
}

double SidechainEQ::getBandMagnitude (int index, double freq) const
{
    const auto& band = bands[(size_t) index];
    if (! band.settings.isActive())
        return 0.0;
    double magnitude = band.gain;
    for (int i = 0; i < band.numSections; ++i)
        magnitude *= band.sections[(size_t) i].magnitude (currentSampleRate, freq);
    return 20.0 * std::log10 (std::max (magnitude, 1.0e-10));
}
