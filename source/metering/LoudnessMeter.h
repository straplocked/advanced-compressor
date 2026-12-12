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

#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdint>

// EBU R128 / ITU-R BS.1770-4 loudness meter: Momentary (400 ms), Short-term
// (3 s) and gated Integrated loudness in LUFS.
//
// Signal chain: K-weighting (shelf + HP) -> mean square -> gating -> LUFS.
//
// Real-time design: K-weighted power is accumulated into 100 ms hops (the
// 75 % overlap step of BS.1770 gating blocks). Momentary is the last 4 hops,
// short-term the last 30; both update every hop (10 Hz, as R128 requires).
// Integrated gating uses a fixed histogram of block loudness (0.05 LU bins,
// with exact power sums per bin), so memory is constant, nothing allocates
// after prepare(), and the cost per sample is O(1).
class LoudnessMeter
{
public:
    LoudnessMeter() = default;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        channels = numChannels;
        computeKWeightCoefficients();
        hopSamples = std::max (1, (int) std::lround (0.1 * sr));
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            shelfState[ch] = {};
            hpState[ch] = {};
        }
        hopSums.fill (0.0);
        hopWritePos = 0;
        hopsWritten = 0;
        currentHopSum = 0.0;
        currentHopCount = 0;

        histCount.fill (0);
        histPower.fill (0.0);
        gatedTotalPower = 0.0;
        gatedTotalCount = 0;

        momentaryLUFS = -100.0;
        shortTermLUFS = -100.0;
        integratedLUFS = -100.0;
    }

    void pushBlock (const float* const* channelData, int numChannels, int numSamples)
    {
        const int ch = std::min (numChannels, 2);
        if (ch <= 0)
            return;

        for (int i = 0; i < numSamples; ++i)
        {
            double power = 0.0;
            for (int c = 0; c < ch; ++c)
            {
                const double filtered = applyKWeighting ((double) channelData[c][i], c);
                power += filtered * filtered;
            }
            if (ch == 1)
                power *= 2.0;   // mono duplicated to both channels

            currentHopSum += power;
            if (++currentHopCount >= hopSamples)
                finishHop();
        }
    }

    double getMomentaryLUFS() const { return momentaryLUFS; }
    double getShortTermLUFS() const { return shortTermLUFS; }
    double getIntegratedLUFS() const { return integratedLUFS; }

private:
    static constexpr int kMomentaryHops = 4;    // 400 ms
    static constexpr int kShortTermHops = 30;   // 3 s
    static constexpr double kHistMinLUFS = -70.0;   // absolute gate
    static constexpr double kHistMaxLUFS = 10.0;
    static constexpr double kHistStepLU = 0.05;
    static constexpr int kHistBins = (int) ((kHistMaxLUFS - kHistMinLUFS) / kHistStepLU) + 1;

    static double powerToLUFS (double meanPower)
    {
        return meanPower > 1.0e-20 ? -0.691 + 10.0 * std::log10 (meanPower) : -100.0;
    }

    double windowMeanPower (int hops) const
    {
        double sum = 0.0;
        for (int h = 1; h <= hops; ++h)
            sum += hopSums[(size_t) ((hopWritePos - h + kShortTermHops) % kShortTermHops)];
        return sum / ((double) hops * hopSamples);
    }

    void finishHop()
    {
        hopSums[(size_t) hopWritePos] = currentHopSum;
        hopWritePos = (hopWritePos + 1) % kShortTermHops;
        if (hopsWritten < kShortTermHops)
            ++hopsWritten;
        currentHopSum = 0.0;
        currentHopCount = 0;

        if (hopsWritten >= kMomentaryHops)
        {
            const double blockPower = windowMeanPower (kMomentaryHops);
            momentaryLUFS = powerToLUFS (blockPower);
            addGatingBlock (blockPower, momentaryLUFS);
        }
        if (hopsWritten >= kShortTermHops)
            shortTermLUFS = powerToLUFS (windowMeanPower (kShortTermHops));
    }

    // BS.1770-4 gating: absolute gate at -70 LUFS, relative gate 10 LU below
    // the loudness of the absolute-gated blocks.
    void addGatingBlock (double blockPower, double blockLUFS)
    {
        if (blockLUFS <= kHistMinLUFS)
            return;

        const int bin = std::clamp ((int) ((blockLUFS - kHistMinLUFS) / kHistStepLU), 0, kHistBins - 1);
        ++histCount[(size_t) bin];
        histPower[(size_t) bin] += blockPower;
        gatedTotalPower += blockPower;
        ++gatedTotalCount;

        const double relativeGate = powerToLUFS (gatedTotalPower / (double) gatedTotalCount) - 10.0;
        const int firstBin = std::clamp ((int) std::ceil ((relativeGate - kHistMinLUFS) / kHistStepLU), 0, kHistBins);

        double sum = 0.0;
        std::uint64_t count = 0;
        for (int b = firstBin; b < kHistBins; ++b)
        {
            sum += histPower[(size_t) b];
            count += histCount[(size_t) b];
        }
        integratedLUFS = count > 0 ? powerToLUFS (sum / (double) count) : -100.0;
    }

    struct BiquadState
    {
        double x1 = 0.0, x2 = 0.0;
        double y1 = 0.0, y2 = 0.0;
    };

    struct BiquadCoeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
    };

    static double processBiquad (double input, BiquadState& state, const BiquadCoeffs& c)
    {
        const double output = c.b0 * input + c.b1 * state.x1 + c.b2 * state.x2
                            - c.a1 * state.y1 - c.a2 * state.y2;
        state.x2 = state.x1;
        state.x1 = input;
        state.y2 = state.y1;
        state.y1 = output;
        return output;
    }

    double applyKWeighting (double sample, int ch)
    {
        const double s1 = processBiquad (sample, shelfState[ch], shelfCoeffs);   // +4 dB high shelf
        return processBiquad (s1, hpState[ch], hpCoeffs);                         // ~38 Hz high-pass
    }

    void computeKWeightCoefficients()
    {
        // ITU-R BS.1770-4 pre-filter (high shelf) and RLB high-pass, derived
        // from their analog prototypes for any sample rate (same derivation
        // as libebur128). At 48 kHz this reproduces the coefficients printed
        // in the standard. (The previous RBJ-cookbook shelf read 0.25 LU low.)
        const double pi = 3.14159265358979323846;

        const double f0 = 1681.974450955533;
        const double G  = 3.999843853973347;   // dB
        const double Q  = 0.7071752369554196;
        const double K  = std::tan (pi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelfCoeffs.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelfCoeffs.b1 = 2.0 * (K * K - Vh) / a0;
        shelfCoeffs.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelfCoeffs.a1 = 2.0 * (K * K - 1.0) / a0;
        shelfCoeffs.a2 = (1.0 - K / Q + K * K) / a0;

        const double f1 = 38.13547087602444;
        const double Q1 = 0.5003270373238773;
        const double K1 = std::tan (pi * f1 / sr);
        const double a01 = 1.0 + K1 / Q1 + K1 * K1;
        hpCoeffs.b0 = 1.0;
        hpCoeffs.b1 = -2.0;
        hpCoeffs.b2 = 1.0;
        hpCoeffs.a1 = 2.0 * (K1 * K1 - 1.0) / a01;
        hpCoeffs.a2 = (1.0 - K1 / Q1 + K1 * K1) / a01;
    }

    double sr = 48000.0;
    int channels = 2;

    BiquadCoeffs shelfCoeffs, hpCoeffs;
    BiquadState shelfState[2], hpState[2];

    // 100 ms hop sums (sum of channel powers), ring of the last 3 s
    int hopSamples = 4800;
    std::array<double, kShortTermHops> hopSums {};
    int hopWritePos = 0;
    int hopsWritten = 0;
    double currentHopSum = 0.0;
    int currentHopCount = 0;

    // Integrated loudness: histogram of absolute-gated block loudness
    std::array<std::uint64_t, kHistBins> histCount {};
    std::array<double, kHistBins> histPower {};
    double gatedTotalPower = 0.0;
    std::uint64_t gatedTotalCount = 0;

    double momentaryLUFS = -100.0;
    double shortTermLUFS = -100.0;
    double integratedLUFS = -100.0;
};
