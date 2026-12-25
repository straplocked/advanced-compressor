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
#include <juce_audio_processors/juce_audio_processors.h>
#include "Knob.h"
#include "SidechainEQDisplay.h"

class AdvancedCompressorProcessor;

// What triggers the compressor: the source (the track itself, the external
// sidechain, MIDI notes or pulses in tempo), its level and its EQ.
class SidechainPanel : public juce::Component
{
public:
    explicit SidechainPanel (AdvancedCompressorProcessor& processor);
    ~SidechainPanel() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum Source { internal = 0, external, midi, hostSync, numSources };

    void setSource (Source source);
    void updateSource();
    void attachBand();

    AdvancedCompressorProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    // Trigger
    juce::Label triggerTitle { {}, "Trigger" };
    std::array<juce::TextButton, numSources> sourceButtons;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 3> sourceParameters;    // external, MIDI, host sync
    std::array<bool, 3> sourceOn {};
    juce::TextButton listenButton { "Listen" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAttachment;
    LabelledKnob level;

    // Host sync
    juce::ComboBox division, shape;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAttachment, shapeAttachment;
    LabelledKnob speed, length;

    // EQ
    SidechainEQDisplay graph;
    juce::TextButton bandOn { "On" };
    juce::ComboBox bandShape, bandSlope, bandChannel;
    juce::Slider bandFreq, bandGain, bandQ;
    juce::Label freqLabel { {}, "Freq" }, gainLabel { {}, "Gain" }, qLabel { {}, "Q" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> bandShapeAttachment, slopeAttachment, channelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAttachment, gainAttachment, qAttachment;

    static constexpr int kTriggerWidth = 196;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainPanel)
};
