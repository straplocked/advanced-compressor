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
#include "../../analyzer/SpectrumAnalyzer.h"
#include "../../dsp/SidechainEQ.h"
#include <pfs_core/pfs_core.h>
#include <array>
#include <functional>

class AdvancedCompressorProcessor;

// The sidechain EQ as a graph: the spectrum of the trigger signal, the six
// bands and their sum. Bands are edited right in the graph:
//   drag a dot       frequency and gain (Shift: fine)
//   wheel            Q, or the slope of a cut
//   double-click     adds a band; near the left or right edge a cut
//   Alt-click        switches a band off and on
//   Delete           switches the selected band off
//   right-click      shape, slope, channel, reset
class SidechainEQDisplay : public juce::Component,
                           private juce::Timer
{
public:
    explicit SidechainEQDisplay (AdvancedCompressorProcessor& processor);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool keyPressed (const juce::KeyPress& key) override;

    int getSelectedBand() const { return selected; }
    void selectBand (int band);
    std::function<void()> onSelectionChanged;

    static juce::Colour bandColour (int band);

private:
    void timerCallback() override;
    void rebuildCurves();
    void setParameter (const char* id, float value, bool asGesture = true);
    juce::RangedAudioParameter* parameter (const char* id) const;
    void addBandAt (juce::Point<float> position);
    void resetBand (int band);
    void showBandMenu (int band);

    juce::Point<float> dotPosition (int band) const;
    int bandAt (juce::Point<float> position) const;
    // A band that is off shows only while it is selected
    bool isBandVisible (int band) const { return band == selected || curves.getBand (band).on; }
    float freqToX (float freq) const;
    float xToFreq (float x) const;
    float dbToY (float dB) const;
    float yToDb (float y) const;

    AdvancedCompressorProcessor& processor;
    SidechainEQ curves;                 // only for its response
    std::array<juce::Path, SidechainEQ::kNumBands> bandPaths;
    juce::Path totalPath, totalFill;

    SpectrumAnalyzer spectrum;
    pfs::SpectrumVisualiser visualiser;

    int selected = 2;
    int hovered = -1;
    bool dragging = false;
    juce::Point<float> dragStart;
    bool curvesDirty = true;

    static constexpr float kRangeDB = 18.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainEQDisplay)
};
