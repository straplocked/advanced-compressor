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

#include "BottomControlStrip.h"
#include "../../PluginProcessor.h"
#include "../../dsp/CompressorStyle.h"
#include "../LookAndFeel/ColourPalette.h"
#include <pfs_core/pfs_core.h>

namespace
{
    juce::String dB (double v)      { return pfs::ValueText::fixed (v, 1) + " dB"; }
    juce::String percent (double v) { return juce::String (juce::roundToInt (v)) + "%"; }
    juce::String oneDecimalMs (double v) { return pfs::ValueText::fixed (v, 1) + " ms"; }

    // Attack goes down to 5 microseconds, which one decimal shows as 0
    juce::String attackText (double v) { return pfs::ValueText::fixed (v, v < 0.1 ? 3 : (v < 1.0 ? 2 : 1)) + " ms"; }
    juce::String ratioText (double v)  { return v >= 100.0 ? juce::String ("Inf:1") : pfs::ValueText::fixed (v, 1) + ":1"; }
    juce::String dryText (double v)    { return v <= Constants::kMinDryGain ? juce::String ("Off") : dB (v); }

    juce::String panText (double v, const char* low, const char* high)
    {
        const int amount = juce::roundToInt (std::abs (v) * 100.0);
        return amount == 0 ? juce::String ("C") : (v < 0.0 ? low : high) + juce::String (amount);
    }
    juce::String panLR (double v) { return panText (v, "L", "R"); }
}

BottomControlStrip::BottomControlStrip (AdvancedCompressorProcessor& p)
    : processor (p),
      sidechainPanel (p),
      threshold ("Threshold", dB), ratio ("Ratio", ratioText), attack ("Attack", attackText),
      release ("Release", [] (double v) { return juce::String (v, 0) + " ms"; }), mix ("Mix", percent), outputGain ("Output", dB),
      knee ("Knee", dB), range ("Range", dB), hold ("Hold", oneDecimalMs), lookahead ("Lookahead", oneDecimalMs),
      wetGain ("Wet", dB),
      wetPan ("Wet Pan", [this] (double v) { return wetPanMode.getSelectedId() == 2 ? panLR (v) : panText (v, "M", "S"); }),
      dryGain ("Dry", dryText), stereoLink ("Link", percent), msAmount ("M/S Amt", percent),
      inputGain ("Input", dB), inputPan ("In Pan", panLR), outputPan ("Out Pan", panLR), charDrive ("Drive", dB)
{
    auto& apvts = processor.getAPVTS();
    auto& midi = processor.getMIDILearnManager();

    int index = 0;
    for (auto* tab : { &basicTab, &advancedTab, &sidechainTab })
    {
        tab->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        tab->setColour (juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
        tab->setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
        tab->setColour (juce::TextButton::textColourOnId, ColourPalette::textBright());
        tab->onClick = [this, index] { setActiveTab (index); };
        addAndMakeVisible (*tab);
        ++index;
    }
    basicTab.setComponentID ("tab.basic");
    advancedTab.setComponentID ("tab.advanced");
    sidechainTab.setComponentID ("tab.sidechain");
    addAndMakeVisible (basicPanel);
    addAndMakeVisible (advancedPanel);
    addAndMakeVisible (sidechainPanel);

    auto addKnob = [&] (juce::Component& parent, LabelledKnob& knob, const char* parameterID, const char* helpID)
    {
        knob.attach (apvts, parameterID, midi, helpID);
        parent.addAndMakeVisible (knob);
    };
    const auto accent = ColourPalette::thresholdAccent();

    // ---- Basic ----
    addKnob (basicPanel, threshold, ParamIDs::kThreshold, "bottom.threshold");
    addKnob (basicPanel, ratio, ParamIDs::kRatio, "bottom.ratio");
    addKnob (basicPanel, attack, ParamIDs::kAttack, "bottom.attack");
    addKnob (basicPanel, release, ParamIDs::kRelease, "bottom.release");
    addKnob (basicPanel, mix, ParamIDs::kMix, "bottom.mix");
    addKnob (basicPanel, outputGain, ParamIDs::kOutputGain, "bottom.outputGain");
    basicPanel.addAndMakeVisible (thresholdRing);

    styleSelector.onChange = [this] { updateTrueRatioButton(); };
    addCombo (basicPanel, styleSelector, ParamIDs::getStyleNames(), ParamIDs::kCompStyle, "bottom.style");
    addLabel (basicPanel, styleLabel, "Style", 10.0f, juce::Justification::centred);
    addToggle (basicPanel, analyzerButton, ParamIDs::kAnalyzerOn, "bottom.analyzer", ColourPalette::spectrumPost());
    addToggle (basicPanel, autoGainButton, ParamIDs::kAutoGain, "bottom.autoGain", accent);
    addToggle (basicPanel, autoReleaseButton, ParamIDs::kAutoRelease, "bottom.autoRelease", accent);
    addToggle (basicPanel, trueRatioButton, ParamIDs::kTrueRatio, "bottom.trueRatio", accent);

    // ---- Advanced ----
    addKnob (advancedPanel, knee, ParamIDs::kKnee, "bottom.knee");
    addKnob (advancedPanel, range, ParamIDs::kRange, "bottom.range");
    addKnob (advancedPanel, hold, ParamIDs::kHold, "bottom.hold");
    addKnob (advancedPanel, lookahead, ParamIDs::kLookahead, "bottom.lookahead");
    addKnob (advancedPanel, wetGain, ParamIDs::kWetGain, "bottom.wetGain");
    addKnob (advancedPanel, wetPan, ParamIDs::kWetPan, "bottom.wetPan");
    addKnob (advancedPanel, dryGain, ParamIDs::kDryGain, "bottom.dryGain");
    addKnob (advancedPanel, stereoLink, ParamIDs::kStereoLink, "bottom.stereoLink");
    addKnob (advancedPanel, msAmount, ParamIDs::kMSAmount, "bottom.msAmount");
    addKnob (advancedPanel, inputGain, ParamIDs::kInputGain, "bottom.inputGain");
    addKnob (advancedPanel, inputPan, ParamIDs::kInputPan, "bottom.inputPan");
    addKnob (advancedPanel, outputPan, ParamIDs::kOutputPan, "bottom.outputPan");
    addKnob (advancedPanel, charDrive, ParamIDs::kCharDrive, "bottom.charDrive");
    Knob::linkInReverse (threshold.knob, charDrive.knob);
    Knob::linkInReverse (wetGain.knob, dryGain.knob);

    stereoMode.onChange = [this] { updateStereoKnob(); };
    wetPanMode.onChange = [this] { wetPan.updateText(); };
    addCombo (advancedPanel, stereoMode, ParamIDs::getStereoModeNames(), ParamIDs::kStereoMode, "bottom.stereoMode");
    addCombo (advancedPanel, wetPanMode, ParamIDs::getWetPanModeNames(), ParamIDs::kWetPanMode, "bottom.wetPanMode");
    addCombo (advancedPanel, charMode, ParamIDs::getCharacterModeNames(), ParamIDs::kCharMode, "bottom.charMode");
    addCombo (advancedPanel, charRoute, ParamIDs::getCharacterRouteNames(), ParamIDs::kCharRoute, "bottom.charRoute");
    addLabel (advancedPanel, stereoModeLabel, "Stereo", 10.0f, juce::Justification::centred);
    addLabel (advancedPanel, wetPanModeLabel, "Wet pan", 10.0f, juce::Justification::centred);
    addLabel (advancedPanel, charModeLabel, "Character", 10.0f, juce::Justification::centred);
    addLabel (advancedPanel, charRouteLabel, "Route", 10.0f, juce::Justification::centred);

    // ---- Always visible ----
    addCombo (*this, oversample, ParamIDs::getOversamplingNames(), ParamIDs::kOversample, "bottom.oversample");
    addCombo (*this, maxLookahead, ParamIDs::getMaxLookaheadNames(), ParamIDs::kLookaheadMax, "bottom.maxLookahead");
    addCombo (*this, meterScale, ParamIDs::getMeterScaleNames(), ParamIDs::kMeterScale, "bottom.meterScale");
    addLabel (*this, oversampleLabel, "OS", 11.0f, juce::Justification::centredRight);
    addLabel (*this, maxLookaheadLabel, "Max LA", 11.0f, juce::Justification::centredRight);
    addLabel (*this, meterScaleLabel, "Meter", 11.0f, juce::Justification::centredRight);
    addToggle (*this, autoThresholdButton, ParamIDs::kAutoThresh, "bottom.autoThresh", accent);
    addToggle (*this, hearTriggerButton, ParamIDs::kTrigAudition, "bottom.hearTrigger", ColourPalette::meterYellow());
    addToggle (*this, analyzerPreButton, ParamIDs::kAnalyzerPre, "bottom.analyzerPre", accent);
    autoThresholdButton.addMouseListener (&lockMenu, false);

    updateStereoKnob();
    updateTrueRatioButton();
    updateLockText();
    setActiveTab (basic);
    startTimerHz (Constants::kUITimerHz);
}

void BottomControlStrip::addToggle (juce::Component& parent, juce::TextButton& button, const char* parameterID,
                                    const char* helpID, juce::Colour onColour)
{
    button.setClickingTogglesState (true);
    button.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    button.setColour (juce::TextButton::textColourOffId, ColourPalette::textDim());
    button.setColour (juce::TextButton::buttonOnColourId, onColour.withAlpha (0.25f));
    button.setColour (juce::TextButton::textColourOnId, ColourPalette::textBright());
    button.setComponentID (helpID);
    parent.addAndMakeVisible (button);
    buttonAttachments.push_back (std::make_unique<APVTS::ButtonAttachment> (processor.getAPVTS(), parameterID, button));
}

void BottomControlStrip::addCombo (juce::Component& parent, juce::ComboBox& box, const juce::StringArray& items,
                                   const char* parameterID, const char* helpID)
{
    box.addItemList (items, 1);
    box.setJustificationType (juce::Justification::centred);
    box.setComponentID (helpID);
    parent.addAndMakeVisible (box);
    comboAttachments.push_back (std::make_unique<APVTS::ComboBoxAttachment> (processor.getAPVTS(), parameterID, box));
}

void BottomControlStrip::addLabel (juce::Component& parent, juce::Label& label, const juce::String& text, float size,
                                   juce::Justification justification)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (justification);
    label.setFont (pfs::Fonts::getBody (size));
    label.setColour (juce::Label::textColourId, size > 10.5f ? ColourPalette::axisText() : ColourPalette::textDim());
    parent.addAndMakeVisible (label);
}

void BottomControlStrip::LockMenu::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;
    auto& presets = owner.processor.getPresetManager();
    const bool locked = presets.isAutoThresholdLocked();
    juce::PopupMenu menu;
    menu.addItem (1, "Keep this setting when loading presets", true, locked);
    juce::Component::SafePointer<BottomControlStrip> safe (&owner);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&owner.autoThresholdButton), [safe, locked] (int result)
    {
        if (safe != nullptr && result == 1)
        {
            safe->processor.getPresetManager().setAutoThresholdLocked (! locked);
            safe->updateLockText();
        }
    });
}

void BottomControlStrip::updateLockText()
{
    autoThresholdButton.setButtonText (processor.getPresetManager().isAutoThresholdLocked() ? "Auto Thr *" : "Auto Thr");
}

void BottomControlStrip::updateStereoKnob()
{
    // The link applies to left and right, the amount to mid and side
    const bool midSide = stereoMode.getSelectedId() > 1;
    stereoLink.setVisible (! midSide);
    msAmount.setVisible (midSide);
}

void BottomControlStrip::updateTrueRatioButton()
{
    // The other styles always reach the dialled ratio
    const int style = styleSelector.getSelectedId() - 1;
    trueRatioButton.setEnabled (style >= 0 && getStyleBehavior (static_cast<CompressorStyle> (style)).feedback);
}

void BottomControlStrip::timerCallback()
{
    if (basicPanel.isShowing())
        thresholdRing.setLevel (processor.getCompressorEngine().getTriggerLevelDB());
}

void BottomControlStrip::setActiveTab (int tab)
{
    activeTab = tab;
    basicPanel.setVisible (tab == basic);
    advancedPanel.setVisible (tab == advanced);
    sidechainPanel.setVisible (tab == sidechain);
    basicTab.setToggleState (tab == basic, juce::dontSendNotification);
    advancedTab.setToggleState (tab == advanced, juce::dontSendNotification);
    sidechainTab.setToggleState (tab == sidechain, juce::dontSendNotification);
    if (onTabChanged)
        onTabChanged();
    repaint();
}

void BottomControlStrip::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient grad (ColourPalette::panelTop(), 0, bounds.getY(),
                               ColourPalette::panelBottom(), 0, bounds.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRect (bounds);

    g.setColour (ColourPalette::bevelLight());
    g.drawLine (0.0f, bounds.getY() + 0.5f, bounds.getRight(), bounds.getY() + 0.5f, 1.0f);
    g.setColour (ColourPalette::bevelDark());
    g.drawLine (0.0f, bounds.getY() + 1.5f, bounds.getRight(), bounds.getY() + 1.5f, 1.0f);

    // Accent under the active tab
    const juce::TextButton* tabs[] = { &basicTab, &advancedTab, &sidechainTab };
    const auto tabBounds = tabs[activeTab]->getBounds().toFloat();
    g.setColour (ColourPalette::thresholdAccent());
    g.fillRect (tabBounds.getX(), tabBounds.getBottom() - 2.0f, tabBounds.getWidth(), 2.0f);

    // Separator above the utility strip
    const float sepY = bounds.getBottom() - 30.0f;
    g.setColour (ColourPalette::gridLine().withAlpha (0.5f));
    g.drawLine (8.0f, sepY, bounds.getRight() - 8.0f, sepY, 0.5f);
}

void BottomControlStrip::resized()
{
    auto bounds = getLocalBounds();

    auto tabArea = bounds.removeFromTop (28).withSizeKeepingCentre (240, 28);
    for (auto* tab : { &basicTab, &advancedTab, &sidechainTab })
        tab->setBounds (tabArea.removeFromLeft (80));

    auto utility = bounds.removeFromBottom (30);
    basicPanel.setBounds (bounds);
    advancedPanel.setBounds (bounds);
    sidechainPanel.setBounds (bounds);

    // ---- Basic ----
    {
        const int knobW = 80, styleW = 100;
        auto row = basicPanel.getLocalBounds().withSizeKeepingCentre (knobW * 6 + styleW + 12, bounds.getHeight()).reduced (0, 4);
        threshold.setBounds (row.removeFromLeft (knobW));
        thresholdRing.setBounds (threshold.getBounds().withTrimmedTop (14).withTrimmedBottom (14));
        ratio.setBounds (row.removeFromLeft (knobW));

        auto style = row.removeFromLeft (styleW);
        styleSelector.setBounds (style.removeFromTop (26).withHeight (22).reduced (5, 0));
        styleLabel.setBounds (style.removeFromTop (14));
        for (auto* button : { &analyzerButton, &autoGainButton, &autoReleaseButton, &trueRatioButton })
            button->setBounds (style.removeFromTop (20).reduced (4, 0));

        row.removeFromLeft (4);
        attack.setBounds (row.removeFromLeft (knobW));
        release.setBounds (row.removeFromLeft (knobW));
        row.removeFromLeft (8);
        mix.setBounds (row.removeFromLeft (knobW));
        outputGain.setBounds (row.removeFromLeft (knobW));
    }

    // ---- Advanced ----
    {
        const int knobW = 55, comboW = 78, gap = 8;
        auto row = advancedPanel.getLocalBounds().withSizeKeepingCentre (knobW * 12 + comboW * 2 + gap * 2, bounds.getHeight()).reduced (0, 3);
        auto place = [&] (std::initializer_list<LabelledKnob*> knobs)
        {
            for (auto* knob : knobs)
                knob->setBounds (row.removeFromLeft (knobW));
        };
        auto placeCombos = [&] (juce::ComboBox& a, juce::Label& la, juce::ComboBox& b, juce::Label& lb)
        {
            auto column = row.removeFromLeft (comboW).reduced (3, 0).withSizeKeepingCentre (comboW - 6, 80);
            la.setBounds (column.removeFromTop (14));
            a.setBounds (column.removeFromTop (22));
            column.removeFromTop (8);
            lb.setBounds (column.removeFromTop (14));
            b.setBounds (column.removeFromTop (22));
        };

        place ({ &knee, &range, &hold, &lookahead });
        row.removeFromLeft (gap);
        place ({ &wetGain, &wetPan, &dryGain, &stereoLink });
        msAmount.setBounds (stereoLink.getBounds());
        placeCombos (stereoMode, stereoModeLabel, wetPanMode, wetPanModeLabel);
        row.removeFromLeft (gap);
        place ({ &inputGain, &inputPan, &outputPan, &charDrive });
        placeCombos (charMode, charModeLabel, charRoute, charRouteLabel);
    }

    // ---- Utility strip ----
    {
        struct Item { juce::Component* component; int width; int gapAfter; };
        const Item items[] = { { &oversampleLabel, 24, 0 }, { &oversample, 58, 12 },
                               { &maxLookaheadLabel, 48, 0 }, { &maxLookahead, 66, 12 },
                               { &autoThresholdButton, 74, 12 }, { &hearTriggerButton, 68, 12 },
                               { &meterScaleLabel, 40, 0 }, { &meterScale, 70, 12 }, { &analyzerPreButton, 38, 0 } };
        int total = 0;
        for (const auto& item : items)
            total += item.width + item.gapAfter;
        auto row = utility.withSizeKeepingCentre (total, 22);
        for (const auto& item : items)
        {
            item.component->setBounds (row.removeFromLeft (item.width));
            row.removeFromLeft (item.gapAfter);
        }
    }
}
