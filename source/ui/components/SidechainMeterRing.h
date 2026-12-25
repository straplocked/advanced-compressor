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

#include <juce_gui_basics/juce_gui_basics.h>
#include "../LookAndFeel/ColourPalette.h"

// The level that triggers the compressor, as a ring around the threshold knob
class SidechainMeterRing : public juce::Component
{
public:
    SidechainMeterRing();
    void paint (juce::Graphics& g) override;
    void setLevel (float newLevelDB);

private:
    float levelDB = -100.0f;
};
