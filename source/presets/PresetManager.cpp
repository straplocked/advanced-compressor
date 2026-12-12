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

#include "PresetManager.h"
#include "FactoryPresets.h"
#include "../parameters/ParameterIDs.h"
#include "../utils/Constants.h"

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& vts)
    : apvts (vts)
{
    loadFavorites();
    rebuildPresetList();
}

void PresetManager::rebuildPresetList()
{
    allPresets = FactoryPresets::getAll();
    auto userPresets = loadUserPresetsFromDisk();
    allPresets.insert (allPresets.end(), userPresets.begin(), userPresets.end());

    // Mark favorites
    for (auto& preset : allPresets)
    {
        preset.isFavorite = std::find (favoriteNames.begin(), favoriteNames.end(),
                                        preset.name) != favoriteNames.end();
    }
}

std::vector<Preset> PresetManager::loadUserPresetsFromDisk() const
{
    std::vector<Preset> userPresets;
    auto dir = getUserPresetsDirectory();
    if (! dir.isDirectory()) return userPresets;

    for (auto& file : dir.findChildFiles (juce::File::findFiles, false, "*.xml"))
    {
        Preset p;
        p.name = file.getFileNameWithoutExtension();
        p.category = "User";
        p.isFactory = false;
        p.sourceFile = file;

        // Check for wrapper format to extract category
        if (auto xml = juce::XmlDocument::parse (file))
        {
            if (xml->getTagName() == "AdvancedCompressorPreset")
            {
                auto cat = xml->getStringAttribute ("category", "User");
                if (cat.isNotEmpty())
                    p.category = cat;

                auto nameAttr = xml->getStringAttribute ("name", "");
                if (nameAttr.isNotEmpty())
                    p.name = nameAttr;
            }
        }

        userPresets.push_back (std::move (p));
    }

    std::sort (userPresets.begin(), userPresets.end(),
        [] (const Preset& a, const Preset& b) { return a.name.compareIgnoreCase (b.name) < 0; });

    return userPresets;
}

juce::File PresetManager::getUserPresetsDirectory() const
{
    auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    auto dir = appData.getChildFile ("Application Support").getChildFile ("Advanced Compressor").getChildFile ("User Presets");
#else
    auto dir = appData.getChildFile ("Advanced Compressor").getChildFile ("User Presets");
#endif
    return dir;
}

std::vector<juce::String> PresetManager::getCategories() const
{
    std::vector<juce::String> cats;
    for (auto& p : allPresets)
        if (std::find (cats.begin(), cats.end(), p.category) == cats.end())
            cats.push_back (p.category);
    return cats;
}

std::vector<const Preset*> PresetManager::getPresetsInCategory (const juce::String& category) const
{
    std::vector<const Preset*> result;
    for (auto& p : allPresets)
        if (p.category == category)
            result.push_back (&p);
    return result;
}

void PresetManager::applyPreset (int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= (int) allPresets.size()) return;

    auto& preset = allPresets[(size_t) presetIndex];

    auto load = [this, &preset]
    {
        if (! preset.isFactory && preset.sourceFile.existsAsFile())
            applyUserPresetFromFile (preset.sourceFile);
        else
        {
            resetToDefaults();
            applyPresetData (preset.data);
        }
    };

    if (undoableChange)
        undoableChange (load);
    else
        load();

    currentIndex = presetIndex;
    notifyListeners();
}

void PresetManager::applyUserPresetFromFile (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return;

    // New wrapper format: extract ParameterState child
    if (xml->getTagName() == "AdvancedCompressorPreset")
    {
        if (auto* paramXml = xml->getChildByName ("ParameterState"))
        {
            auto newState = juce::ValueTree::fromXml (*paramXml);
            if (newState.isValid())
                apvts.replaceState (newState);
        }
        return;
    }

    // Legacy format: raw APVTS ValueTree
    auto newState = juce::ValueTree::fromXml (*xml);
    if (newState.isValid())
        apvts.replaceState (newState);
}

void PresetManager::resetToDefaults()
{
    auto setParam = [this] (const char* id, float value)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    setParam (ParamIDs::kThreshold, Constants::kDefaultThreshold);
    setParam (ParamIDs::kRatio, Constants::kDefaultRatio);
    setParam (ParamIDs::kKnee, Constants::kDefaultKnee);
    setParam (ParamIDs::kRange, Constants::kDefaultRange);
    setParam (ParamIDs::kAttack, Constants::kDefaultAttack);
    setParam (ParamIDs::kRelease, Constants::kDefaultRelease);
    setParam (ParamIDs::kHold, Constants::kDefaultHold);
    setParam (ParamIDs::kLookahead, Constants::kDefaultLookahead);
    setParam (ParamIDs::kInputGain, 0.0f);
    setParam (ParamIDs::kOutputGain, 0.0f);
    setParam (ParamIDs::kWetGain, 0.0f);
    setParam (ParamIDs::kMix, 100.0f);
    setParam (ParamIDs::kCharDrive, 0.0f);
    setParam (ParamIDs::kStereoLink, 100.0f);

    if (auto* p = apvts.getParameter (ParamIDs::kCompStyle))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = apvts.getParameter (ParamIDs::kCharMode))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = apvts.getParameter (ParamIDs::kStereoMode))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = apvts.getParameter (ParamIDs::kAutoGain))
        p->setValueNotifyingHost (0.0f);
    if (auto* p = apvts.getParameter (ParamIDs::kAutoThresh))
        p->setValueNotifyingHost (0.0f);
    if (auto* p = apvts.getParameter (ParamIDs::kAutoRelease))
        p->setValueNotifyingHost (0.0f);
}

void PresetManager::applyPresetData (const CompressorPresetData& data)
{
    auto setParam = [this] (const char* id, float value)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    setParam (ParamIDs::kThreshold, data.threshold);
    setParam (ParamIDs::kRatio, data.ratio);
    setParam (ParamIDs::kKnee, data.knee);
    setParam (ParamIDs::kRange, data.range);
    setParam (ParamIDs::kAttack, data.attackMs);
    setParam (ParamIDs::kRelease, data.releaseMs);
    setParam (ParamIDs::kHold, data.holdMs);
    setParam (ParamIDs::kLookahead, data.lookaheadMs);
    setParam (ParamIDs::kInputGain, data.inputGain);
    setParam (ParamIDs::kOutputGain, data.outputGain);
    setParam (ParamIDs::kWetGain, data.wetGain);
    setParam (ParamIDs::kMix, data.mix);
    setParam (ParamIDs::kCharDrive, data.charDrive);
    setParam (ParamIDs::kStereoLink, data.stereoLink);

    if (auto* p = apvts.getParameter (ParamIDs::kCompStyle))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) data.style));
    if (auto* p = apvts.getParameter (ParamIDs::kCharMode))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) data.charMode));
    if (auto* p = apvts.getParameter (ParamIDs::kStereoMode))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) data.stereoMode));
    if (auto* p = apvts.getParameter (ParamIDs::kAutoGain))
        p->setValueNotifyingHost (data.autoGain ? 1.0f : 0.0f);
    if (auto* p = apvts.getParameter (ParamIDs::kAutoThresh))
        p->setValueNotifyingHost (data.autoThresh ? 1.0f : 0.0f);
    // Preset data predates auto release: presets load with it off.
    if (auto* p = apvts.getParameter (ParamIDs::kAutoRelease))
        p->setValueNotifyingHost (0.0f);
}

bool PresetManager::saveCurrentAsPreset (const juce::String& name, const juce::String& category)
{
    if (name.isEmpty()) return false;

    auto dir = getUserPresetsDirectory();
    dir.createDirectory();

    auto safeName = juce::File::createLegalFileName (name);
    auto file = dir.getChildFile (safeName + ".xml");

    auto state = apvts.copyState();
    auto paramXml = state.createXml();
    if (paramXml == nullptr) return false;

    // Wrap in AdvancedCompressorPreset root element with name and category
    juce::XmlElement wrapper ("AdvancedCompressorPreset");
    wrapper.setAttribute ("name", name);
    wrapper.setAttribute ("category", category.isEmpty() ? "User" : category);
    wrapper.addChildElement (new juce::XmlElement (*paramXml));
    wrapper.getChildElement (0)->setTagName ("ParameterState");

    if (! wrapper.writeTo (file)) return false;

    rebuildPresetList();

    for (int i = 0; i < (int) allPresets.size(); ++i)
    {
        if (! allPresets[(size_t) i].isFactory && allPresets[(size_t) i].name == name)
        {
            currentIndex = i;
            break;
        }
    }

    notifyListeners();
    return true;
}

bool PresetManager::deleteUserPreset (int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= (int) allPresets.size()) return false;
    auto& preset = allPresets[(size_t) presetIndex];
    if (preset.isFactory) return false;
    if (! preset.sourceFile.deleteFile()) return false;

    if (currentIndex == presetIndex) currentIndex = -1;
    else if (currentIndex > presetIndex) --currentIndex;

    rebuildPresetList();
    notifyListeners();
    return true;
}

void PresetManager::rescanUserPresets()
{
    auto currentName = getCurrentPresetName();
    rebuildPresetList();
    currentIndex = -1;
    for (int i = 0; i < (int) allPresets.size(); ++i)
    {
        if (allPresets[(size_t) i].name == currentName)
        {
            currentIndex = i;
            break;
        }
    }
    notifyListeners();
}

void PresetManager::nextPreset()
{
    if (allPresets.empty()) return;
    int next = currentIndex + 1;
    if (next >= (int) allPresets.size()) next = 0;
    applyPreset (next);
}

void PresetManager::previousPreset()
{
    if (allPresets.empty()) return;
    int prev = currentIndex - 1;
    if (prev < 0) prev = (int) allPresets.size() - 1;
    applyPreset (prev);
}

juce::String PresetManager::getCurrentPresetName() const
{
    if (currentIndex >= 0 && currentIndex < (int) allPresets.size())
        return allPresets[(size_t) currentIndex].name;
    return "Init";
}

bool PresetManager::exportPresetToJSON (int presetIndex, const juce::File& file)
{
    if (presetIndex < 0 || presetIndex >= (int) allPresets.size())
        return false;

    auto& preset = allPresets[(size_t) presetIndex];

    // If it's a user preset, load it first so APVTS has the right state
    if (! preset.isFactory && preset.sourceFile.existsAsFile())
        applyUserPresetFromFile (preset.sourceFile);

    auto* obj = new juce::DynamicObject();
    obj->setProperty ("format", "AdvancedCompressor");
    obj->setProperty ("version", 1);
    obj->setProperty ("name", preset.name);
    obj->setProperty ("category", preset.category);

    auto* params = new juce::DynamicObject();
    for (auto* param : apvts.processor.getParameters())
    {
        if (auto* rparam = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            auto id = rparam->getParameterID();
            params->setProperty (juce::Identifier (id), (double) rparam->convertFrom0to1 (rparam->getValue()));
        }
    }

    obj->setProperty ("parameters", juce::var (params));

    auto jsonText = juce::JSON::toString (juce::var (obj));
    return file.replaceWithText (jsonText);
}

bool PresetManager::importPresetFromJSON (const juce::File& file)
{
    auto jsonText = file.loadFileAsString();
    auto parsed = juce::JSON::parse (jsonText);

    if (! parsed.isObject())
        return false;

    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    if (obj->getProperty ("format").toString() != "AdvancedCompressor")
        return false;

    auto name = obj->getProperty ("name").toString();
    auto category = obj->getProperty ("category").toString();

    if (name.isEmpty())
        name = file.getFileNameWithoutExtension();

    if (category.isEmpty())
        category = "User";

    auto paramsVar = obj->getProperty ("parameters");
    if (! paramsVar.isObject())
        return false;

    auto* paramsObj = paramsVar.getDynamicObject();
    if (paramsObj == nullptr)
        return false;

    // Apply parameter values from JSON
    for (auto& prop : paramsObj->getProperties())
    {
        auto paramId = prop.name.toString();
        auto value = (float) (double) prop.value;

        if (auto* param = apvts.getParameter (paramId))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    // Save as user preset with the imported name and category
    return saveCurrentAsPreset (name, category);
}

void PresetManager::notifyListeners()
{
    listeners.call ([] (Listener& l) { l.presetChanged(); });
}

// --- Enhanced browser features ---

void PresetManager::toggleFavorite (int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= (int) allPresets.size()) return;

    auto& preset = allPresets[(size_t) presetIndex];
    preset.isFavorite = ! preset.isFavorite;

    if (preset.isFavorite)
        favoriteNames.push_back (preset.name);
    else
        favoriteNames.erase (std::remove (favoriteNames.begin(), favoriteNames.end(), preset.name),
                              favoriteNames.end());

    saveFavorites();
}

bool PresetManager::isFavorite (int presetIndex) const
{
    if (presetIndex < 0 || presetIndex >= (int) allPresets.size()) return false;
    return allPresets[(size_t) presetIndex].isFavorite;
}

std::vector<int> PresetManager::searchPresets (const juce::String& query) const
{
    std::vector<int> results;
    auto lowerQuery = query.toLowerCase();

    for (int i = 0; i < (int) allPresets.size(); ++i)
    {
        if (allPresets[(size_t) i].name.toLowerCase().contains (lowerQuery)
            || allPresets[(size_t) i].category.toLowerCase().contains (lowerQuery))
        {
            results.push_back (i);
        }
    }
    return results;
}

std::vector<int> PresetManager::getFavoriteIndices() const
{
    std::vector<int> indices;
    for (int i = 0; i < (int) allPresets.size(); ++i)
        if (allPresets[(size_t) i].isFavorite)
            indices.push_back (i);
    return indices;
}

juce::File PresetManager::getFavoritesFile() const
{
    return getUserPresetsDirectory().getChildFile (".favorites");
}

void PresetManager::loadFavorites()
{
    favoriteNames.clear();
    auto file = getFavoritesFile();
    if (! file.existsAsFile()) return;

    auto lines = file.loadFileAsString();
    juce::StringArray names;
    names.addTokens (lines, "\n", "");
    for (auto& n : names)
    {
        auto trimmed = n.trim();
        if (trimmed.isNotEmpty())
            favoriteNames.push_back (trimmed);
    }
}

void PresetManager::saveFavorites() const
{
    auto file = getFavoritesFile();
    file.getParentDirectory().createDirectory();

    juce::String content;
    for (auto& name : favoriteNames)
        content += name + "\n";

    file.replaceWithText (content);
}
