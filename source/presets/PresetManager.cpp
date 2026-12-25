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
#include "../parameters/StateMigration.h"
#include <juce_gui_basics/juce_gui_basics.h>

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

// Settings that belong to the session or the screen, not to a sound. A preset
// leaves them alone.
bool PresetManager::isGlobal (const juce::String& id) const
{
    for (auto* global : { ParamIDs::kBypass, ParamIDs::kDelta, ParamIDs::kSCAudition, ParamIDs::kTrigAudition,
                          ParamIDs::kSCExternal, ParamIDs::kOversample, ParamIDs::kLookaheadMax, ParamIDs::kAnalyzerOn,
                          ParamIDs::kAnalyzerPre, ParamIDs::kCompactMode, ParamIDs::kMeterScale })
        if (id == global)
            return true;
    return lockAutoThreshold && id == ParamIDs::kAutoThresh;
}

std::unique_ptr<juce::XmlElement> PresetManager::createSettingsXml (const juce::String& name, const juce::String& category) const
{
    auto wrapper = std::make_unique<juce::XmlElement> ("AdvancedCompressorPreset");
    wrapper->setAttribute ("name", name);
    wrapper->setAttribute ("category", category.isEmpty() ? "User" : category);
    auto params = apvts.copyState().createXml();
    params->setTagName ("ParameterState");
    wrapper->addChildElement (params.release());
    return wrapper;
}

bool PresetManager::applySettingsXml (const juce::XmlElement& xml)
{
    // The wrapper holds the parameters in a child; older files are the bare state
    const auto* params = xml.hasTagName ("AdvancedCompressorPreset") ? xml.getChildByName ("ParameterState") : &xml;
    if (params == nullptr)
        return false;
    auto state = juce::ValueTree::fromXml (*params);
    if (! state.getChildWithName ("PARAM").isValid())
        return false;
    StateMigration::upgrade (state);

    resetToDefaults();
    for (const auto& child : state)
    {
        const auto id = child.getProperty ("id").toString();
        if (auto* p = apvts.getParameter (id); p != nullptr && ! isGlobal (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) child.getProperty ("value")));
    }
    return true;
}

void PresetManager::applyUserPresetFromFile (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
        applySettingsXml (*xml);
}

void PresetManager::copySettings() const
{
    juce::SystemClipboard::copyTextToClipboard (createSettingsXml ("Copied settings", "User")->toString());
}

bool PresetManager::pasteSettings()
{
    auto xml = juce::XmlDocument::parse (juce::SystemClipboard::getTextFromClipboard());
    if (xml == nullptr || ! xml->hasTagName ("AdvancedCompressorPreset"))
        return false;

    bool applied = false;
    auto load = [&] { applied = applySettingsXml (*xml); };
    if (undoableChange)
        undoableChange (load);
    else
        load();
    return applied;
}

juce::File PresetManager::getUserDefaultFile() const
{
    return getUserPresetsDirectory().getSiblingFile ("Default Settings.xml");
}

bool PresetManager::saveUserDefault() const
{
    const auto file = getUserDefaultFile();
    file.getParentDirectory().createDirectory();
    return createSettingsXml ("Default", "User")->writeTo (file);
}

void PresetManager::clearUserDefault() const { getUserDefaultFile().deleteFile(); }
bool PresetManager::hasUserDefault() const   { return getUserDefaultFile().existsAsFile(); }

void PresetManager::applyUserDefault()
{
    if (hasUserDefault())
        applyUserPresetFromFile (getUserDefaultFile());
}

void PresetManager::resetToDefaults()
{
    for (auto* parameter : apvts.processor.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (parameter); p != nullptr && ! isGlobal (p->getParameterID()))
            p->setValueNotifyingHost (p->getDefaultValue());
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
    if (auto* p = apvts.getParameter (ParamIDs::kAutoThresh); p != nullptr && ! lockAutoThreshold)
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

    if (! createSettingsXml (name, category)->writeTo (file)) return false;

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

    // Apply parameter values from JSON; what the file does not name is default
    resetToDefaults();
    if (! paramsObj->hasProperty (ParamIDs::kMSAmount))
        if (auto* p = apvts.getParameter (ParamIDs::kMSAmount))
            p->setValueNotifyingHost (p->convertTo0to1 (StateMigration::msAmountForOldMode (
                juce::roundToInt ((double) paramsObj->getProperty (ParamIDs::kStereoMode)))));
    for (auto& prop : paramsObj->getProperties())
    {
        auto paramId = prop.name.toString();
        auto value = (float) (double) prop.value;

        if (auto* param = apvts.getParameter (paramId); param != nullptr && ! isGlobal (paramId))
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
