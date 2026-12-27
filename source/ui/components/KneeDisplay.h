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
#include "../../parameters/CompressorParameterAttachment.h"
#include "../../dsp/CompressorStyle.h"
#include "../LookAndFeel/ColourPalette.h"
#include <deque>

class KneeDisplay : public juce::Component
{
public:
    KneeDisplay();

    void paint (juce::Graphics& g) override;
    void resized() override {}

    void updateParameters (float threshold, float ratio, float knee, float range, float inputLevelDB);
    void setStyle (int styleIndex, bool useTrueRatio);

private:
    float threshold = -20.0f;
    float ratio = 4.0f;
    float knee = 6.0f;
    float range = 60.0f;

    float curveGain (float inputDB) const;
    float inputLevel = -60.0f;
    int currentStyle = 0;
    bool trueRatio = false;

    // Animated trail of recent operating points
    struct TrailPoint
    {
        float inputDB;
        float outputDB;
        float age;  // 0.0 = newest, 1.0 = oldest
    };
    std::deque<TrailPoint> trail;
    static constexpr int kMaxTrailPoints = 40;
    static constexpr float kTrailAgeStep = 1.0f / (float) kMaxTrailPoints;

    static constexpr float displayMinDB = -60.0f;
    static constexpr float displayMaxDB = 0.0f;
struct CurveKey
    {
        float threshold = 0, ratio = 0, knee = 0, range = 0;
        int style = -1;
        bool trueRatio = false;
        juce::Rectangle<float> bounds;
        bool operator== (const CurveKey& o) const
        {
            return juce::exactlyEqual (threshold, o.threshold) && juce::exactlyEqual (ratio, o.ratio)
                && juce::exactlyEqual (knee, o.knee) && juce::exactlyEqual (range, o.range)
                && style == o.style && trueRatio == o.trueRatio && bounds == o.bounds;
        }
    };
    CurveKey cachedCurveKey;
    juce::Path cachedCurve, cachedStroke;

    };
