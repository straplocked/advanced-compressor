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

#include "LevelDetector.h"
#include "../utils/CompressorMath.h"

void LevelDetector::prepare (double sampleRate)
{
    currentSampleRate = sampleRate;
    reset();
    setRMSWindowMs (rmsWindowMs);
}

void LevelDetector::reset()
{
    peakLevel = 0.0f;
    rmsSquared = 0.0f;
}

void LevelDetector::setMode (bool usePeak, bool useRMS)
{
    peak = usePeak;
    rms = useRMS;
}

void LevelDetector::setRMSWindowMs (float ms)
{
    rmsWindowMs = ms;
    rmsCoeff = CompressorMath::timeToCoeff (ms, currentSampleRate);
}

float LevelDetector::processSample (float input)
{
    float absSample = std::abs (input);

    float level = 0.0f;

    if (peak && !rms)
    {
        // Pure peak detection: instantaneous |x|. Ballistics belong to the
        // envelope follower; the old fixed 0.9999/sample decay (~38 dB/s at
        // 44.1 kHz, sample-rate dependent) overrode short release settings.
        peakLevel = absSample;
        level = peakLevel;
    }
    else if (rms && !peak)
    {
        // Pure RMS detection
        float sq = input * input;
        rmsSquared = rmsCoeff * rmsSquared + (1.0f - rmsCoeff) * sq;
        level = std::sqrt (rmsSquared);
    }
    else
    {
        // Combined peak+RMS (take max)
        peakLevel = absSample;
        float sq = input * input;
        rmsSquared = rmsCoeff * rmsSquared + (1.0f - rmsCoeff) * sq;
        float rmsLevel = std::sqrt (rmsSquared);
        level = std::max (peakLevel, rmsLevel);
    }

    return MathUtils::gainToDb (level);
}
