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
#include <algorithm>

namespace CompressorMath
{
    // Convert attack/release time in ms to a one-pole coefficient
    // coeff = exp(-1 / (time_seconds * sampleRate))
    inline float timeToCoeff (float timeMs, double sampleRate)
    {
        if (timeMs <= 0.0f)
            return 0.0f;
        return std::exp (-1.0f / (float) (timeMs * 0.001 * sampleRate));
    }

    // Convert ms to samples
    inline int msToSamples (float ms, double sampleRate)
    {
        return (int) std::round (ms * 0.001 * sampleRate);
    }

    // Soft-knee gain computation (downward compression)
    // Returns gain reduction in dB (negative value) for a given input level (dB)
    inline float computeGainReduction (float inputDB, float threshold, float ratio,
                                       float kneeWidth, float range)
    {
        float halfKnee = kneeWidth * 0.5f;

        float gainReductionDB;

        if (inputDB <= threshold - halfKnee)
        {
            // Below knee: no compression
            gainReductionDB = 0.0f;
        }
        else if (inputDB >= threshold + halfKnee)
        {
            // Above knee: full compression
            float excess = inputDB - threshold;
            gainReductionDB = excess * (1.0f - 1.0f / ratio);
        }
        else
        {
            // In knee: quadratic transition
            float x = inputDB - threshold + halfKnee;
            gainReductionDB = (1.0f - 1.0f / ratio) * x * x / (2.0f * kneeWidth);
        }

        // Apply range limit
        gainReductionDB = std::min (gainReductionDB, range);

        return -gainReductionDB;
    }

    // Upward compression: boosts signals below threshold
    // Returns gain boost in dB (positive value) for a given input level (dB)
    inline float computeUpwardGain (float inputDB, float threshold, float ratio,
                                     float kneeWidth, float range)
    {
        float halfKnee = kneeWidth * 0.5f;

        float boostDB;

        if (inputDB >= threshold + halfKnee)
        {
            // Above knee: no upward compression
            boostDB = 0.0f;
        }
        else if (inputDB <= threshold - halfKnee)
        {
            // Below knee: full upward compression
            float deficit = threshold - inputDB;
            boostDB = deficit * (1.0f - 1.0f / ratio);
        }
        else
        {
            // In knee: quadratic transition
            float x = threshold + halfKnee - inputDB;
            boostDB = (1.0f - 1.0f / ratio) * x * x / (2.0f * kneeWidth);
        }

        // Apply range limit (max boost)
        boostDB = std::min (boostDB, range);

        return boostDB;
    }

    // TTM lifts every band on its own, so an empty band would bring up hiss:
    // the boost stops at 30 dB and fades out between -60 and -80 dB.
    inline float limitTTMBoost (float boostDB, float inputDB)
    {
        const float open = std::clamp ((inputDB + 80.0f) / 20.0f, 0.0f, 1.0f);
        return std::min (boostDB, 30.0f) * open;
    }
}
