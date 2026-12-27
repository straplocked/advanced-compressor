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
#include <algorithm>
#include <utility>

namespace
{
    constexpr float kFine = 0.15f;                  // Shift, like in Advanced EQ
    constexpr float kDoubleQDistance = 100.0f;      // pixels of a Cmd-drag that double the Q
    constexpr float kSlopeWheelStep = 0.12f;
    constexpr float kWheelDb = 3.0f;
    constexpr int kClickTolerance = 3;

    float fineness (const juce::ModifierKeys& mods) { return mods.isShiftDown() ? kFine : 1.0f; }
    float gainPerDotDb (int shape) { return shape == SidechainBand::TiltShelf ? 2.0f : 1.0f; }
}

SidechainEQDisplay::SidechainEQDisplay (AdvancedCompressorProcessor& p)
    : processor (p),
      bands (p.getAPVTS(), p.getParameterUndo())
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

void SidechainEQDisplay::change (int band, SidechainBandEditor::Setting setting, float value)
{
    if (! dragging)
    {
        bands.set (band, setting, value);
        return;
    }
    // One gesture per parameter for the whole drag
    auto* p = bands.parameter (band, setting);
    if (openGestures.insert (p).second)
        p->beginChangeGesture();
    const auto& range = p->getNormalisableRange();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, value)));
}

void SidechainEQDisplay::changeSelected (SidechainBandEditor::Setting setting, float value)
{
    const ParameterUndo::Group step (bands.getUndo());
    for (int band : getSelectedBands())
        change (band, setting, value);
    syncBands();
}

std::vector<int> SidechainEQDisplay::getSelectedBands() const
{
    std::vector<int> result;
    for (int band = 0; band < SidechainEQ::kNumBands; ++band)
        if (isSelected (band))
            result.push_back (band);
    return result;
}

void SidechainEQDisplay::selectBands (const std::vector<int>& bandsToSelect)
{
    if (bandsToSelect.empty())
        return;
    selection.fill (false);
    for (int band : bandsToSelect)
        selection[(size_t) band] = true;
    if (! isSelected (selected))
    {
        selected = bandsToSelect.front();
        if (onSelectionChanged)
            onSelectionChanged();
    }
    repaint();
}

void SidechainEQDisplay::toggleInSelection (int band)
{
    auto wanted = getSelectedBands();
    if (isSelected (band))
        std::erase (wanted, band);
    else
        wanted.push_back (band);
    selectBands (wanted);
}

juce::Point<float> SidechainEQDisplay::getDotPosition (int band) const
{
    const auto& b = curves.getBand (band);
    const float x = freqToX (b.freq);
    if (SidechainBand::usesGain (b.shape))
    {
        // The dot of a shelf sits on its plateau like in the EQ, a tilt pivots at 0
        return { x, dbToY (b.gain / gainPerDotDb (b.shape)) };
    }
    return { x, dbToY (0.0f) };
}

int SidechainEQDisplay::bandAt (juce::Point<float> position) const
{
    int best = -1;
    float bestDistance = 14.0f;
    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
        if (isBandVisible (i))
            if (const float d = getDotPosition (i).getDistanceFrom (position); d < bestDistance - (i == selected ? 0.0f : 0.5f))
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

    syncBands();
    if (curvesDirty)
        rebuildCurves();

    if (spectrum.update (processor.getFFTProcessorTrigger(), (float) getWidth(), (float) getHeight()))
        visualiser.pushFrame (spectrum.getSmoothedMagnitudes().data(), spectrum.getNumPoints());
    visualiser.tick (1.0f / (float) Constants::kUITimerHz);
    repaint();
}

void SidechainEQDisplay::syncBands()
{
    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
        if (const auto band = bands.get (i); ! (curves.getBand (i) == band))
        {
            curves.setBand (i, band);
            curvesDirty = true;
        }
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
        const bool strong = isSelected (b) || b == hovered;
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
        const auto dot = getDotPosition (b);
        const float r = b == selected ? 7.0f : (isSelected (b) || b == hovered ? 6.5f : 5.5f);
        const auto circle = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (dot);
        g.setColour (bandColour (b).withAlpha (band.isActive() ? 1.0f : 0.45f));
        if (band.on)
            g.fillEllipse (circle);
        if (isSelected (b))
        {
            g.setColour (ColourPalette::textBright().withAlpha (b == selected ? 1.0f : 0.8f));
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

    if (boxActive)
    {
        g.setColour (ColourPalette::textBright().withAlpha (0.08f));
        g.fillRect (box);
        g.setColour (ColourPalette::textBright().withAlpha (0.45f));
        g.drawRect (box, 1.0f);
    }
}

void SidechainEQDisplay::mouseMove (const juce::MouseEvent& e)
{
    hovered = bandAt (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void SidechainEQDisplay::mouseExit (const juce::MouseEvent&) { hovered = -1; }

void SidechainEQDisplay::beginDrag (juce::Point<float> position, const juce::ModifierKeys& mods)
{
    dragStart = position;
    dragMods = mods;
    dragAxis = Axis::undecided;
    for (int band = 0; band < SidechainEQ::kNumBands; ++band)
        bandsAtDragStart[(size_t) band] = bands.get (band);
}

void SidechainEQDisplay::mouseDown (const juce::MouseEvent& e)
{
    commitValueEditor();
    closeValueEditor();
    grabKeyboardFocus();
    syncBands();
    const int band = bandAt (e.position);

    if (e.mods.isPopupMenu())
    {
        if (band >= 0)
        {
            if (! isSelected (band))
                selectBand (band);
            showBandMenu();
        }
        else
        {
            showBackgroundMenu (e.position);
        }
        return;
    }
    if (e.getNumberOfClicks() >= 2)
        return;                             // mouseDoubleClick decides

    const bool adds = e.mods.isShiftDown() || (e.mods.isCommandDown() && ! e.mods.isAltDown());
    beginDrag (e.position, e.mods);
    pressed = band;
    if (band < 0)
    {
        boxActive = true;
        box = { e.position, e.position };
        selectedBeforeBox = adds ? getSelectedBands() : std::vector<int>();
        if (! adds)
            selectBand (selected);
        return;
    }

    // Taking a band out waits for the release, so that a drag keeps the group
    pressedWasSelected = isSelected (band);
    if (! pressedWasSelected)
        adds && ! e.mods.isAltDown() ? toggleInSelection (band) : selectBand (band);
}

void SidechainEQDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (boxActive)
    {
        box = { dragStart, e.position };
        auto inside = selectedBeforeBox;
        for (int band = 0; band < SidechainEQ::kNumBands; ++band)
            if (curves.getBand (band).on && box.contains (getDotPosition (band)))
                inside.push_back (band);
        selectBands (inside.empty() ? std::vector<int> { selected } : inside);
        repaint();
        return;
    }
    if (pressed < 0)
        return;
    if (! dragging)
    {
        if (e.position.getDistanceFrom (dragStart) < (float) kClickTolerance)
            return;
        dragging = true;
        dragStep = std::make_unique<ParameterUndo::Group> (bands.getUndo());
    }

    // Pressing or releasing a key on the way must not make the bands jump
    if (e.mods.isShiftDown() != dragMods.isShiftDown() || e.mods.isCommandDown() != dragMods.isCommandDown()
        || e.mods.isAltDown() != dragMods.isAltDown())
        beginDrag (e.position, e.mods);
    dragSelection (e.position - dragStart, e.mods);
}

void SidechainEQDisplay::dragSelection (juce::Point<float> offset, const juce::ModifierKeys& mods)
{
    if (mods.isAltDown())
    {
        if (dragAxis == Axis::undecided && offset.getDistanceFromOrigin() >= (float) kClickTolerance)
            dragAxis = std::abs (offset.x) >= std::abs (offset.y) ? Axis::horizontal : Axis::vertical;
        if (dragAxis != Axis::horizontal) offset.x = 0.0f;
        if (dragAxis != Axis::vertical)   offset.y = 0.0f;
    }
    offset *= fineness (mods);

    const float frequencyFactor = MathUtils::xToFrequency (offset.x, (float) getWidth()) / MathUtils::xToFrequency (0.0f, (float) getWidth());
    const float dB = yToDb (offset.y) - yToDb (0.0f);
    for (int band : getSelectedBands())
    {
        const auto& start = bandsAtDragStart[(size_t) band];
        change (band, SidechainBandEditor::freq, start.freq * frequencyFactor);
        if (mods.isCommandDown())
        {
            if (SidechainBand::usesQ (start.shape))
                change (band, SidechainBandEditor::q, start.q * std::exp2 (-offset.y / kDoubleQDistance));
        }
        else if (SidechainBand::usesGain (start.shape))
        {
            change (band, SidechainBandEditor::gain, start.gain + dB * gainPerDotDb (start.shape));
        }
    }
    syncBands();
}

void SidechainEQDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (boxActive, false))
    {
        repaint();
        return;
    }
    const int band = std::exchange (pressed, -1);
    if (std::exchange (dragging, false))
    {
        for (auto* p : openGestures)
            p->endChangeGesture();
        openGestures.clear();
        dragStep.reset();
        return;
    }
    if (band < 0 || e.getNumberOfClicks() >= 2)
        return;

    // A click that did not become a drag
    if (e.mods.isAltDown() && e.mods.isCommandDown())
        changeSelected (SidechainBandEditor::shape, (float) ((curves.getBand (band).shape + 1) % ParamIDs::getSCShapeNames().size()));
    else if (e.mods.isAltDown())
        toggleSelection();
    else if (e.mods.isCommandDown() || e.mods.isShiftDown())
    {
        if (pressedWasSelected)
            toggleInSelection (band);
    }
    else
        selectBand (band);
}

void SidechainEQDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    if (const int band = bandAt (e.position); band >= 0)
    {
        selectBand (band);
        openValueEditor (SidechainBandEditor::freq);
        return;
    }
    const float freq = xToFreq (e.position.x);
    addBand (freq, yToDb (e.position.y),
             freq < 40.0f ? SidechainBand::LowCut : freq > 14000.0f ? SidechainBand::HighCut : SidechainBand::Bell);
}

int SidechainEQDisplay::addBand (float freq, float gain, int shape)
{
    const int band = bands.findUnused (shape);
    if (band < 0)
        return -1;
    {
        const ParameterUndo::Group step (bands.getUndo());
        bands.set (band, SidechainBandEditor::shape, (float) shape);
        bands.set (band, SidechainBandEditor::freq, freq);
        bands.set (band, SidechainBandEditor::q, 1.0f);
        bands.set (band, SidechainBandEditor::channel, 0.0f);
        if (SidechainBand::usesGain (shape))
            bands.set (band, SidechainBandEditor::gain, gain);
        bands.set (band, SidechainBandEditor::on, 1.0f);
    }
    syncBands();
    selectBand (band);
    return band;
}

void SidechainEQDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    syncBands();
    const int band = dragging ? selected : bandAt (e.position);
    // With Shift, macOS turns the wheel sideways
    const float delta = (wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.0f : 1.0f);
    if (band < 0 || delta == 0.0f)
        return;
    if (! isSelected (band))
        selectBand (band);

    int slopeSteps = 0;
    if (SidechainBand::usesSlope (curves.getBand (band).shape) && ! e.mods.isCommandDown())
    {
        // A trackpad sends many small moves, a mouse few big ones
        slopeWheel += delta;
        slopeSteps = juce::jlimit (-1, 1, (int) (slopeWheel / kSlopeWheelStep));
        if (slopeSteps != 0)
            slopeWheel = 0.0f;
    }

    const ParameterUndo::Group step (bands.getUndo());
    for (int target : getSelectedBands())
    {
        const auto b = curves.getBand (target);
        if (e.mods.isCommandDown())
        {
            if (SidechainBand::usesGain (b.shape))
                change (target, SidechainBandEditor::gain, b.gain + delta * kWheelDb * fineness (e.mods));
        }
        else if (SidechainBand::usesSlope (b.shape))
            change (target, SidechainBandEditor::slope, (float) (b.slope + slopeSteps));
        else if (SidechainBand::usesQ (b.shape))
            change (target, SidechainBandEditor::q, b.q * std::exp2 (delta * 2.0f * fineness (e.mods)));
    }
    syncBands();
}

void SidechainEQDisplay::toggleSelection()
{
    changeSelected (SidechainBandEditor::on, curves.getBand (selected).on ? 0.0f : 1.0f);
}

void SidechainEQDisplay::nudgeSelection (int frequencySteps, int gainSteps, int qSteps, bool fine)
{
    const float scale = fine ? kFine : 1.0f;
    const ParameterUndo::Group step (bands.getUndo());
    for (int band : getSelectedBands())
    {
        const auto b = bands.get (band);
        if (frequencySteps != 0)
            bands.set (band, SidechainBandEditor::freq, b.freq * std::exp2 ((float) frequencySteps * scale / 12.0f));
        if (gainSteps != 0 && SidechainBand::usesGain (b.shape))
            bands.set (band, SidechainBandEditor::gain, b.gain + 0.5f * (float) gainSteps * scale);
        if (qSteps != 0 && SidechainBand::usesQ (b.shape))
            bands.set (band, SidechainBandEditor::q, b.q * std::pow (1.1f, (float) qSteps * scale));
    }
    syncBands();
}

bool SidechainEQDisplay::keyPressed (const juce::KeyPress& key)
{
    if (dragging)
        return false;
    syncBands();
    const auto mods = key.getModifiers();
    const int code = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());
    if (mods.isCommandDown() && ! mods.isShiftDown() && ! mods.isAltDown())
    {
        if (code == 'A')
        {
            std::vector<int> all;
            for (int band = 0; band < SidechainEQ::kNumBands; ++band)
                if (curves.getBand (band).on)
                    all.push_back (band);
            selectBands (all);
            return true;
        }
        if (code == 'C')
        {
            copySelection();
            return true;
        }
        if (code == 'V')
            return pasteBands();
    }

    const auto is = [&key] (int keyCode) { return key.getKeyCode() == keyCode; };
    const bool fine = mods.isShiftDown();
    if (is (juce::KeyPress::deleteKey) || is (juce::KeyPress::backspaceKey))
    {
        changeSelected (SidechainBandEditor::on, 0.0f);
        selectBand (selected);
        return true;
    }
    if (is (juce::KeyPress::escapeKey) && getSelectedBands().size() > 1)
    {
        selectBand (selected);
        return true;
    }
    if (is (juce::KeyPress::returnKey))
    {
        openValueEditor (SidechainBandEditor::freq);
        return true;
    }
    if (is (juce::KeyPress::leftKey) || is (juce::KeyPress::rightKey))
    {
        nudgeSelection (is (juce::KeyPress::rightKey) ? 1 : -1, 0, 0, fine);
        return true;
    }
    if (is (juce::KeyPress::upKey) || is (juce::KeyPress::downKey))
    {
        const int direction = is (juce::KeyPress::upKey) ? 1 : -1;
        mods.isCommandDown() ? nudgeSelection (0, 0, direction, fine) : nudgeSelection (0, direction, 0, fine);
        return true;
    }
    return false;
}

void SidechainEQDisplay::copySelection() const
{
    juce::SystemClipboard::copyTextToClipboard (bands.toText (getSelectedBands()));
}

bool SidechainEQDisplay::pasteBands()
{
    const auto text = juce::SystemClipboard::getTextFromClipboard();
    if (! SidechainBandEditor::isBandText (text))
        return false;
    const auto added = bands.addFromText (text);
    syncBands();
    selectBands (added);
    return true;
}

//==============================================================================
bool SidechainEQDisplay::ValueEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::tabKey && onTab)
    {
        onTab (key.getModifiers().isShiftDown());
        return true;
    }
    return juce::TextEditor::keyPressed (key);
}

void SidechainEQDisplay::openValueEditor (SidechainBandEditor::Setting setting)
{
    editedSetting = setting;
    if (valueEditor == nullptr)
    {
        valueEditor = std::make_unique<ValueEditor>();
        valueEditor->setComponentID ("sc.value");
        valueEditor->setFont (pfs::Fonts::getMono (12.0f));
        valueEditor->setJustification (juce::Justification::centred);
        valueEditor->setSelectAllWhenFocused (true);
        valueEditor->setColour (juce::TextEditor::backgroundColourId, ColourPalette::background());
        valueEditor->setColour (juce::TextEditor::textColourId, ColourPalette::textBright());
        valueEditor->setColour (juce::TextEditor::outlineColourId, bandColour (selected));
        valueEditor->setColour (juce::TextEditor::focusedOutlineColourId, bandColour (selected));
        valueEditor->onReturnKey = [this] { commitValueEditor(); closeValueEditor(); grabKeyboardFocus(); };
        valueEditor->onEscapeKey = [this] { closeValueEditor(); grabKeyboardFocus(); };
        valueEditor->onFocusLost = [this] { commitValueEditor(); closeValueEditor(); };
        valueEditor->onTab = [this] (bool backwards)
        {
            commitValueEditor();
            // Frequency, gain, Q: those that the shape has
            const int shape = bands.get (selected).shape;
            std::vector<SidechainBandEditor::Setting> settings { SidechainBandEditor::freq };
            if (SidechainBand::usesGain (shape)) settings.push_back (SidechainBandEditor::gain);
            if (SidechainBand::usesQ (shape))    settings.push_back (SidechainBandEditor::q);
            const auto current = (size_t) (std::find (settings.begin(), settings.end(), editedSetting) - settings.begin());
            openValueEditor (settings[(current + (backwards ? settings.size() - 1 : 1)) % settings.size()]);
        };
        addAndMakeVisible (*valueEditor);
    }

    const auto b = bands.get (selected);
    const auto hertz = b.freq < 100.0f ? juce::String (b.freq, 1) : juce::String (juce::roundToInt (b.freq));
    textBeforeEdit = setting == SidechainBandEditor::freq   ? hertz + " Hz"
                     : setting == SidechainBandEditor::gain ? pfs::ValueText::fixed (b.gain, 1) + " dB"
                                                            : "Q " + juce::String (b.q, 2);
    valueEditor->setText (textBeforeEdit, false);
    const auto dot = getDotPosition (selected);
    auto area = juce::Rectangle<float> (84.0f, 20.0f).withCentre ({ dot.x, dot.y - 24.0f });
    if (area.getY() < 2.0f)
        area.setCentre (dot.x, dot.y + 24.0f);
    valueEditor->setBounds (area.constrainedWithin (getLocalBounds().toFloat().reduced (2.0f)).toNearestInt());
    valueEditor->grabKeyboardFocus();
    valueEditor->selectAll();
}

void SidechainEQDisplay::commitValueEditor()
{
    if (valueEditor == nullptr)
        return;
    const auto text = valueEditor->getText();
    if (text == textBeforeEdit)
        return;                             // shown rounded: do not round the value
    if (editedSetting == SidechainBandEditor::freq)
    {
        if (const float freq = SidechainBandEditor::parseFrequency (text); freq > 0.0f)
            bands.set (selected, SidechainBandEditor::freq, freq);
    }
    else if (text.containsAnyOf ("0123456789"))
    {
        bands.set (selected, editedSetting, text.retainCharacters ("0123456789.-").getFloatValue());
    }
    syncBands();
}

void SidechainEQDisplay::closeValueEditor()
{
    if (valueEditor == nullptr)
        return;
    // The editor may be calling us: let it finish first
    const std::shared_ptr<ValueEditor> old (std::move (valueEditor));
    removeChildComponent (old.get());
    juce::MessageManager::callAsync ([old] {});
}

//==============================================================================
void SidechainEQDisplay::showBandMenu()
{
    const auto& b = curves.getBand (selected);
    juce::PopupMenu menu;
    const auto addChoices = [this, &menu] (const char* title, const juce::StringArray& names, SidechainBandEditor::Setting setting,
                                           int current, bool enabled)
    {
        juce::PopupMenu choices;
        for (int i = 0; i < names.size(); ++i)
            choices.addItem (names[i], true, i == current, [this, setting, i] { changeSelected (setting, (float) i); });
        menu.addSubMenu (title, choices, enabled);
    };
    addChoices ("Shape", ParamIDs::getSCShapeNames(), SidechainBandEditor::shape, b.shape, true);
    addChoices ("Slope", ParamIDs::getSCSlopeNames(), SidechainBandEditor::slope, b.slope, SidechainBand::usesSlope (b.shape));
    addChoices ("Channel", ParamIDs::getSCChannelNames(), SidechainBandEditor::channel, b.channel, true);
    menu.addSeparator();
    menu.addItem ("Type Values", [this] { openValueEditor (SidechainBandEditor::freq); });
    menu.addItem ("Invert Gain", SidechainBand::usesGain (b.shape), false, [this]
    {
        const ParameterUndo::Group step (bands.getUndo());
        for (int band : getSelectedBands())
            bands.set (band, SidechainBandEditor::gain, -bands.get (band).gain);
    });
    menu.addItem (b.on ? "Switch Off" : "Switch On", [this] { toggleSelection(); });
    menu.addItem ("Reset", [this]
    {
        const ParameterUndo::Group step (bands.getUndo());
        for (int band : getSelectedBands())
            bands.reset (band);
    });
    menu.addSeparator();
    const auto clipboard = juce::SystemClipboard::getTextFromClipboard();
    menu.addItem ("Copy", [this] { copySelection(); });
    menu.addItem ("Paste Over This Band", SidechainBandEditor::isBandText (clipboard), false,
                  [this, clipboard] { bands.replaceFromText (selected, clipboard); });
    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void SidechainEQDisplay::showBackgroundMenu (juce::Point<float> position)
{
    std::vector<int> used;
    for (int band = 0; band < SidechainEQ::kNumBands; ++band)
        if (! bands.isUnused (band))
            used.push_back (band);

    juce::PopupMenu menu;
    menu.addItem ("Add Band Here", bands.findUnused (SidechainBand::Bell) >= 0, false,
                  [this, position] { addBand (xToFreq (position.x), yToDb (position.y), SidechainBand::Bell); });
    menu.addSeparator();
    menu.addItem ("Copy All Bands", ! used.empty(), false,
                  [this, used] { juce::SystemClipboard::copyTextToClipboard (bands.toText (used)); });
    menu.addItem ("Paste Bands", SidechainBandEditor::isBandText (juce::SystemClipboard::getTextFromClipboard())
                                     && bands.findUnused (SidechainBand::Bell) >= 0,
                  false, [this] { pasteBands(); });
    menu.addItem ("Switch All Bands Off", ! used.empty(), false, [this, used]
    {
        const ParameterUndo::Group step (bands.getUndo());
        for (int band : used)
            bands.set (band, SidechainBandEditor::on, 0.0f);
    });
    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}
