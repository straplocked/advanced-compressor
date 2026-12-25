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
#include "../../metering/LevelMeterData.h"
#include "../LookAndFeel/ColourPalette.h"
#include <pfs_core/pfs_core.h>

// Input, output and gain reduction as slim bars: all that compact mode shows
// of the display.
class CompactMeters : public juce::Component
{
public:
    static constexpr int kHeight = 34;

    CompactMeters() { setComponentID ("display.compactMeters"); }

    void setFrame (const MeterFrame& newFrame, float newScaleDB)
    {
        frame = newFrame;
        scaleDB = newScaleDB;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (ColourPalette::curveArea());
        auto area = getLocalBounds().reduced (10, 5);
        const int gap = 14;
        const int width = (area.getWidth() - 2 * gap) / 3;

        drawLevels (g, area.removeFromLeft (width), "IN", frame.inputL, frame.inputR);
        area.removeFromLeft (gap);
        drawReduction (g, area.removeFromLeft (width));
        area.removeFromLeft (gap);
        drawLevels (g, area, "OUT", frame.outputL, frame.outputR);
    }

private:
    juce::Rectangle<int> drawFrame (juce::Graphics& g, juce::Rectangle<int> area, const char* name, float value)
    {
        g.setFont (pfs::Fonts::getBody (10.0f));
        g.setColour (ColourPalette::axisText());
        g.drawText (name, area.removeFromLeft (26), juce::Justification::centredLeft);
        g.setColour (ColourPalette::textBright().withAlpha (0.8f));
        g.drawText (value <= -99.0f ? juce::String ("-inf") : pfs::ValueText::fixed (value, 1),
                    area.removeFromRight (36), juce::Justification::centredRight);
        g.setColour (ColourPalette::gridLine());
        g.drawRect (area);
        return area.reduced (1);
    }

    void drawLevels (juce::Graphics& g, juce::Rectangle<int> area, const char* name, float left, float right)
    {
        auto bar = drawFrame (g, area, name, std::max (left, right)).toFloat();
        juce::ColourGradient gradient (ColourPalette::meterGreen(), bar.getX(), 0.0f, ColourPalette::meterRed(), bar.getRight(), 0.0f, false);
        gradient.addColour (0.75, ColourPalette::meterYellow());
        g.setGradientFill (gradient);
        const float half = (bar.getHeight() - 1.0f) * 0.5f;
        g.fillRect (bar.withHeight (half).withWidth (bar.getWidth() * position (left)));
        g.fillRect (bar.withTrimmedTop (half + 1.0f).withWidth (bar.getWidth() * position (right)));
    }

    void drawReduction (juce::Graphics& g, juce::Rectangle<int> area)
    {
        const float reduction = std::min (frame.grL, frame.grR);
        auto bar = drawFrame (g, area, "GR", reduction).toFloat();
        const float amount = juce::jlimit (0.0f, 1.0f, std::abs (reduction) / std::min (scaleDB, 40.0f));
        g.setColour (ColourPalette::gainReduction());
        g.fillRect (bar.removeFromRight (bar.getWidth() * amount));      // grows from the right, as gain falls
    }

    float position (float dB) const { return juce::jlimit (0.0f, 1.0f, (dB + scaleDB) / scaleDB); }

    MeterFrame frame;
    float scaleDB = 60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompactMeters)
};
