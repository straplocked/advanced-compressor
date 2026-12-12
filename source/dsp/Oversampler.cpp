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

#include "Oversampler.h"
#include <cmath>

void Oversampler::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    baseSampleRate = sampleRate;
    maxLatency = 0;

    for (int idx = 1; idx <= kMaxFactorIndex; ++idx)
    {
        auto os = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) juce::jmax (1, numChannels), (size_t) idx,
            juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
            true, true);   // max quality, integer latency
        os->initProcessing ((size_t) juce::jmax (1, maxBlockSize));
        maxLatency = juce::jmax (maxLatency, (int) std::lround (os->getLatencyInSamples()));
        stages[(size_t) idx] = std::move (os);
    }

    factor = 1 << factorIndex;
}

void Oversampler::reset()
{
    for (auto& s : stages)
        if (s != nullptr)
            s->reset();
}

void Oversampler::setFactor (int idx)
{
    idx = juce::jlimit (0, kMaxFactorIndex, idx);
    if (idx == factorIndex)
        return;

    factorIndex = idx;
    factor = 1 << idx;

    // Start the newly selected filters from silence rather than stale history.
    if (stages[(size_t) idx] != nullptr)
        stages[(size_t) idx]->reset();
}

juce::dsp::AudioBlock<float> Oversampler::upsample (const juce::dsp::AudioBlock<float>& block)
{
    auto* os = stages[(size_t) factorIndex].get();
    if (factorIndex == 0 || os == nullptr)
        return block;

    return os->processSamplesUp (block);
}

void Oversampler::downsample (juce::dsp::AudioBlock<float>& block)
{
    auto* os = stages[(size_t) factorIndex].get();
    if (factorIndex == 0 || os == nullptr)
        return;

    os->processSamplesDown (block);
}

int Oversampler::getLatencySamples() const
{
    auto* os = stages[(size_t) factorIndex].get();
    if (factorIndex == 0 || os == nullptr)
        return 0;
    return (int) std::lround (os->getLatencyInSamples());
}
