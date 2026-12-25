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

#include <juce_audio_processors/juce_audio_processors.h>
#include "PresetData.h"
#include <atomic>
#include <memory>
#include <vector>
#include <functional>

class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& apvts);

    const std::vector<Preset>& getAllPresets() const { return allPresets; }
    std::vector<juce::String> getCategories() const;
    std::vector<const Preset*> getPresetsInCategory (const juce::String& category) const;

    void applyPreset (int presetIndex);

    // Lets the owner record a preset load as one undo step.
    using UndoableChangeHandler = std::function<void (const std::function<void()>&)>;
    void setUndoableChangeHandler (UndoableChangeHandler h) { undoableChange = std::move (h); }
    void nextPreset();
    void previousPreset();

    int getCurrentPresetIndex() const { return currentIndex; }
    juce::String getCurrentPresetName() const;

    bool saveCurrentAsPreset (const juce::String& name, const juce::String& category = "User");
    bool exportPresetToJSON (int presetIndex, const juce::File& file);
    bool importPresetFromJSON (const juce::File& file);
    bool deleteUserPreset (int presetIndex);
    void rescanUserPresets();
    juce::File getUserPresetsDirectory() const;

    // Settings on the clipboard, to carry them to another instance
    void copySettings() const;
    bool pasteSettings();

    // The settings a new instance starts with
    bool saveUserDefault() const;
    void clearUserDefault() const;
    bool hasUserDefault() const;
    void applyUserDefault();

    // Locked: loading a preset leaves the Auto Threshold switch as it is
    void setAutoThresholdLocked (bool locked) { lockAutoThreshold = locked; }
    bool isAutoThresholdLocked() const        { return lockAutoThreshold; }

    // Enhanced browser features
    void toggleFavorite (int presetIndex);
    bool isFavorite (int presetIndex) const;
    std::vector<int> searchPresets (const juce::String& query) const;
    std::vector<int> getFavoriteIndices() const;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void presetChanged() = 0;
    };

    void addListener (Listener* l)    { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::vector<Preset> allPresets;
    int currentIndex = -1;
    std::atomic<bool> lockAutoThreshold { false };

    juce::ListenerList<Listener> listeners;
    UndoableChangeHandler undoableChange;

    void rebuildPresetList();
    std::vector<Preset> loadUserPresetsFromDisk() const;
    void resetToDefaults();
    bool isGlobal (const juce::String& parameterID) const;
    std::unique_ptr<juce::XmlElement> createSettingsXml (const juce::String& name, const juce::String& category) const;
    bool applySettingsXml (const juce::XmlElement& xml);
    juce::File getUserDefaultFile() const;
    void applyPresetData (const CompressorPresetData& data);
    void applyUserPresetFromFile (const juce::File& file);
    void notifyListeners();

    juce::File getFavoritesFile() const;
    void loadFavorites();
    void saveFavorites() const;
    std::vector<juce::String> favoriteNames;
};
