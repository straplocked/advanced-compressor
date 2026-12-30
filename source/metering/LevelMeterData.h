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

#include <juce_audio_basics/juce_audio_basics.h>
#include <pfs_core/pfs_core.h>
#include "../utils/Constants.h"
#include "LoudnessMeter.h"
#include <array>
#include <atomic>

struct MeterFrame
{
    float inputL = Constants::kMeterSilenceDB;
    float inputR = Constants::kMeterSilenceDB;
    float outputL = Constants::kMeterSilenceDB;
    float outputR = Constants::kMeterSilenceDB;
    float grL = 0.0f;
    float grR = 0.0f;
    float momentaryLUFS = -100.0f;
    float shortTermLUFS = -100.0f;
    float integratedLUFS = -100.0f;
};

class LevelMeterData
{
public:
    LevelMeterData() = default;

    void prepare (double sampleRate);
    void reset();

    void pushInputLevel (const juce::AudioBuffer<float>& buffer);
    void pushOutputLevel (const juce::AudioBuffer<float>& buffer);
    void pushGainReduction (float grL, float grR);
    /** The deepest of both channels in the last block, in dB (<= 0). Any thread. */
    float getReduction() const { return reduction.load (std::memory_order_relaxed); }

    pfs::TripleBuffer<MeterFrame>& getBuffer() { return meterBuffer; }

private:
    void publishFrame();
    float computePeakDB (const float* data, int numSamples) const;

    pfs::TripleBuffer<MeterFrame> meterBuffer;
    MeterFrame currentFrame;
    LoudnessMeter loudnessMeter;
    double currentSampleRate = 44100.0;

    std::atomic<float> reduction { 0.0f };
};
