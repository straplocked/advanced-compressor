/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace TestHelpers
{
    inline void fillSine (juce::AudioBuffer<float>& b, double freq, double sr, float amp, int& phaseSample)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * (phaseSample + i) / sr);
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                b.setSample (ch, i, v);
        }
        phaseSample += b.getNumSamples();
    }

    inline float rmsDB (const juce::AudioBuffer<float>& b, int ch, int start, int num)
    {
        double acc = 0.0;
        for (int i = start; i < start + num; ++i)
            acc += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return 10.0f * (float) std::log10 (acc / num + 1e-30);
    }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)))
                    return false;
        return true;
    }
}
