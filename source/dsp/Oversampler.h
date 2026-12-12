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

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>

// Wraps juce::dsp::Oversampling for factors 1x..32x.
// Every factor is built in prepare() so switching the factor from the audio
// thread never allocates. Linear-phase FIR half-band filters with integer
// latency are used so the oversampled wet path stays phase-aligned with the
// (latency-compensated) dry path for mix and delta.
class Oversampler
{
public:
    static constexpr int kMaxFactorIndex = 5;   // 32x

    Oversampler() = default;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    // 0=1x, 1=2x, 2=4x, 3=8x, 4=16x, 5=32x. Real-time safe.
    void setFactor (int factorIndex);

    // Returns the upsampled block (or a view of `block` at 1x).
    juce::dsp::AudioBlock<float> upsample (const juce::dsp::AudioBlock<float>& block);
    void downsample (juce::dsp::AudioBlock<float>& block);

    int getLatencySamples() const;
    int getMaxLatencySamples() const { return maxLatency; }
    double getUpsampledRate() const { return baseSampleRate * factor; }
    int getFactor() const { return factor; }
    int getFactorIndex() const { return factorIndex; }

private:
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, kMaxFactorIndex + 1> stages;
    int factor = 1;
    int factorIndex = 0;
    double baseSampleRate = 44100.0;
    int maxLatency = 0;
};
