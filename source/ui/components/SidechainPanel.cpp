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

#include "SidechainPanel.h"
#include "../../PluginProcessor.h"
#include "../../parameters/ParameterIDs.h"
#include "../LookAndFeel/ColourPalette.h"
#include <pfs_core/pfs_core.h>

using APVTS = juce::AudioProcessorValueTreeState;

SidechainPanel::SidechainPanel (AdvancedCompressorProcessor& p)
    : processor (p),
      apvts (p.getAPVTS()),
      level ("Level", [] (double v) { return pfs::ValueText::fixed (v, 1) + " dB"; }),
      speed ("Speed", [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      length ("Length", [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      graph (p)
{
    auto styleToggle = [this] (juce::TextButton& button, juce::Colour onColour)
    {
        button.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
        button.setColour (juce::TextButton::textColourOnId, ColourPalette::textBright());
        button.setColour (juce::TextButton::buttonOnColourId, onColour.withAlpha (0.3f));
        addAndMakeVisible (button);
    };

    triggerTitle.setFont (pfs::Fonts::getBold (11.0f));
    triggerTitle.setColour (juce::Label::textColourId, ColourPalette::textDim());
    addAndMakeVisible (triggerTitle);

    const char* names[] = { "Internal", "External", "MIDI", "Host Sync" };
    const char* helpIDs[] = { "sc.internal", "sc.external", "sc.midi", "sc.hostSync" };
    for (int i = 0; i < numSources; ++i)
    {
        auto& button = sourceButtons[(size_t) i];
        button.setButtonText (names[i]);
        button.setComponentID (helpIDs[i]);
        styleToggle (button, ColourPalette::thresholdAccent());
        button.onClick = [this, i] { setSource ((Source) i); };
    }
    const char* sourceIDs[] = { ParamIDs::kSCExternal, ParamIDs::kMIDITrigger, ParamIDs::kHostSync };
    for (size_t i = 0; i < sourceParameters.size(); ++i)
        sourceParameters[i] = std::make_unique<juce::ParameterAttachment> (*apvts.getParameter (sourceIDs[i]),
                                                                          [this, i] (float value)
                                                                          {
                                                                              sourceOn[i] = value >= 0.5f;
                                                                              updateSource();
                                                                          });

    listenButton.setClickingTogglesState (true);
    listenButton.setComponentID ("sc.listen");
    styleToggle (listenButton, ColourPalette::meterYellow());
    listenAttachment = std::make_unique<APVTS::ButtonAttachment> (apvts, ParamIDs::kSCAudition, listenButton);

    auto& midiLearn = processor.getMIDILearnManager();
    level.attach (apvts, ParamIDs::kSCLevel, midiLearn, "sc.level");
    speed.attach (apvts, ParamIDs::kSyncSpeed, midiLearn, "sc.syncSpeed");
    length.attach (apvts, ParamIDs::kSyncLength, midiLearn, "sc.syncLength");
    for (auto* knob : { &level, &speed, &length })
        addAndMakeVisible (*knob);

    auto styleCombo = [this] (juce::ComboBox& box, const juce::StringArray& items, const char* id)
    {
        box.addItemList (items, 1);
        box.setJustificationType (juce::Justification::centred);
        box.setComponentID (id);
        addAndMakeVisible (box);
    };
    styleCombo (division, ParamIDs::getSyncDivisionNames(), "sc.syncDivision");
    styleCombo (shape, ParamIDs::getSyncShapeNames(), "sc.syncShape");
    divisionAttachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, ParamIDs::kSyncDiv, division);
    shapeAttachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, ParamIDs::kSyncShape, shape);

    // EQ
    addAndMakeVisible (graph);
    graph.onSelectionChanged = [this] { attachBand(); };

    bandOn.setClickingTogglesState (true);
    bandOn.setComponentID ("sc.bandOn");
    styleToggle (bandOn, ColourPalette::thresholdAccent());
    styleCombo (bandShape, ParamIDs::getSCShapeNames(), "sc.bandShape");
    styleCombo (bandSlope, ParamIDs::getSCSlopeNames(), "sc.bandSlope");
    styleCombo (bandChannel, ParamIDs::getSCChannelNames(), "sc.bandChannel");
    bandShape.onChange = [this]
    {
        const int s = bandShape.getSelectedId() - 1;
        bandSlope.setEnabled (SidechainBand::usesSlope (s));
        bandGain.setEnabled (SidechainBand::usesGain (s));
        bandQ.setEnabled (SidechainBand::usesQ (s));
        for (auto* c : std::initializer_list<juce::Component*> { &bandSlope, &bandGain, &bandQ })
            c->setAlpha (c->isEnabled() ? 1.0f : 0.35f);
    };

    auto styleBar = [this] (juce::Slider& bar, juce::Label& label, const char* id)
    {
        bar.setSliderStyle (juce::Slider::LinearBar);
        bar.setColour (juce::Slider::trackColourId, ColourPalette::thresholdAccent().withAlpha (0.25f));
        bar.setColour (juce::Slider::textBoxTextColourId, ColourPalette::textBright());
        bar.setColour (juce::Slider::textBoxOutlineColourId, ColourPalette::gridLineStrong());
        bar.setComponentID (id);
        addAndMakeVisible (bar);
        label.setFont (pfs::Fonts::getBody (10.0f));
        label.setColour (juce::Label::textColourId, ColourPalette::textDim());
        label.setJustificationType (juce::Justification::centredRight);
        label.setBorderSize ({ 0, 0, 0, 4 });
        addAndMakeVisible (label);
    };
    styleBar (bandFreq, freqLabel, "sc.bandFreq");
    styleBar (bandGain, gainLabel, "sc.bandGain");
    styleBar (bandQ, qLabel, "sc.bandQ");

    attachBand();
    for (auto& parameter : sourceParameters)
        parameter->sendInitialUpdate();
}

SidechainPanel::~SidechainPanel() = default;

void SidechainPanel::attachBand()
{
    // The old attachments go first: they would write the new band's values
    // into the old band
    onAttachment.reset();
    bandShapeAttachment.reset();
    slopeAttachment.reset();
    channelAttachment.reset();
    freqAttachment.reset();
    gainAttachment.reset();
    qAttachment.reset();

    const auto& ids = ParamIDs::kSidechainBands[graph.getSelectedBand()];
    onAttachment = std::make_unique<APVTS::ButtonAttachment> (apvts, ids.on, bandOn);
    bandShapeAttachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, ids.shape, bandShape);
    slopeAttachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, ids.slope, bandSlope);
    channelAttachment = std::make_unique<APVTS::ComboBoxAttachment> (apvts, ids.channel, bandChannel);
    freqAttachment = std::make_unique<APVTS::SliderAttachment> (apvts, ids.freq, bandFreq);
    gainAttachment = std::make_unique<APVTS::SliderAttachment> (apvts, ids.gain, bandGain);
    qAttachment = std::make_unique<APVTS::SliderAttachment> (apvts, ids.q, bandQ);
    // Set after the attachments, which bring their own
    bandFreq.textFromValueFunction = [] (double v) { return v < 1000.0 ? juce::String (juce::roundToInt (v)) + " Hz" : pfs::ValueText::fixed (v / 1000.0, 2) + " kHz"; };
    bandFreq.valueFromTextFunction = [this] (const juce::String& t)
    {
        const float freq = SidechainBandEditor::parseFrequency (t);
        return freq > 0.0f ? (double) freq : bandFreq.getValue();
    };
    bandGain.textFromValueFunction = [] (double v) { return pfs::ValueText::fixed (v, 1) + " dB"; };
    bandQ.textFromValueFunction = [] (double v) { return juce::String (v, 2); };
    for (auto* bar : { &bandFreq, &bandGain, &bandQ })
        bar->updateText();

    bandOn.setColour (juce::TextButton::buttonOnColourId, SidechainEQDisplay::bandColour (graph.getSelectedBand()).withAlpha (0.45f));
    bandShape.onChange();
    repaint();
}

void SidechainPanel::setSource (Source source)
{
    // MIDI and host sync win over the external input, so exactly one is on
    for (size_t i = 0; i < sourceParameters.size(); ++i)
        sourceParameters[i]->setValueAsCompleteGesture ((int) i + 1 == (int) source ? 1.0f : 0.0f);
}

void SidechainPanel::updateSource()
{
    const auto [externalOn, midiOn, syncOn] = sourceOn;
    const Source source = midiOn ? midi : syncOn ? hostSync : externalOn ? external : internal;
    for (int i = 0; i < numSources; ++i)
        sourceButtons[(size_t) i].setToggleState (i == source, juce::dontSendNotification);

    for (auto* c : std::initializer_list<juce::Component*> { &division, &shape, &speed, &length })
        c->setVisible (source == hostSync);
    // Pulses and notes are not a sound: the EQ does not apply
    graph.setAlpha (source == hostSync || source == midi ? 0.4f : 1.0f);
}

void SidechainPanel::paint (juce::Graphics& g)
{
    g.setColour (ColourPalette::gridLineStrong());
    g.drawVerticalLine (kTriggerWidth, 6.0f, (float) getHeight() - 6.0f);
}

void SidechainPanel::resized()
{
    auto bounds = getLocalBounds();

    // Trigger column
    {
        auto column = bounds.removeFromLeft (kTriggerWidth).reduced (8, 4);
        triggerTitle.setBounds (column.removeFromTop (16));
        for (int row = 0; row < 2; ++row)
        {
            auto line = column.removeFromTop (22);
            sourceButtons[(size_t) row * 2].setBounds (line.removeFromLeft (line.getWidth() / 2).reduced (1));
            sourceButtons[(size_t) row * 2 + 1].setBounds (line.reduced (1));
        }
        column.removeFromTop (6);

        auto levelRow = column.removeFromTop (78);
        level.setBounds (levelRow.removeFromLeft (levelRow.getWidth() / 2));
        listenButton.setBounds (levelRow.withSizeKeepingCentre (74, 24));
        column.removeFromTop (4);

        auto combos = column.removeFromTop (22);
        division.setBounds (combos.removeFromLeft (combos.getWidth() / 2).reduced (1, 0));
        shape.setBounds (combos.reduced (1, 0));
        auto knobs = column.withHeight (juce::jmin (74, column.getHeight()));
        speed.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
        length.setBounds (knobs);
    }

    // EQ
    auto area = bounds.reduced (8, 4);
    auto strip = area.removeFromBottom (24);
    area.removeFromBottom (4);
    graph.setBounds (area);

    const float unit = (float) strip.getWidth() / 660.0f;
    auto take = [&] (int width) { return strip.removeFromLeft (juce::roundToInt ((float) width * unit)); };
    bandOn.setBounds (take (40).reduced (0, 1));
    take (6);
    bandShape.setBounds (take (128).reduced (0, 1));
    take (6);
    bandSlope.setBounds (take (84).reduced (0, 1));
    take (6);
    bandChannel.setBounds (take (74).reduced (0, 1));
    take (4);
    freqLabel.setBounds (take (34));
    bandFreq.setBounds (take (70).reduced (0, 1));
    gainLabel.setBounds (take (36));
    bandGain.setBounds (take (70).reduced (0, 1));
    qLabel.setBounds (take (24));
    bandQ.setBounds (strip.reduced (0, 1));
}
