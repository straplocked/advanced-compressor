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

// Auto threshold: makes the threshold independent of how loud the material
// comes in. It follows the long-term level of the trigger signal and scales the
// trigger to a fixed reference level, which is the same as moving the threshold
// along with the music. Quiet passages and gaps hardly count, so the threshold
// does not sink in a pause.
class AutoThreshold
{
public:
    static constexpr float kReferenceDB = -20.0f;   // level at which it changes nothing
    static constexpr float kMaxOffsetDB = 40.0f;
    static constexpr double kFollowSeconds = 3.0;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        decay = (float) std::exp (-1.0 / (0.05 * sampleRate));
        reset();
    }

    void reset()
    {
        envelope = 0.0f;
        averageDB = kReferenceDB;
        heardSeconds = 0.0;
        gain = 1.0f;
        step = 0.0f;
        counter = 0;
    }

    // Takes the peak of one sample over all channels, returns the gain for the
    // trigger signal. Runs per sample, so it does not depend on the buffer size.
    float processSample (float peak)
    {
        envelope = std::max (peak, envelope * decay);
        if (++counter >= kInterval)
        {
            counter = 0;
            update();
        }
        gain += step;
        return gain;
    }

    // How far the threshold has moved, in dB
    float getThresholdOffset() const { return heardSeconds > 0.0 ? offsetFor (averageDB) : 0.0f; }

private:
    static constexpr int kInterval = 32;

    static float offsetFor (float level) { return std::clamp (level - kReferenceDB, -kMaxOffsetDB, kMaxOffsetDB); }

    void update()
    {
        const float level = 20.0f * std::log10 (std::max (envelope, 1.0e-6f));
        if (level > -70.0f)
        {
            const double dt = kInterval / sampleRate;
            if (heardSeconds <= 0.0)
                averageDB = level;
            heardSeconds += dt;

            // Settles at once on the first notes, then slows down
            double seconds = std::clamp (heardSeconds, 0.05, kFollowSeconds);
            if (heardSeconds < 0.5 && level > averageDB)
                seconds = 0.005;        // playback often starts with a fade: do not take its start for the level
            if (level < averageDB - 30.0f)
                seconds = 10.0 * kFollowSeconds;
            averageDB += (level - averageDB) * (float) (1.0 - std::exp (-dt / seconds));
        }
        const float target = std::pow (10.0f, -getThresholdOffset() / 20.0f);
        step = (target - gain) / (float) kInterval;
    }

    double sampleRate = 44100.0;
    double heardSeconds = 0.0;
    float decay = 0.0f, envelope = 0.0f;
    float averageDB = kReferenceDB;
    float gain = 1.0f, step = 0.0f;
    int counter = 0;
};
