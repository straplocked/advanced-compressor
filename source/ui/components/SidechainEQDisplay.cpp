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

#include "SidechainEQDisplay.h"
#include "../../PluginProcessor.h"
#include "../../parameters/ParameterIDs.h"
#include "../../utils/Constants.h"
#include "../../utils/MathUtils.h"
#include "../LookAndFeel/ColourPalette.h"

using ParamIDs::kSidechainBands;

SidechainEQDisplay::SidechainEQDisplay (AdvancedCompressorProcessor& p)
    : processor (p)
{
    setComponentID ("sc.graph");
    setWantsKeyboardFocus (true);
    curves.prepare (96000.0);
    spectrum.prepare (Constants::kCurveResolution);
    visualiser.prepare (Constants::kCurveResolution, Constants::kAnalyzerMinDB, Constants::kAnalyzerMaxDB);
    startTimerHz (Constants::kUITimerHz);
}

juce::Colour SidechainEQDisplay::bandColour (int band)
{
    const juce::Colour colours[] = { ColourPalette::scBandLC(), ColourPalette::scBandLS(), ColourPalette::scBandB1(),
                                     ColourPalette::scBandB2(), ColourPalette::scBandHS(), ColourPalette::scBandHC() };
    return colours[juce::jlimit (0, 5, band)];
}

float SidechainEQDisplay::freqToX (float freq) const { return MathUtils::frequencyToX (freq, (float) getWidth()); }
float SidechainEQDisplay::xToFreq (float x) const
{
    return juce::jlimit (Constants::kMinSCFreq, Constants::kMaxSCFreq, MathUtils::xToFrequency (x, (float) getWidth()));
}
float SidechainEQDisplay::dbToY (float dB) const
{
    return (float) getHeight() * (0.5f - juce::jlimit (-1.2f, 1.2f, dB / kRangeDB) * 0.5f);
}
float SidechainEQDisplay::yToDb (float y) const { return (0.5f - y / (float) juce::jmax (1, getHeight())) * 2.0f * kRangeDB; }

juce::RangedAudioParameter* SidechainEQDisplay::parameter (const char* id) const
{
    return processor.getAPVTS().getParameter (id);
}

void SidechainEQDisplay::setParameter (const char* id, float value, bool asGesture)
{
    auto* p = parameter (id);
    if (asGesture)
        p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    if (asGesture)
        p->endChangeGesture();
}

void SidechainEQDisplay::selectBand (int band)
{
    if (selected == band)
        return;
    selected = band;
    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

juce::Point<float> SidechainEQDisplay::dotPosition (int band) const
{
    const auto& b = curves.getBand (band);
    const float x = freqToX (b.freq);
    if (SidechainBand::usesGain (b.shape))
    {
        // The dot of a shelf sits on its plateau like in the EQ, a tilt pivots at 0
        const float y = b.shape == SidechainBand::TiltShelf ? dbToY (b.gain * 0.5f) : dbToY (b.gain);
        return { x, y };
    }
    return { x, dbToY (0.0f) };
}

int SidechainEQDisplay::bandAt (juce::Point<float> position) const
{
    int best = -1;
    float bestDistance = 14.0f;
    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
        if (isBandVisible (i))
            if (const float d = dotPosition (i).getDistanceFrom (position); d < bestDistance - (i == selected ? 0.0f : 0.5f))
            {
                bestDistance = d;
                best = i;
            }
    return best;
}

void SidechainEQDisplay::visibilityChanged()
{
    visualiser.clear();
}

void SidechainEQDisplay::resized() { curvesDirty = true; }

void SidechainEQDisplay::timerCallback()
{
    if (! isShowing())
        return;

    const auto params = processor.getParameterAttachment().getCurrentParameters();
    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
    {
        if (! (curves.getBand (i) == params.scBands[(size_t) i]))
        {
            curves.setBand (i, params.scBands[(size_t) i]);
            curvesDirty = true;
        }
    }
    if (curvesDirty)
        rebuildCurves();

    if (spectrum.update (processor.getFFTProcessorTrigger(), (float) getWidth(), (float) getHeight()))
        visualiser.pushFrame (spectrum.getSmoothedMagnitudes().data(), spectrum.getNumPoints());
    visualiser.tick (1.0f / (float) Constants::kUITimerHz);
    repaint();
}

void SidechainEQDisplay::rebuildCurves()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;
    curvesDirty = false;
    totalPath.clear();
    totalFill.clear();
    for (auto& path : bandPaths)
        path.clear();

    const float zeroY = dbToY (0.0f);
    totalFill.startNewSubPath (0.0f, zeroY);
    for (int i = 0; i <= Constants::kCurveResolution; ++i)
    {
        const float x = (float) getWidth() * (float) i / (float) Constants::kCurveResolution;
        const float freq = MathUtils::xToFrequency (x, (float) getWidth());
        double total = 0.0;
        for (int b = 0; b < SidechainEQ::kNumBands; ++b)
        {
            if (! curves.getBand (b).isActive())
                continue;
            const double dB = curves.getBandMagnitude (b, freq);
            total += dB;
            auto& path = bandPaths[(size_t) b];
            if (i == 0) path.startNewSubPath (x, dbToY ((float) dB));
            else        path.lineTo (x, dbToY ((float) dB));
        }
        const float y = dbToY ((float) total);
        if (i == 0) totalPath.startNewSubPath (x, y);
        else        totalPath.lineTo (x, y);
        totalFill.lineTo (x, y);
    }
    totalFill.lineTo ((float) getWidth(), zeroY);
    totalFill.closeSubPath();
}

void SidechainEQDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    juce::Path clip;
    clip.addRoundedRectangle (bounds, 4.0f);
    g.reduceClipRegion (clip);
    g.setColour (ColourPalette::curveArea());
    g.fillAll();

    pfs::SpectrumVisualiser::Style style;
    style.accent = ColourPalette::spectrumPost().withAlpha (1.0f);
    style.fillTopAlpha = 0.16f;
    style.strokeAlpha = 0.4f;
    style.trails = false;
    style.peakHold = false;
    visualiser.paint (g, bounds, style);

    g.setFont (pfs::Fonts::getBody (9.0f));
    for (float dB : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = dbToY (dB);
        g.setColour (dB == 0.0f ? ColourPalette::gridLineStrong().brighter (0.3f) : ColourPalette::gridLineStrong());
        g.drawHorizontalLine ((int) y, 0.0f, bounds.getRight());
        g.setColour (ColourPalette::axisText().withAlpha (0.6f));
        g.drawText ((dB > 0.0f ? "+" : "") + juce::String ((int) dB), 3, (int) y - 11, 30, 10, juce::Justification::centredLeft);
    }
    for (float freq : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        const float x = freqToX (freq);
        g.setColour (ColourPalette::gridLineStrong().withAlpha (0.7f));
        g.drawVerticalLine ((int) x, 0.0f, bounds.getBottom());
        g.setColour (ColourPalette::axisText().withAlpha (0.7f));
        const auto label = freq < 1000.0f ? juce::String ((int) freq) : juce::String ((int) freq / 1000) + "k";
        g.drawText (label, (int) x - 20, getHeight() - 12, 40, 12, juce::Justification::centred);
    }

    for (int b = 0; b < SidechainEQ::kNumBands; ++b)
    {
        if (bandPaths[(size_t) b].isEmpty())
            continue;
        const bool strong = b == selected || b == hovered;
        g.setColour (bandColour (b).withAlpha (strong ? 0.75f : 0.35f));
        g.strokePath (bandPaths[(size_t) b], juce::PathStrokeType (strong ? 1.5f : 1.0f));
    }

    g.setColour (ColourPalette::transferCurve().withAlpha (0.10f));
    g.fillPath (totalFill);
    g.setColour (ColourPalette::transferCurve().withAlpha (0.9f));
    g.strokePath (totalPath, juce::PathStrokeType (2.0f));

    for (int b = 0; b < SidechainEQ::kNumBands; ++b)
    {
        const auto& band = curves.getBand (b);
        if (! isBandVisible (b))
            continue;
        const auto dot = dotPosition (b);
        const float r = b == selected ? 7.0f : (b == hovered ? 6.5f : 5.5f);
        const auto circle = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (dot);
        g.setColour (bandColour (b).withAlpha (band.isActive() ? 1.0f : 0.45f));
        if (band.on)
            g.fillEllipse (circle);
        if (b == selected)
        {
            g.setColour (ColourPalette::textBright());
            g.drawEllipse (circle, 1.5f);
        }
        if (band.channel != SidechainBand::Stereo)
        {
            const char* letters[] = { "", "L", "R", "M", "S" };
            g.setColour (ColourPalette::background());
            g.setFont (pfs::Fonts::getBold (9.0f));
            g.drawText (letters[band.channel], circle, juce::Justification::centred);
        }
    }
}

void SidechainEQDisplay::mouseMove (const juce::MouseEvent& e)
{
    hovered = bandAt (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void SidechainEQDisplay::mouseExit (const juce::MouseEvent&) { hovered = -1; }

void SidechainEQDisplay::mouseDown (const juce::MouseEvent& e)
{
    const int band = bandAt (e.position);
    if (band < 0)
        return;
    selectBand (band);

    if (e.mods.isPopupMenu())
    {
        showBandMenu (band);
        return;
    }
    const auto& ids = kSidechainBands[band];
    if (e.mods.isAltDown())
    {
        setParameter (ids.on, curves.getBand (band).on ? 0.0f : 1.0f);
        return;
    }
    dragging = true;
    dragStart = dotPosition (band);
    parameter (ids.freq)->beginChangeGesture();
    if (SidechainBand::usesGain (curves.getBand (band).shape))
        parameter (ids.gain)->beginChangeGesture();
}

void SidechainEQDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    const auto& ids = kSidechainBands[selected];
    const auto shape = curves.getBand (selected).shape;
    const auto target = dragStart + e.getOffsetFromDragStart().toFloat() * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    setParameter (ids.freq, xToFreq (target.x), false);
    if (SidechainBand::usesGain (shape))
        setParameter (ids.gain, juce::jlimit (-15.0f, 15.0f, yToDb (target.y) * (shape == SidechainBand::TiltShelf ? 2.0f : 1.0f)), false);
}

void SidechainEQDisplay::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;
    dragging = false;
    const auto& ids = kSidechainBands[selected];
    parameter (ids.freq)->endChangeGesture();
    if (SidechainBand::usesGain (curves.getBand (selected).shape))
        parameter (ids.gain)->endChangeGesture();
}

void SidechainEQDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int band = bandAt (e.position); band >= 0)
        setParameter (kSidechainBands[band].gain, 0.0f);
    else
        addBandAt (e.position);
}

void SidechainEQDisplay::addBandAt (juce::Point<float> position)
{
    const float freq = xToFreq (position.x);
    const int shape = freq < 40.0f ? SidechainBand::LowCut : freq > 14000.0f ? SidechainBand::HighCut : SidechainBand::Bell;

    // Best a free band that starts out with this shape
    int free = -1;
    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
    {
        const auto& band = curves.getBand (i);
        const bool unused = ! band.on || (band.shape == SidechainBand::Bell && std::abs (band.gain) < 0.01f);
        if (unused && (free < 0 || kSidechainBands[i].defaultShape == shape))
            free = i;
        if (unused && kSidechainBands[i].defaultShape == shape)
            break;
    }
    if (free < 0)
        return;

    const auto& ids = kSidechainBands[free];
    setParameter (ids.shape, (float) shape);
    setParameter (ids.freq, freq);
    setParameter (ids.q, 1.0f);
    setParameter (ids.channel, 0.0f);
    if (shape == SidechainBand::Bell)
        setParameter (ids.gain, juce::jlimit (-15.0f, 15.0f, yToDb (position.y)));
    setParameter (ids.on, 1.0f);
    selectBand (free);
}

void SidechainEQDisplay::resetBand (int band)
{
    const auto& ids = kSidechainBands[band];
    for (auto* id : { ids.on, ids.freq, ids.gain, ids.q, ids.slope, ids.shape, ids.channel })
        setParameter (id, parameter (id)->convertFrom0to1 (parameter (id)->getDefaultValue()));
}

void SidechainEQDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int band = dragging ? selected : bandAt (e.position);
    if (band < 0 || wheel.deltaY == 0.0f)
        return;
    selectBand (band);
    const auto& b = curves.getBand (band);
    const auto& ids = kSidechainBands[band];
    if (SidechainBand::usesSlope (b.shape))
        setParameter (ids.slope, (float) juce::jlimit (0, 4, b.slope + (wheel.deltaY > 0.0f ? 1 : -1)));
    else if (SidechainBand::usesQ (b.shape))
        setParameter (ids.q, juce::jlimit (0.1f, 10.0f, b.q * std::exp2 (wheel.deltaY * (e.mods.isShiftDown() ? 0.4f : 2.0f))));
}

bool SidechainEQDisplay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        setParameter (kSidechainBands[selected].on, 0.0f);
        return true;
    }
    return false;
}

void SidechainEQDisplay::showBandMenu (int band)
{
    const auto& b = curves.getBand (band);
    juce::PopupMenu menu, shapes, slopes, channels;
    auto fill = [] (juce::PopupMenu& m, const juce::StringArray& names, int base, int current)
    {
        for (int i = 0; i < names.size(); ++i)
            m.addItem (base + i, names[i], true, i == current);
    };
    fill (shapes, ParamIDs::getSCShapeNames(), 100, b.shape);
    fill (slopes, ParamIDs::getSCSlopeNames(), 200, b.slope);
    fill (channels, ParamIDs::getSCChannelNames(), 300, b.channel);
    menu.addSubMenu ("Shape", shapes);
    menu.addSubMenu ("Slope", slopes, SidechainBand::usesSlope (b.shape));
    menu.addSubMenu ("Channel", channels);
    menu.addSeparator();
    menu.addItem (1, b.on ? "Switch off" : "Switch on");
    menu.addItem (2, "Reset band");

    juce::Component::SafePointer<SidechainEQDisplay> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, band] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;
        const auto& ids = kSidechainBands[band];
        if (result >= 300)      safe->setParameter (ids.channel, (float) (result - 300));
        else if (result >= 200) safe->setParameter (ids.slope, (float) (result - 200));
        else if (result >= 100) safe->setParameter (ids.shape, (float) (result - 100));
        else if (result == 1)   safe->setParameter (ids.on, safe->curves.getBand (band).on ? 0.0f : 1.0f);
        else                    safe->resetBand (band);
    });
}
