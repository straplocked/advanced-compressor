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
#include "ParameterIDs.h"

// Upgrades parameter states saved by older versions.
namespace StateMigration
{
    inline juce::ValueTree findParameter (const juce::ValueTree& state, const char* id)
    {
        return state.getChildWithProperty ("id", id);
    }

    /** M>S and S>M used to compress both channels. They now compress only their
        target; M/S Amount at 0 compresses both again. (With a stereo link the
        louder of mid and side used to trigger; now it is always the named one.) */
    inline float msAmountForOldMode (int stereoMode) { return stereoMode >= 3 ? 0.0f : 100.0f; }

    inline void upgrade (juce::ValueTree& state)
    {
        if (findParameter (state, ParamIDs::kMSAmount).isValid())
            return;
        if (auto mode = findParameter (state, ParamIDs::kStereoMode); mode.isValid())
        {
            juce::ValueTree amount ("PARAM");
            amount.setProperty ("id", ParamIDs::kMSAmount, nullptr);
            amount.setProperty ("value", msAmountForOldMode (juce::roundToInt ((float) mode.getProperty ("value"))), nullptr);
            state.appendChild (amount, nullptr);
        }
    }
}
