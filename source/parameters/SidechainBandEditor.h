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
#include "ParameterUndo.h"
#include "../dsp/SidechainEQ.h"
#include <initializer_list>
#include <vector>

/** Edits whole bands of the sidechain EQ: set, reset, add, copy, paste.
    Message thread. Everything done while a ParameterUndo::Group is open is one undo step. */
class SidechainBandEditor
{
public:
    enum Setting { on, freq, gain, q, slope, shape, channel, numSettings };

    SidechainBandEditor (juce::AudioProcessorValueTreeState& state, ParameterUndo& undoHistory)
        : apvts (state), undo (undoHistory) {}

    ParameterUndo& getUndo() { return undo; }

    juce::RangedAudioParameter* parameter (int band, Setting setting) const;
    float getValue (int band, Setting setting) const;
    SidechainBand get (int band) const;

    /** Limits the value to the range of the parameter. */
    void set (int band, Setting setting, float value);
    void reset (int band);

    /** A band that does nothing: switched off, or a bell at 0 dB. */
    bool isUnused (int band) const;
    /** An unused band, best one that starts out with this shape; -1 when all are in use. */
    int findUnused (int shapeWanted, const std::vector<int>& except = {}) const;

    // Bands as text, for the clipboard
    juce::String toText (const std::vector<int>& bands) const;
    static bool isBandText (const juce::String& text);
    /** Puts the bands into unused ones and returns those. Bands without room are left out. */
    std::vector<int> addFromText (const juce::String& text);
    /** Writes the first band of the text over this one. */
    bool replaceFromText (int band, const juce::String& text);

    /** Reads "100", "2k", "2.5 kHz" or a note like "A4" or "C#2"; 0 when it is neither. */
    static float parseFrequency (const juce::String& text);

private:
    static juce::Array<juce::var> parseBands (const juce::String& text);
    void apply (int band, const juce::var& settings);

    juce::AudioProcessorValueTreeState& apvts;
    ParameterUndo& undo;
};
