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

#include "SidechainMeterRing.h"

SidechainMeterRing::SidechainMeterRing()
{
    setInterceptsMouseClicks (false, false);
}

void SidechainMeterRing::setLevel (float newLevelDB)
{
    // Falls at a readable speed, rises at once
    const float next = std::max (newLevelDB, levelDB - 1.5f);
    if (std::abs (next - levelDB) < 0.05f)
        return;
    levelDB = std::max (next, -100.0f);
    repaint();
}

void SidechainMeterRing::paint (juce::Graphics& g)
{
    // Same angles as the knob and the same scale as the threshold (-60 to 0
    // dB): what the ring lights up past the knob's dot is being compressed.
    const auto bounds = getLocalBounds().toFloat();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.5f;
    const float startAngle = juce::MathConstants<float>::pi * 1.2f;
    const float endAngle = juce::MathConstants<float>::pi * 2.8f;

    auto arc = [&] (float to)
    {
        juce::Path path;
        path.addCentredArc (bounds.getCentreX(), bounds.getCentreY(), radius, radius, 0.0f, startAngle, to, true);
        return path;
    };
    g.setColour (ColourPalette::gridLineStrong());
    g.strokePath (arc (endAngle), juce::PathStrokeType (2.0f));

    const float position = juce::jlimit (0.0f, 1.0f, (levelDB + 60.0f) / 60.0f);
    if (position > 0.001f)
    {
        g.setColour (levelDB > -0.1f ? ColourPalette::ringMeterHigh() : ColourPalette::ringMeterMid().withAlpha (0.85f));
        g.strokePath (arc (startAngle + position * (endAngle - startAngle)), juce::PathStrokeType (2.0f));
    }
}
