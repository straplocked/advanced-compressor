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
#include <vector>
#include <algorithm>

// Multi-channel integer delay used to keep the dry path (mix, delta, bypass)
// time-aligned with the wet path when lookahead/oversampling add latency.
// All memory is allocated in prepare(); process() never allocates.
class DelayLine
{
public:
    void prepare (int numChannels, int maxDelaySamples)
    {
        capacity = std::max (1, maxDelaySamples + 1);
        buffers.assign ((size_t) std::max (1, numChannels), std::vector<float> ((size_t) capacity, 0.0f));
        writePos = 0;
    }

    void reset()
    {
        for (auto& b : buffers)
            std::fill (b.begin(), b.end(), 0.0f);
        writePos = 0;
    }

    int getMaxDelay() const { return capacity - 1; }

    // Delays `buffer` in place by `delaySamples` (clamped to the prepared maximum).
    void process (juce::AudioBuffer<float>& buffer, int delaySamples)
    {
        run (buffer, delaySamples, true);
    }

    // Feeds the line without altering `buffer`, so a later process() call
    // continues seamlessly (used to keep the bypass path primed).
    void push (const juce::AudioBuffer<float>& buffer)
    {
        run (const_cast<juce::AudioBuffer<float>&> (buffer), 0, false);
    }

private:
    void run (juce::AudioBuffer<float>& buffer, int delaySamples, bool writeOutput)
    {
        const int n = buffer.getNumSamples();
        const int numCh = std::min (buffer.getNumChannels(), (int) buffers.size());
        const int d = std::clamp (delaySamples, 0, capacity - 1);

        if (writeOutput && d == 0)
        {
            // Still record history so a later delay change has valid samples.
            run (buffer, 0, false);
            return;
        }

        int startPos = writePos;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& line = buffers[(size_t) ch];
            float* data = buffer.getWritePointer (ch);
            int w = startPos;
            for (int i = 0; i < n; ++i)
            {
                line[(size_t) w] = data[i];
                if (writeOutput)
                {
                    int r = w - d;
                    if (r < 0)
                        r += capacity;
                    data[i] = line[(size_t) r];
                }
                if (++w == capacity)
                    w = 0;
            }
        }
        writePos = (startPos + n) % capacity;
    }

    std::vector<std::vector<float>> buffers;
    int capacity = 1;
    int writePos = 0;
};
