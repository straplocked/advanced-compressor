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
#include "Constants.h"

namespace MathUtils
{
    // exp2/log2 instead of pow(10, x)/log10: same accuracy (float), but glibc's
    // exp2f/log2f are table-based and several times cheaper than powf and the
    // log10f compat wrapper. Both run per sample at the oversampled rate.
    inline float dbToGain (float dB) { return std::exp2 (dB * 0.166096404744368f); }       // log2(10)/20
    inline float gainToDb (float gain) { return 6.020599913279624f * std::log2 (std::max (gain, 1e-10f)); }   // 20*log10(2)

    inline float frequencyToNormalized (float freq)
    {
        return std::log (freq / Constants::kMinFrequency)
             / std::log (Constants::kMaxFrequency / Constants::kMinFrequency);
    }

    inline float normalizedToFrequency (float normalized)
    {
        return Constants::kMinFrequency
             * std::pow (Constants::kMaxFrequency / Constants::kMinFrequency, normalized);
    }

    inline float frequencyToX (float freq, float width)
    {
        return frequencyToNormalized (freq) * width;
    }

    inline float xToFrequency (float x, float width)
    {
        return normalizedToFrequency (x / width);
    }

    inline float gainToY (float gainDB, float height, float minDB, float maxDB)
    {
        return height * (1.0f - (gainDB - minDB) / (maxDB - minDB));
    }

    inline float yToGain (float y, float height, float minDB, float maxDB)
    {
        return minDB + (1.0f - y / height) * (maxDB - minDB);
    }
}
