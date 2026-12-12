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

#include "../utils/CompressorMath.h"
#include <algorithm>

// Static (program-independent) auto makeup gain, as in FabFilter Pro-C.
// The makeup is derived from the transfer curve only, so it never "undoes"
// the compression over time the way a level-following makeup does.
// Makeup = half of the static gain reduction a 0 dBFS signal would receive,
// limited by Range and by kMaxMakeupDB.
namespace AutoGainComputer
{
    constexpr float kReferenceLevelDB = 0.0f;
    constexpr float kCompensationAmount = 0.5f;
    constexpr float kMaxMakeupDB = 24.0f;

    inline float computeMakeupDB (float threshold, float ratio, float knee, float range)
    {
        float gr = CompressorMath::computeGainReduction (kReferenceLevelDB, threshold,
                                                         std::max (ratio, 1.0f), knee, range);
        return std::clamp (-gr * kCompensationAmount, 0.0f, kMaxMakeupDB);
    }
}
