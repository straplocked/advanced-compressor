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

#include "SidechainBandEditor.h"
#include "ParameterIDs.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr const char* kTextPrefix = "AdvancedCompressorSidechainBands:";
    constexpr const char* kSettingNames[] = { "on", "freq", "gain", "q", "slope", "shape", "channel" };

    const char* parameterID (int band, SidechainBandEditor::Setting setting)
    {
        const auto& ids = ParamIDs::kSidechainBands[band];
        const char* all[] = { ids.on, ids.freq, ids.gain, ids.q, ids.slope, ids.shape, ids.channel };
        return all[setting];
    }
}

juce::RangedAudioParameter* SidechainBandEditor::parameter (int band, Setting setting) const
{
    return apvts.getParameter (parameterID (band, setting));
}

float SidechainBandEditor::getValue (int band, Setting setting) const
{
    return apvts.getRawParameterValue (parameterID (band, setting))->load();
}

SidechainBand SidechainBandEditor::get (int band) const
{
    SidechainBand b;
    b.on = getValue (band, on) >= 0.5f;
    b.freq = getValue (band, freq);
    b.gain = getValue (band, gain);
    b.q = getValue (band, q);
    b.slope = juce::roundToInt (getValue (band, slope));
    b.shape = juce::roundToInt (getValue (band, shape));
    b.channel = juce::roundToInt (getValue (band, channel));
    return b;
}

void SidechainBandEditor::set (int band, Setting setting, float value)
{
    auto* p = parameter (band, setting);
    const auto& range = p->getNormalisableRange();
    const float normalised = p->convertTo0to1 (juce::jlimit (range.start, range.end, value));
    if (juce::exactlyEqual (normalised, p->getValue()))
        return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (normalised);
    p->endChangeGesture();
}

void SidechainBandEditor::reset (int band)
{
    for (int s = 0; s < numSettings; ++s)
    {
        const auto* p = parameter (band, (Setting) s);
        set (band, (Setting) s, p->convertFrom0to1 (p->getDefaultValue()));
    }
}

bool SidechainBandEditor::isUnused (int band) const
{
    const auto b = get (band);
    return ! b.on || (b.shape == SidechainBand::Bell && std::abs (b.gain) < 0.01f);
}

int SidechainBandEditor::findUnused (int shapeWanted, const std::vector<int>& except) const
{
    int found = -1;
    for (int band = 0; band < SidechainEQ::kNumBands; ++band)
    {
        if (! isUnused (band) || std::find (except.begin(), except.end(), band) != except.end())
            continue;
        if (ParamIDs::kSidechainBands[band].defaultShape == shapeWanted)
            return band;
        found = band;
    }
    return found;
}

juce::String SidechainBandEditor::toText (const std::vector<int>& bands) const
{
    juce::Array<juce::var> list;
    for (int band : bands)
    {
        auto* settings = new juce::DynamicObject();
        for (int s = 0; s < numSettings; ++s)
            settings->setProperty (kSettingNames[s], getValue (band, (Setting) s));
        list.add (juce::var (settings));
    }
    return kTextPrefix + juce::JSON::toString (list, true);
}

bool SidechainBandEditor::isBandText (const juce::String& text) { return text.startsWith (kTextPrefix); }

juce::Array<juce::var> SidechainBandEditor::parseBands (const juce::String& text)
{
    if (! isBandText (text))
        return {};
    const auto parsed = juce::JSON::parse (text.substring (juce::String (kTextPrefix).length()));
    const auto* bands = parsed.getArray();
    return bands != nullptr ? *bands : juce::Array<juce::var>();
}

void SidechainBandEditor::apply (int band, const juce::var& settings)
{
    for (int s = 0; s < numSettings; ++s)
        if (settings.hasProperty (kSettingNames[s]))
            if (const auto value = (float) settings[kSettingNames[s]]; std::isfinite (value))
                set (band, (Setting) s, value);
}

std::vector<int> SidechainBandEditor::addFromText (const juce::String& text)
{
    const ParameterUndo::Group step (undo);
    std::vector<int> added;
    for (const auto& settings : parseBands (text))
    {
        const int band = findUnused ((int) settings[kSettingNames[shape]], added);
        if (band < 0)
            break;
        apply (band, settings);
        set (band, on, 1.0f);
        added.push_back (band);
    }
    return added;
}

bool SidechainBandEditor::replaceFromText (int band, const juce::String& text)
{
    const auto bands = parseBands (text);
    if (bands.isEmpty())
        return false;
    const ParameterUndo::Group step (undo);
    apply (band, bands.getFirst());
    return true;
}

float SidechainBandEditor::parseFrequency (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();

    // A note: letter, sharp or flat, octave (A4 = 440 Hz)
    if (const int letter = juce::String ("c d ef g a b").indexOfChar (t[0]); t.isNotEmpty() && t[0] != ' ' && letter >= 0)
    {
        int semitone = letter;
        auto octave = t.substring (1);
        if (octave.startsWithChar ('#'))      { ++semitone; octave = octave.substring (1); }
        else if (octave.startsWithChar ('b')) { --semitone; octave = octave.substring (1); }
        if (! octave.containsAnyOf ("0123456789") || ! octave.containsOnly ("-0123456789"))
            return 0.0f;
        return 440.0f * std::exp2 ((float) (semitone - 9) / 12.0f + (float) (octave.getIntValue() - 4));
    }

    const auto number = t.initialSectionContainingOnly ("0123456789.");
    const auto unit = t.substring (number.length()).trim();
    if (! number.containsAnyOf ("0123456789") || ! juce::StringArray ({ "", "k", "hz", "khz" }).contains (unit))
        return 0.0f;
    return number.getFloatValue() * (unit.startsWithChar ('k') ? 1000.0f : 1.0f);
}
