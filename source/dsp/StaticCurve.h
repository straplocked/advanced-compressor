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

#include "CompressorStyle.h"
#include "GainComputer.h"
#include <algorithm>

// Single source of truth for the static transfer curve, including each
// style's knee offset / ratio scale / variable ratio / upward behaviour.
// Used by the DSP (CompressorEngine) and by the knee display, so what is
// drawn is what the gain computer does.
namespace StaticCurve
{
    inline float effectiveRatio (float ratio, int style)
    {
        // Style scaling must never turn a compressor into an expander.
        return std::max (1.0f, ratio * getStyleBehavior (static_cast<CompressorStyle> (style)).ratioScale);
    }

    inline float effectiveKnee (float knee, int style)
    {
        return std::max (0.0f, knee + getStyleBehavior (static_cast<CompressorStyle> (style)).kneeOffset);
    }

    // Static gain change in dB for a steady input level (negative = reduction).
    inline float gainDB (float inputDB, float threshold, float ratio, float knee, float range, int style,
                         bool trueRatio = false)
    {
        const auto behavior = getStyleBehavior (static_cast<CompressorStyle> (style));
        const float r = effectiveRatio (ratio, style);
        const float k = effectiveKnee (knee, style);

        GainComputer gc;
        gc.setParameters (threshold, r, k, range);
        gc.setVariableRatio (behavior.variableRatio);

        if (behavior.ttm)
        {
            GainComputer up;
            up.setParameters (threshold, r, k, range);
            up.setUpwardMode (true);
            return gc.computeGainReduction (inputDB)
                 + CompressorMath::limitTTMBoost (up.computeGainReduction (inputDB), inputDB);
        }

        gc.setUpwardMode (behavior.upward);

        if (usesFeedback (static_cast<CompressorStyle> (style), trueRatio))
        {
            // Feedback topology: the detector sees the output, so the steady
            // state satisfies out = in + g(out). Solve by bisection
            // (out - g(out) is monotonic). Note the effective ratio of this
            // topology is at most 2:1, which True Ratio lifts -- see docs/dsp.md.
            float lo = inputDB - range - 1.0f, hi = inputDB;
            for (int i = 0; i < 40; ++i)
            {
                const float mid = 0.5f * (lo + hi);
                if (mid - gc.computeGainReduction (mid) > inputDB)
                    hi = mid;
                else
                    lo = mid;
            }
            return 0.5f * (lo + hi) - inputDB;
        }

        return gc.computeGainReduction (inputDB);
    }
}
