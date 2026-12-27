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

#include "KneeDisplay.h"
#include "../../utils/CompressorMath.h"
#include "../../dsp/StaticCurve.h"

KneeDisplay::KneeDisplay() = default;

void KneeDisplay::setStyle (int styleIndex, bool useTrueRatio)
{
    currentStyle = styleIndex;
    trueRatio = useTrueRatio;
}

// Helper: compute gain change for the current style -- the same curve the
// DSP uses (style knee offset, ratio scale, variable ratio, range).
float KneeDisplay::curveGain (float inputDB) const
{
    return StaticCurve::gainDB (inputDB, threshold, ratio, knee, range, currentStyle, trueRatio);
}

void KneeDisplay::updateParameters (float thresh, float rat, float kn, float rng, float inputDB)
{
    threshold = thresh;
    ratio = rat;
    knee = kn;
    range = rng;
    inputLevel = inputDB;

    // Add current operating point to trail
    if (inputDB > displayMinDB)
    {
        float gr = curveGain (inputDB);
        float outputDB = inputDB + gr;

        // Age existing points
        for (auto& pt : trail)
            pt.age += kTrailAgeStep;

        // Remove old points
        while (trail.size() >= (size_t) kMaxTrailPoints)
            trail.pop_front();

        trail.push_back ({ inputDB, outputDB, 0.0f });
    }
    else
    {
        // Fade out when no signal
        for (auto& pt : trail)
            pt.age += kTrailAgeStep * 2.0f;

        while (!trail.empty() && trail.front().age >= 1.0f)
            trail.pop_front();
    }

    repaint();
}

void KneeDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (4.0f);
    float w = bounds.getWidth();
    float h = bounds.getHeight();

    // No background fill: this sits on top of the spectrum analyser drawn by
    // CompressorDisplay, and an opaque fill here hid the analyser entirely.

    // Grid lines (kept faint: the spectrum analyser shows through underneath)
    g.setColour (ColourPalette::gridLine().withMultipliedAlpha (0.45f));
    for (float dB = -50.0f; dB <= 0.0f; dB += 10.0f)
    {
        float x = bounds.getX() + (dB - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        float y = bounds.getY() + h - (dB - displayMinDB) / (displayMaxDB - displayMinDB) * h;
        g.drawVerticalLine ((int) x, bounds.getY(), bounds.getBottom());
        g.drawHorizontalLine ((int) y, bounds.getX(), bounds.getRight());
    }

    // 1:1 line (unity)
    g.setColour (ColourPalette::gridLineStrong());
    g.drawLine (bounds.getX(), bounds.getBottom(), bounds.getRight(), bounds.getY(), 0.5f);

    // Threshold line
    g.setColour (ColourPalette::thresholdLine().withAlpha (0.4f));
    float threshX = bounds.getX() + (threshold - displayMinDB) / (displayMaxDB - displayMinDB) * w;
    g.drawVerticalLine ((int) threshX, bounds.getY(), bounds.getBottom());

    // Knee region shading
    const float effKnee = StaticCurve::effectiveKnee (knee, currentStyle);
    if (effKnee > 0.01f)
    {
        float halfKnee = effKnee * 0.5f;
        float kneeStartX = bounds.getX() + (threshold - halfKnee - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        float kneeEndX = bounds.getX() + (threshold + halfKnee - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        g.setColour (ColourPalette::kneeRegion());
        g.fillRect (kneeStartX, bounds.getY(), kneeEndX - kneeStartX, h);
    }

    // Transfer curve: rebuilt only when a setting or the size changes
    // (this repaints every UI tick because the operating point moves).
    const CurveKey key { threshold, ratio, knee, range, currentStyle, trueRatio, bounds };
    if (! (key == cachedCurveKey) || cachedCurve.isEmpty())
    {
    cachedCurveKey = key;
    cachedCurve.clear();
    auto& curvePath = cachedCurve;
    bool started = false;
    for (float inputDB = displayMinDB; inputDB <= displayMaxDB; inputDB += 0.5f)
    {
        float gr = curveGain (inputDB);
        float outputDB = inputDB + gr;

        float x = bounds.getX() + (inputDB - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        float y = bounds.getY() + h - (outputDB - displayMinDB) / (displayMaxDB - displayMinDB) * h;

        y = juce::jlimit (bounds.getY(), bounds.getBottom(), y);

        if (!started) { curvePath.startNewSubPath (x, y); started = true; }
        else curvePath.lineTo (x, y);
    }
    cachedStroke.clear();
    juce::PathStrokeType (2.0f).createStrokedPath (cachedStroke, cachedCurve);
    }

    g.setColour (ColourPalette::transferCurve());
    g.fillPath (cachedStroke);

    // Animated trail of recent operating points
    for (const auto& pt : trail)
    {
        float alpha = 1.0f - pt.age;
        if (alpha <= 0.0f)
            continue;

        float opX = bounds.getX() + (pt.inputDB - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        float opY = bounds.getY() + h - (pt.outputDB - displayMinDB) / (displayMaxDB - displayMinDB) * h;

        opX = juce::jlimit (bounds.getX(), bounds.getRight(), opX);
        opY = juce::jlimit (bounds.getY(), bounds.getBottom(), opY);

        float size = 3.0f * alpha;
        g.setColour (ColourPalette::operatingPoint().withAlpha (alpha * 0.4f));
        g.fillEllipse (opX - size, opY - size, size * 2.0f, size * 2.0f);
    }

    // Current operating point (brightest)
    if (inputLevel > displayMinDB)
    {
        float gr = curveGain (inputLevel);
        float outputDB = inputLevel + gr;

        float opX = bounds.getX() + (inputLevel - displayMinDB) / (displayMaxDB - displayMinDB) * w;
        float opY = bounds.getY() + h - (outputDB - displayMinDB) / (displayMaxDB - displayMinDB) * h;

        opX = juce::jlimit (bounds.getX(), bounds.getRight(), opX);
        opY = juce::jlimit (bounds.getY(), bounds.getBottom(), opY);

        g.setColour (ColourPalette::operatingPoint());
        g.fillEllipse (opX - 4.0f, opY - 4.0f, 8.0f, 8.0f);
        g.setColour (ColourPalette::operatingPoint().withAlpha (0.3f));
        g.fillEllipse (opX - 8.0f, opY - 8.0f, 16.0f, 16.0f);
    }

    // Border
    g.setColour (ColourPalette::gridLine());
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}
