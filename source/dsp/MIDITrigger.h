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
#include <array>
#include <cmath>
#include <algorithm>

// Generates a sidechain trigger envelope from MIDI note on/off events.
// When a MIDI note is received, it creates a pulse with a fast attack
// and configurable release that can be used as a sidechain signal.

class MIDITrigger
{
public:
    MIDITrigger() = default;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        attackCoeffCached = std::exp (-1.0f / (float) (0.0005 * sr));
        releaseCoeffCached = std::exp (-1.0f / (float) (0.05 * sr));
        reset();
    }

    void reset()
    {
        envelopeLevel = 0.0f;
        noteOnVelocity = 0.0f;
        held.fill (0.0f);
    }

    // Process a block of MIDI messages and generate trigger envelope samples.
    // Writes numSamples of trigger signal into the output buffer. Only events in
    // [startSample, startSample + numSamples) of midiMessages are consumed, so a
    // host block can be rendered in several sub-blocks.
    void processBlock (const juce::MidiBuffer& midiMessages, float* output, int numSamples,
                       int startSample = 0)
    {
        // Attack: ~0.5ms for punchy trigger
        const float attackCoeff = attackCoeffCached;
        // Release: fixed ~50ms for snappy ducking
        const float releaseCoeff = releaseCoeffCached;

        int currentSample = 0;

        for (const auto metadata : midiMessages)
        {
            int samplePos = metadata.samplePosition - startSample;
            if (samplePos < 0)
                continue;
            if (samplePos >= numSamples)
                break;

            auto msg = metadata.getMessage();

            // Generate envelope up to this MIDI event
            for (; currentSample < samplePos && currentSample < numSamples; ++currentSample)
                output[currentSample] = advanceEnvelope (attackCoeff, releaseCoeff);

            if (msg.isNoteOn())
            {
                held[(size_t) msg.getNoteNumber()] = msg.getFloatVelocity();
                noteOnVelocity = msg.getFloatVelocity();
            }
            else if (msg.isNoteOff())
            {
                // Releases only when the last held note ends
                held[(size_t) msg.getNoteNumber()] = 0.0f;
                noteOnVelocity = *std::max_element (held.begin(), held.end());
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            {
                held.fill (0.0f);
                noteOnVelocity = 0.0f;
            }
        }

        // Fill remaining samples
        for (; currentSample < numSamples; ++currentSample)
            output[currentSample] = advanceEnvelope (attackCoeff, releaseCoeff);
    }

    float getCurrentLevel() const { return envelopeLevel; }

private:
    float advanceEnvelope (float attackCoeff, float releaseCoeff)
    {
        float target = noteOnVelocity;

        if (target > envelopeLevel)
        {
            // Attack
            envelopeLevel = attackCoeff * envelopeLevel + (1.0f - attackCoeff) * target;
        }
        else
        {
            // Release
            envelopeLevel = releaseCoeff * envelopeLevel + (1.0f - releaseCoeff) * target;
        }

        return envelopeLevel;
    }

    double sr = 48000.0;
    float attackCoeffCached = 0.0f;
    float releaseCoeffCached = 0.0f;
    float envelopeLevel = 0.0f;
    float noteOnVelocity = 0.0f;            // velocity the envelope heads for
    std::array<float, 128> held {};         // velocity per held note
};
