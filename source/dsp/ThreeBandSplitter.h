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

#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

// Two-pole state variable filter that gives low, band and high pass at once.
struct CrossoverFilter
{
    void set (double sampleRate, double hz)
    {
        g = std::tan (juce::MathConstants<double>::pi * std::min (hz / sampleRate, 0.49));
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() { s1 = s2 = 0.0; }

    struct Split { double low, high; };

    Split process (double x)
    {
        const double v3 = x - s2;
        const double band = a1 * s1 + a2 * v3;
        const double low = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * band - s1;
        s2 = 2.0 * low - s2;
        lastBand = band;
        return { low, x - k * band - low };
    }

    double allPass (double x)
    {
        process (x);
        return x - 2.0 * k * lastBand;
    }

    static constexpr double k = 1.4142135623730951;     // Butterworth
    double g = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0, s1 = 0.0, s2 = 0.0, lastBand = 0.0;
};

// Splits one channel in three bands (Linkwitz-Riley, 24 dB/oct). The bands add
// up to the input with some phase rotation and no change in level.
class ThreeBandSplitter
{
public:
    static constexpr int kNumBands = 3;
    static constexpr double kLowHz = 90.0, kHighHz = 2500.0;

    void prepare (double sampleRate)
    {
        for (auto* f : { &low1, &low2, &low3, &lowPhase })  f->set (sampleRate, f == &lowPhase ? kHighHz : kLowHz);
        for (auto* f : { &high1, &high2, &high3 })          f->set (sampleRate, kHighHz);
        reset();
    }

    void reset()
    {
        for (auto* f : { &low1, &low2, &low3, &lowPhase, &high1, &high2, &high3 })
            f->reset();
    }

    std::array<float, kNumBands> process (float input)
    {
        const auto a = low1.process (input);
        const double low = lowPhase.allPass (low2.process (a.low).low);
        const auto b = high1.process (low3.process (a.high).high);
        return { (float) low, (float) high2.process (b.low).low, (float) high3.process (b.high).high };
    }

private:
    CrossoverFilter low1, low2, low3, lowPhase, high1, high2, high3;
};

// The phase rotation of the splitter without the split, for the dry signal, so
// that mixing it with the three bands does not comb.
class ThreeBandPhase
{
public:
    void prepare (double sampleRate)
    {
        low.set (sampleRate, ThreeBandSplitter::kLowHz);
        high.set (sampleRate, ThreeBandSplitter::kHighHz);
        reset();
    }

    void reset() { low.reset(); high.reset(); }
    float process (float x) { return (float) high.allPass (low.allPass (x)); }

private:
    CrossoverFilter low, high;
};
