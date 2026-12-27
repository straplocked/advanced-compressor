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
#include "../../parameters/SidechainBandEditor.h"
#include <pfs_core/pfs_core.h>
#include <array>
#include <functional>
#include <memory>
#include <set>
#include <vector>

class AdvancedCompressorProcessor;

// The sidechain EQ as a graph: the spectrum of the trigger signal, the six
// bands and their sum. The gestures are those of Advanced EQ:
//   drag a dot        frequency and gain of all selected bands
//     Shift fine, Alt one direction only, Cmd frequency and Q
//   wheel             Q, or the slope of a cut; Cmd: gain
//   Cmd/Shift-click   adds a band to the selection or takes it out
//   drag background   selects what is in the box (Shift: in addition)
//   double-click      on a dot: type values, Tab goes on to the next one
//                     elsewhere: adds a band; near the left or right edge a cut
//   Alt-click         switches bands off and on
//   Cmd-Alt-click     next shape
//   arrow keys        frequency and gain; Cmd up/down: Q
//   Cmd-A, C, V       select all, copy, paste
//   Delete            switches the selected bands off
//   right-click       menu
// One band has the focus: the controls below the graph show it. It is always
// part of the selection.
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

    /** The band with the focus. */
    int getSelectedBand() const { return selected; }
    std::vector<int> getSelectedBands() const;
    bool isSelected (int band) const { return selection[(size_t) band]; }
    /** Selects only this band. */
    void selectBand (int band) { selectBands ({ band }); }
    /** The first one gets the focus, unless a band that has it is among them. */
    void selectBands (const std::vector<int>& bandsToSelect);
    std::function<void()> onSelectionChanged;

    juce::Point<float> getDotPosition (int band) const;

    static juce::Colour bandColour (int band);

private:
    void timerCallback() override;
    void rebuildCurves();
    // Reads the band settings now instead of with the next timer tick
    void syncBands();

    void change (int band, SidechainBandEditor::Setting setting, float value);
    void changeSelected (SidechainBandEditor::Setting setting, float value);
    void dragSelection (juce::Point<float> offset, const juce::ModifierKeys& mods);
    void beginDrag (juce::Point<float> position, const juce::ModifierKeys& mods);
    void nudgeSelection (int frequencySteps, int gainSteps, int qSteps, bool fine);
    void toggleSelection();
    void toggleInSelection (int band);
    int addBand (float freq, float gain, int shape);
    void showBandMenu();
    void showBackgroundMenu (juce::Point<float> position);
    void copySelection() const;
    bool pasteBands();

    void openValueEditor (SidechainBandEditor::Setting setting);
    void commitValueEditor();
    void closeValueEditor();

    int bandAt (juce::Point<float> position) const;
    // A band that is off shows only while it is selected
    bool isBandVisible (int band) const { return isSelected (band) || curves.getBand (band).on; }
    float freqToX (float freq) const;
    float xToFreq (float x) const;
    float dbToY (float dB) const;
    float yToDb (float y) const;

    AdvancedCompressorProcessor& processor;
    SidechainBandEditor bands;
    SidechainEQ curves;                 // only for its response
    std::array<juce::Path, SidechainEQ::kNumBands> bandPaths;
    juce::Path totalPath, totalFill;

    SpectrumAnalyzer spectrum;
    pfs::SpectrumVisualiser visualiser;

    int selected = 2;
    std::array<bool, SidechainEQ::kNumBands> selection { false, false, true };
    int hovered = -1;

    // Dragging dots
    int pressed = -1;                   // the band under the mouse button
    bool pressedWasSelected = false;
    bool dragging = false;
    juce::Point<float> dragStart;
    juce::ModifierKeys dragMods;
    enum class Axis { undecided, horizontal, vertical } dragAxis = Axis::undecided;
    std::array<SidechainBand, SidechainEQ::kNumBands> bandsAtDragStart;
    std::unique_ptr<ParameterUndo::Group> dragStep;
    std::set<juce::RangedAudioParameter*> openGestures;
    float slopeWheel = 0.0f;

    // Selection box
    bool boxActive = false;
    juce::Rectangle<float> box;
    std::vector<int> selectedBeforeBox;

    struct ValueEditor : juce::TextEditor
    {
        std::function<void (bool backwards)> onTab;
        bool keyPressed (const juce::KeyPress& key) override;
    };
    std::unique_ptr<ValueEditor> valueEditor;
    SidechainBandEditor::Setting editedSetting = SidechainBandEditor::freq;
    juce::String textBeforeEdit;

    bool curvesDirty = true;

    static constexpr float kRangeDB = 18.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainEQDisplay)
};
