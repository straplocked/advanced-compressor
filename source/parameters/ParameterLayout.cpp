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

#include "ParameterLayout.h"
#include "ParameterIDs.h"
#include "../utils/Constants.h"


namespace
{
    /** Compact sidechain-EQ frequency text ("80", "999", "1.2k", "12k") so the
        values fit the small knob text boxes (they used to print 999.9999390). */
    juce::AudioParameterFloatAttributes scFreqAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("Hz")
            .withStringFromValueFunction ([] (float hz, int)
            {
                if (hz >= 9950.0f) return juce::String (juce::roundToInt (hz / 1000.0f)) + "k";
                if (hz >= 999.5f)  return juce::String (hz / 1000.0f, 1) + "k";
                return juce::String (juce::roundToInt (hz));
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                auto t = text.trim().toLowerCase();
                const bool kilo = t.containsChar ('k');
                return t.retainCharacters ("0123456789.").getFloatValue() * (kilo ? 1000.0f : 1.0f);
            });
    }

    /** One-decimal dB text without "-0.0". */
    juce::AudioParameterFloatAttributes scGainAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float db, int)
            {
                auto t = juce::String (db, 1);
                return t.startsWithChar ('-') && ! t.containsAnyOf ("123456789") ? t.substring (1) : t;
            });
    }

    /** Dry gain: the bottom of the range is off. */
    juce::AudioParameterFloatAttributes dryGainAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float db, int)
            {
                return db <= Constants::kMinDryGain ? juce::String ("-inf") : juce::String (db, 1);
            })
            .withValueFromStringFunction ([] (const juce::String& text)
            {
                return text.containsIgnoreCase ("inf") ? Constants::kMinDryGain : text.getFloatValue();
            });
    }
}

namespace ParameterLayout
{

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // ---- Dynamics ----

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kThreshold, 1 },
        "Threshold",
        juce::NormalisableRange<float> (Constants::kMinThreshold, Constants::kMaxThreshold, 0.1f, 1.0f),
        Constants::kDefaultThreshold));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kRatio, 1 },
        "Ratio",
        juce::NormalisableRange<float> (Constants::kMinRatio, Constants::kMaxRatio, 0.01f, 0.3f),
        Constants::kDefaultRatio));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kKnee, 1 },
        "Knee",
        juce::NormalisableRange<float> (Constants::kMinKnee, Constants::kMaxKnee, 0.1f, 0.5f),
        Constants::kDefaultKnee));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kRange, 1 },
        "Range",
        juce::NormalisableRange<float> (Constants::kMinRange, Constants::kMaxRange, 0.1f, 0.5f),
        Constants::kDefaultRange));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kAttack, 1 },
        "Attack",
        juce::NormalisableRange<float> (Constants::kMinAttack, Constants::kMaxAttack, 0.001f, 0.3f),
        Constants::kDefaultAttack));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kRelease, 1 },
        "Release",
        juce::NormalisableRange<float> (Constants::kMinRelease, Constants::kMaxRelease, 0.1f, 0.3f),
        Constants::kDefaultRelease));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kHold, 1 },
        "Hold",
        juce::NormalisableRange<float> (Constants::kMinHold, Constants::kMaxHold, 0.1f, 0.4f),
        Constants::kDefaultHold));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kLookahead, 1 },
        "Lookahead",
        juce::NormalisableRange<float> (Constants::kMinLookahead, Constants::kMaxLookahead, 0.01f, 0.5f),
        Constants::kDefaultLookahead));

    // ---- Character ----

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kCharMode, 1 },
        "Character",
        ParamIDs::getCharacterModeNames(),
        0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kCharDrive, 1 },
        "Drive",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f),
        0.0f));

    // ---- Auto Threshold ----

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kAutoThresh, 1 },
        "Auto Threshold",
        false));

    // ---- Style ----

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kCompStyle, 1 },
        "Style",
        ParamIDs::getStyleNames(),
        0));

    // ---- Gain/Mix ----

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kInputGain, 1 },
        "Input Gain",
        juce::NormalisableRange<float> (Constants::kMinGainDB, Constants::kMaxGainDB, 0.01f),
        0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kInputPan, 1 },
        "Input Pan",
        juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f),
        0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kOutputGain, 1 },
        "Output Gain",
        juce::NormalisableRange<float> (Constants::kMinGainDB, Constants::kMaxGainDB, 0.01f),
        0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kOutputPan, 1 },
        "Output Pan",
        juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f),
        0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kWetGain, 1 },
        "Wet Gain",
        juce::NormalisableRange<float> (Constants::kMinGainDB, Constants::kMaxGainDB, 0.01f),
        0.0f));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kAutoGain, 1 },
        "Auto Gain",
        false));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kMix, 1 },
        "Mix",
        juce::NormalisableRange<float> (0.0f, 200.0f, 0.1f),
        100.0f));

    // ---- Sidechain ----

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCExternal, 1 },
        "SC External",
        false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCAudition, 1 },
        "SC Audition",
        false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kDelta, 1 },
        "Delta",
        false));

    // SC Low Cut
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCLCFreq, 1 },
        "SC Low Cut",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        20.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCLCOn, 1 },
        "SC LC On",
        false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kSCLCSlope, 1 },
        "SC LC Slope",
        ParamIDs::getSCSlopeNames(),
        1));  // default 12 dB/oct

    // SC Low Shelf
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCLSFreq, 1 },
        "SC Low Shelf Freq",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        200.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCLSGain, 1 },
        "SC Low Shelf Gain",
        juce::NormalisableRange<float> (-15.0f, 15.0f, 0.1f),
        0.0f, scGainAttributes()));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCLSOn, 1 },
        "SC LS On",
        false));

    // SC Band 1
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBandFreq, 1 },
        "SC Band Freq",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        1000.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBandGain, 1 },
        "SC Band Gain",
        juce::NormalisableRange<float> (-15.0f, 15.0f, 0.1f),
        0.0f, scGainAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBandQ, 1 },
        "SC Band Q",
        juce::NormalisableRange<float> (0.1f, 10.0f, 0.01f, 0.4f),
        1.0f));

    // SC Band 2
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBand2Freq, 1 },
        "SC Band 2 Freq",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        3000.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBand2Gain, 1 },
        "SC Band 2 Gain",
        juce::NormalisableRange<float> (-15.0f, 15.0f, 0.1f),
        0.0f, scGainAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCBand2Q, 1 },
        "SC Band 2 Q",
        juce::NormalisableRange<float> (0.1f, 10.0f, 0.01f, 0.4f),
        1.0f));

    // SC High Shelf
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCHSFreq, 1 },
        "SC High Shelf Freq",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        8000.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCHSGain, 1 },
        "SC High Shelf Gain",
        juce::NormalisableRange<float> (-15.0f, 15.0f, 0.1f),
        0.0f, scGainAttributes()));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCHSOn, 1 },
        "SC HS On",
        false));

    // SC High Cut
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kSCHCFreq, 1 },
        "SC High Cut",
        juce::NormalisableRange<float> (Constants::kMinSCFreq, Constants::kMaxSCFreq, 0.0f, 0.25f),
        20000.0f, scFreqAttributes()));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kSCHCOn, 1 },
        "SC HC On",
        false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kSCHCSlope, 1 },
        "SC HC Slope",
        ParamIDs::getSCSlopeNames(),
        1));  // default 12 dB/oct

    // ---- Stereo ----

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::kStereoLink, 1 },
        "Stereo Link",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        100.0f));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kStereoMode, 1 },
        "Stereo Mode",
        ParamIDs::getStereoModeNames(),
        0));

    // ---- MIDI Trigger / Host Sync ----

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kMIDITrigger, 1 },
        "MIDI Trigger",
        false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kHostSync, 1 },
        "Host Sync",
        false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kSyncDiv, 1 },
        "Sync Division",
        ParamIDs::getSyncDivisionNames(),
        2));  // default 1/4

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kSyncShape, 1 },
        "Sync Shape",
        ParamIDs::getSyncShapeNames(),
        0));  // default Square

    // ---- Display/Global ----

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kAnalyzerOn, 1 },
        "Analyzer",
        true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kAnalyzerPre, 1 },
        "Analyzer Pre",
        false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kOversample, 1 },
        "Oversampling",
        ParamIDs::getOversamplingNames(),
        0));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kCompactMode, 1 },
        "Compact Mode",
        false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::kMeterScale, 1 },
        "Meter Scale",
        ParamIDs::getMeterScaleNames(),
        Constants::kDefaultMeterScaleIndex));

    // ---- Added after 0.1: appended so existing parameter order is unchanged ----

    // Auto release (Pro-C 2 style). Off by default so saved sessions sound the same.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kAutoRelease, 1 },
        "Auto Release",
        false));

    // ---- Pro-C 3 parity: appended, and every default leaves old sessions as they were ----

    auto addFloat = [&layout] (const char* id, const juce::String& name, juce::NormalisableRange<float> range,
                               float def, juce::AudioParameterFloatAttributes attributes = {})
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def, attributes));
    };
    auto addBool = [&layout] (const char* id, const juce::String& name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };
    auto addChoice = [&layout] (const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };

    addBool (ParamIDs::kBypass, "Bypass", false);
    addFloat (ParamIDs::kSCLevel, "SC Level", { -Constants::kMaxSCLevel, Constants::kMaxSCLevel, 0.1f }, 0.0f, scGainAttributes());
    addBool (ParamIDs::kTrigAudition, "Audition Triggering", false);
    addFloat (ParamIDs::kDryGain, "Dry Gain", { Constants::kMinDryGain, Constants::kMaxGainDB, 0.1f, 1.6f },
              Constants::kMinDryGain, dryGainAttributes());
    addFloat (ParamIDs::kWetPan, "Wet Pan", { -1.0f, 1.0f, 0.01f }, 0.0f);
    addChoice (ParamIDs::kWetPanMode, "Wet Pan Mode", ParamIDs::getWetPanModeNames(), 0);
    addChoice (ParamIDs::kCharRoute, "Character Routing", ParamIDs::getCharacterRouteNames(), 0);
    addChoice (ParamIDs::kLookaheadMax, "Maximum Lookahead", ParamIDs::getMaxLookaheadNames(), 0);
    addFloat (ParamIDs::kMSAmount, "M/S Amount", { 0.0f, 100.0f, 0.1f }, 100.0f);
    addFloat (ParamIDs::kSyncSpeed, "Sync Speed", { 50.0f, 200.0f, 0.1f, 0.63f }, 100.0f);
    addFloat (ParamIDs::kSyncLength, "Sync Length", { 1.0f, 100.0f, 0.1f }, 50.0f);

    // What the sidechain EQ bands did not have yet
    auto isOld = [] (const char* id)
    {
        for (auto* old : { ParamIDs::kSCLCOn, ParamIDs::kSCLCSlope, ParamIDs::kSCLSOn, ParamIDs::kSCLSGain,
                           ParamIDs::kSCBandGain, ParamIDs::kSCBandQ, ParamIDs::kSCBand2Gain, ParamIDs::kSCBand2Q,
                           ParamIDs::kSCHSOn, ParamIDs::kSCHSGain, ParamIDs::kSCHCOn, ParamIDs::kSCHCSlope })
            if (juce::String (id) == old)
                return true;
        return false;
    };
    for (const auto& band : ParamIDs::kSidechainBands)
    {
        const juce::String name (band.name);
        const bool shelf = band.defaultShape == 1 || band.defaultShape == 2;
        if (! isOld (band.on))     addBool (band.on, name + " On", true);
        if (! isOld (band.gain))   addFloat (band.gain, name + " Gain", { -15.0f, 15.0f, 0.1f }, 0.0f, scGainAttributes());
        if (! isOld (band.q))      addFloat (band.q, name + " Q", { 0.1f, 10.0f, 0.0f, 0.4f }, shelf ? 0.7071f : 1.0f);
        if (! isOld (band.slope))  addChoice (band.slope, name + " Slope", ParamIDs::getSCSlopeNames(), 1);
        addChoice (band.shape, name + " Shape", ParamIDs::getSCShapeNames(), band.defaultShape);
        addChoice (band.channel, name + " Channel", ParamIDs::getSCChannelNames(), 0);
    }

    // Feedback styles reach the dialled ratio. Off by default so saved sessions sound the same.
    addBool (ParamIDs::kTrueRatio, "True Ratio", false);

    return layout;
}

} // namespace ParameterLayout
