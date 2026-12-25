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

#include "HeaderToolbar.h"
#include "../../PluginProcessor.h"
#include "../../parameters/ParameterIDs.h"
#include "../../midi/MIDILearnManager.h"
#include <pfs_core/pfs_core.h>

HeaderToolbar::HeaderToolbar (AdvancedCompressorProcessor& p)
    : processor (p),
      presetManager (p.getPresetManager())
{
    presetManager.addListener (this);
    auto& apvts = processor.getAPVTS();

    auto setupIconButton = [this] (juce::TextButton& button, const juce::String& id)
    {
        button.setComponentID (id);
        button.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        button.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
        addAndMakeVisible (button);
    };

    // Preset navigation
    setupIconButton (prevButton, "header.prevPreset");
    prevButton.onClick = [this] { presetManager.previousPreset(); };

    setupIconButton (nextButton, "header.nextPreset");
    nextButton.onClick = [this] { presetManager.nextPreset(); };

    presetNameButton.setComponentID ("header.presetName");
    presetNameButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    presetNameButton.setColour (juce::TextButton::textColourOffId, ColourPalette::textBright());
    presetNameButton.onClick = [this] { if (onPresetNameClicked) onPresetNameClicked(); };
    addAndMakeVisible (presetNameButton);

    setupIconButton (saveButton, "header.savePreset");
    saveButton.onClick = [this] { showSaveMenu(); };

    updatePresetName();

    // Undo / Redo
    setupIconButton (undoButton, "header.undo");
    undoButton.onClick = [this] { processor.getUndoManager().undo(); };

    setupIconButton (redoButton, "header.redo");
    redoButton.onClick = [this] { processor.getUndoManager().redo(); };

    // A/B comparison
    abButton.setComponentID ("header.abToggle");
    abButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    abButton.setColour (juce::TextButton::textColourOffId, ColourPalette::textBright());
    abButton.onClick = [this]
    {
        processor.toggleAB();
        updateABText();
    };
    addAndMakeVisible (abButton);

    copyABButton.setComponentID ("header.copyAB");
    copyABButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    copyABButton.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
    copyABButton.onClick = [this] { processor.copyToOtherSlot(); };
    addAndMakeVisible (copyABButton);

    // Delta listen mode
    deltaButton.setComponentID ("header.delta");
    deltaButton.setClickingTogglesState (true);
    deltaButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    deltaButton.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
    deltaButton.setColour (juce::TextButton::buttonOnColourId, ColourPalette::gainReduction().withAlpha (0.25f));
    deltaButton.setColour (juce::TextButton::textColourOnId, ColourPalette::textBright());
    addAndMakeVisible (deltaButton);
    deltaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, ParamIDs::kDelta, deltaButton);

    // MIDI Learn toggle
    midiLearnButton.setComponentID ("header.midiLearn");
    midiLearnButton.setClickingTogglesState (true);
    midiLearnButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    midiLearnButton.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
    midiLearnButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0x40FF4444));
    midiLearnButton.onClick = [this]
    {
        auto& learnMgr = processor.getMIDILearnManager();
        if (midiLearnButton.getToggleState())
        {
            juce::PopupMenu menu;
            struct ParamEntry { const char* id; const char* name; };
            static const ParamEntry entries[] = {
                { ParamIDs::kThreshold,  "Threshold" },
                { ParamIDs::kRatio,      "Ratio" },
                { ParamIDs::kKnee,       "Knee" },
                { ParamIDs::kRange,      "Range" },
                { ParamIDs::kAttack,     "Attack" },
                { ParamIDs::kRelease,    "Release" },
                { ParamIDs::kHold,       "Hold" },
                { ParamIDs::kInputGain,  "Input Gain" },
                { ParamIDs::kOutputGain, "Output Gain" },
                { ParamIDs::kWetGain,    "Wet Gain" },
                { ParamIDs::kMix,        "Mix" },
                { ParamIDs::kCharDrive,  "Drive" },
                { ParamIDs::kStereoLink, "Stereo Link" },
            };
            for (int i = 0; i < 13; ++i)
                menu.addItem (i + 1, entries[i].name);
            menu.addSeparator();
            menu.addItem (100, "Clear All Mappings");

            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&midiLearnButton),
                [this, &learnMgr] (int result)
                {
                    if (result >= 1 && result <= 13)
                    {
                        static const char* paramIDs[] = {
                            ParamIDs::kThreshold, ParamIDs::kRatio, ParamIDs::kKnee,
                            ParamIDs::kRange, ParamIDs::kAttack, ParamIDs::kRelease,
                            ParamIDs::kHold, ParamIDs::kInputGain, ParamIDs::kOutputGain,
                            ParamIDs::kWetGain, ParamIDs::kMix, ParamIDs::kCharDrive,
                            ParamIDs::kStereoLink
                        };
                        learnMgr.startLearning (paramIDs[result - 1]);
                    }
                    else if (result == 100)
                    {
                        learnMgr.clearAll();
                    }
                    else
                    {
                        midiLearnButton.setToggleState (false, juce::dontSendNotification);
                    }
                });
        }
        else
        {
            learnMgr.stopLearning();
        }
    };
    addAndMakeVisible (midiLearnButton);

    // Bypass and compact mode
    auto setupToggle = [this] (juce::TextButton& button, const juce::String& id, juce::Colour onColour)
    {
        button.setComponentID (id);
        button.setClickingTogglesState (true);
        button.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        button.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
        button.setColour (juce::TextButton::buttonOnColourId, onColour.withAlpha (0.35f));
        button.setColour (juce::TextButton::textColourOnId, ColourPalette::textBright());
        addAndMakeVisible (button);
    };
    setupToggle (bypassButton, "header.bypass", ColourPalette::meterRed());
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, ParamIDs::kBypass, bypassButton);
    setupToggle (compactButton, "header.compact", ColourPalette::thresholdAccent());
    compactButton.onClick = [this] { if (onCompactChanged) onCompactChanged (compactButton.getToggleState()); };

    updateABText();
}

void HeaderToolbar::updateABText()
{
    abButton.setButtonText (processor.isStateA() ? "A" : "B");
    copyABButton.setButtonText (processor.isStateA() ? "A>B" : "B>A");
}

HeaderToolbar::~HeaderToolbar()
{
    presetManager.removeListener (this);
    deltaAttachment.reset();
}

void HeaderToolbar::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient grad (ColourPalette::panelTop(), 0, bounds.getY(),
                               ColourPalette::panelBottom(), 0, bounds.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRect (bounds);

    float bottomY = bounds.getBottom();
    g.setColour (ColourPalette::bevelLight());
    g.drawLine (0.0f, bottomY - 1.5f, bounds.getRight(), bottomY - 1.5f, 1.0f);
    g.setColour (ColourPalette::bevelDark());
    g.drawLine (0.0f, bottomY - 0.5f, bounds.getRight(), bottomY - 0.5f, 1.0f);

    // Title with drop shadow (matching EQ pattern)
    g.setFont (pfs::Fonts::getTitle (17.5f));
    g.setColour (juce::Colour (0x40000000));
    g.drawText ("ADVANCED COMPRESSOR", 13, 1, 250, getHeight(), juce::Justification::centredLeft, true);
    g.setColour (ColourPalette::textBright());
    g.drawText ("ADVANCED COMPRESSOR", 12, 0, 250, getHeight(), juce::Justification::centredLeft, true);
}

void HeaderToolbar::resized()
{
    auto bounds = getLocalBounds().reduced (8, 4);

    int btnH = 22;
    int iconW = 36;

    // === Left side: title gap, then undo/redo, then A/B ===
    bounds.removeFromLeft (260); // title space

    auto undoArea = bounds.removeFromLeft (iconW);
    undoButton.setBounds (undoArea.withHeight (btnH).withCentre (undoArea.getCentre()));

    auto redoArea = bounds.removeFromLeft (iconW);
    redoButton.setBounds (redoArea.withHeight (btnH).withCentre (redoArea.getCentre()));

    bounds.removeFromLeft (6);

    auto abArea = bounds.removeFromLeft (22);
    abButton.setBounds (abArea.withHeight (btnH).withCentre (abArea.getCentre()));
    bounds.removeFromLeft (2);

    auto copyABArea = bounds.removeFromLeft (30);
    copyABButton.setBounds (copyABArea.withHeight (btnH).withCentre (copyABArea.getCentre()));

    bounds.removeFromLeft (8);

    // === Right side: Mini, MIDI, Delta, Bypass ===
    auto compactArea = bounds.removeFromRight (36);
    compactButton.setBounds (compactArea.withHeight (btnH).withCentre (compactArea.getCentre()));
    bounds.removeFromRight (4);
    auto midiArea = bounds.removeFromRight (36);
    midiLearnButton.setBounds (midiArea.withHeight (btnH).withCentre (midiArea.getCentre()));
    bounds.removeFromRight (4);

    auto deltaArea = bounds.removeFromRight (40);
    deltaButton.setBounds (deltaArea.withHeight (btnH).withCentre (deltaArea.getCentre()));
    bounds.removeFromRight (4);

    auto bypassArea = bounds.removeFromRight (50);
    bypassButton.setBounds (bypassArea.withHeight (btnH).withCentre (bypassArea.getCentre()));
    bounds.removeFromRight (4);

    // === Center: preset navigation ===
    auto presetBounds = bounds;
    auto presetArea = presetBounds.withSizeKeepingCentre (
        juce::jmin (260, presetBounds.getWidth()), presetBounds.getHeight());

    auto prevBtnArea = presetArea.removeFromLeft (24);
    prevButton.setBounds (prevBtnArea.withHeight (btnH).withCentre (prevBtnArea.getCentre()));
    presetArea.removeFromLeft (4);

    auto saveBtnArea = presetArea.removeFromRight (38);
    saveButton.setBounds (saveBtnArea.withHeight (btnH).withCentre (saveBtnArea.getCentre()));
    presetArea.removeFromRight (4);

    auto nextBtnArea = presetArea.removeFromRight (24);
    nextButton.setBounds (nextBtnArea.withHeight (btnH).withCentre (nextBtnArea.getCentre()));
    presetArea.removeFromRight (4);

    presetNameButton.setBounds (presetArea.withHeight (btnH).withCentre (presetArea.getCentre()));
}

void HeaderToolbar::presetChanged() { updatePresetName(); }
void HeaderToolbar::updatePresetName() { presetNameButton.setButtonText (presetManager.getCurrentPresetName()); }

void HeaderToolbar::showSaveMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Save as preset...");
    menu.addSeparator();
    menu.addItem (2, "Copy settings");
    menu.addItem (3, "Paste settings");
    menu.addSeparator();
    menu.addItem (4, "Start new instances with these settings");
    menu.addItem (5, "Start new instances with the factory settings", presetManager.hasUserDefault());

    juce::Component::SafePointer<HeaderToolbar> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&saveButton), [safe] (int result)
    {
        if (safe == nullptr)
            return;
        auto& presets = safe->presetManager;
        if (result == 1)      safe->showSaveDialog();
        else if (result == 2) presets.copySettings();
        else if (result == 3) presets.pasteSettings();
        else if (result == 4) presets.saveUserDefault();
        else if (result == 5) presets.clearUserDefault();
    });
}

void HeaderToolbar::showSaveDialog()
{
    auto* nameEditor = new juce::AlertWindow ("Save Preset", "Enter a name for your preset:", juce::MessageBoxIconType::NoIcon);
    nameEditor->addTextEditor ("name", presetManager.getCurrentPresetName(), "Preset name:");
    nameEditor->addButton ("Save", 1);
    nameEditor->addButton ("Cancel", 0);

    nameEditor->enterModalState (true, juce::ModalCallbackFunction::create (
        [this, nameEditor] (int result)
        {
            if (result == 1)
            {
                auto name = nameEditor->getTextEditorContents ("name");
                presetManager.saveCurrentAsPreset (name);
            }
            delete nameEditor;
        }), false);
}
