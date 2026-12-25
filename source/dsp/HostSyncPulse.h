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

#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>

// Tempo-synced trigger pulses. The position in the pulse comes straight from
// the host's song position at every sample, so the pulses stay on the beat and
// do not depend on the buffer size.
class HostSyncPulse
{
public:
    void prepare (double sampleRate) { sr = sampleRate; }

    // Division indices match getSyncDivisionNames()
    void setDivision (int divIndex) { division = divIndex; }

    // Shape indices match getSyncShapeNames(): Square, Triangle, Sine, Sawtooth
    void setShape (int shapeIndex) { shape = shapeIndex; }

    // Speed of the pulses in percent of the division (50-200): 66.7 gives
    // dotted notes, 150 triplets.
    void setSpeed (float percent) { speed = juce::jlimit (0.5, 2.0, percent / 100.0); }

    // How much of each period the pulse fills, in percent. The three shapes
    // that rise or fall need the whole period at 50 %.
    void setLength (float percent) { length = juce::jlimit (0.01, 1.0, percent / 100.0); }

    // Writes numSamples of the pulse (0..1), starting startSample into the
    // host's block. Silent while the host is stopped or gives no position.
    void processBlock (juce::AudioPlayHead* playHead, float* output, int numSamples, int startSample = 0)
    {
        double bpm = 0.0, ppq = 0.0;
        bool playing = false;
        if (playHead != nullptr)
        {
            if (const auto position = playHead->getPosition())
            {
                bpm = position->getBpm().orFallback (120.0);
                playing = position->getIsPlaying() && position->getPpqPosition().hasValue();
                ppq = position->getPpqPosition().orFallback (0.0);
            }
        }

        if (! playing || bpm <= 0.0)
        {
            std::fill (output, output + numSamples, 0.0f);
            return;
        }

        const double beatsPerSample = bpm / (60.0 * sr);
        const double pulsesPerBeat = speed / divisionToBeats();
        for (int i = 0; i < numSamples; ++i)
        {
            const double pulses = (ppq + (startSample + i) * beatsPerSample) * pulsesPerBeat;
            output[i] = computeShape (pulses - std::floor (pulses));
        }
    }

private:
    double divisionToBeats() const
    {
        constexpr double beats[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125,   // 1/1 ... 1/32
                                     1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 }; // dotted, triplets
        return division >= 0 && division < 10 ? beats[division] : 1.0;
    }

    float computeShape (double phase) const
    {
        if (shape == 0)
            return phase < length ? 1.0f : 0.0f;

        const double p = phase / (2.0 * length);
        if (p >= 1.0)
            return 0.0f;
        switch (shape)
        {
            case 1:  return (float) std::abs (1.0 - 2.0 * p);
            case 2:  { const double s = std::sin (p * juce::MathConstants<double>::pi); return (float) (s * s); }
            case 3:  return (float) (1.0 - p);
            default: return 0.0f;
        }
    }

    double sr = 48000.0;
    double speed = 1.0, length = 0.5;
    int division = 2;   // default 1/4
    int shape = 0;      // default Square
};
