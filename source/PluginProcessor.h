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
#include <juce_dsp/juce_dsp.h>
#include <pfs_core/pfs_core.h>
#include "dsp/CompressorEngine.h"
#include "analyzer/FFTProcessor.h"
#include "parameters/CompressorParameterAttachment.h"
#include "presets/PresetManager.h"
#include "midi/MIDILearnManager.h"
#include "parameters/ParameterUndo.h"
#include "utils/Constants.h"

class AdvancedCompressorProcessor : public juce::AudioProcessor
{
public:
    AdvancedCompressorProcessor();
    ~AdvancedCompressorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Delayed audio keeps coming out for the latency after the input stops.
    double getTailLengthSeconds() const override
    {
        return getSampleRate() > 0.0 ? (double) getLatencySamples() / getSampleRate() : 0.0;
    }

    // Programs are for VST3, which has no MIDI program changes: see pfs::ProgramChange
    int getNumPrograms() override                         { return programs.getNumPrograms (wrapperType); }
    int getCurrentProgram() override                      { return programs.getCurrent(); }
    void setCurrentProgram (int index) override           { programs.receive (index); }
    const juce::String getProgramName (int index) override { return programs.getName (index); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override { trackLink.setTrackProperties (properties); }

    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (ParamIDs::kBypass); }

    pfs::TrackLink& getTrackLink() { return trackLink; }
    pfs::SettingsPublisher& getSettingsPublisher() { return *settingsPublisher; }
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostTrack; }

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    CompressorEngine& getCompressorEngine() { return compressorEngine; }
    /** Editor lifetime hooks. The spectrum analyzer FFTs only run while at
        least one editor is open, so closed instances cost no analyzer CPU. */
    void editorOpened() noexcept { openEditorCount.fetch_add (1, std::memory_order_relaxed); }
    void editorClosed() noexcept { openEditorCount.fetch_sub (1, std::memory_order_relaxed); }
    bool isEditorOpen() const noexcept { return openEditorCount.load (std::memory_order_relaxed) > 0; }

    FFTProcessor& getFFTProcessorPre()  { return fftProcessorPre; }
    FFTProcessor& getFFTProcessorPost() { return fftProcessorPost; }
    FFTProcessor& getFFTProcessorTrigger() { return fftProcessorTrigger; }
    PresetManager& getPresetManager()   { return presetManager; }
    CompressorParameterAttachment& getParameterAttachment() { return paramAttachment; }
    juce::UndoManager& getUndoManager() { return undoManager; }
    ParameterUndo& getParameterUndo() { return *parameterUndo; }
    MIDILearnManager& getMIDILearnManager() { return midiLearnManager; }

    // A/B comparison
    bool isStateA() const { return currentIsA; }
    void toggleAB();
    /** Copies the state you hear to the other slot. */
    void copyToOtherSlot();

    /** Editor size, kept with the session (0 = never set). */
    juce::Point<int> getEditorSize() const { return { editorWidth.load(), editorHeight.load() }; }
    void setEditorSize (int w, int h) { editorWidth = w; editorHeight = h; }

private:
    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    void render (juce::AudioBuffer<float>&, juce::MidiBuffer&);

    juce::UndoManager undoManager { 30000, 30 };
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presetManager;
    pfs::ProgramChange& programs = presetManager.offerProgramChange();
    CompressorEngine compressorEngine;
    CompressorParameterAttachment paramAttachment;
    MIDILearnManager midiLearnManager;

    // Host bypass: delayed by the reported latency and crossfaded, so
    // switching it never shifts the track in time or clicks.
    pfs::HostBypass hostBypass;

    std::atomic<int> openEditorCount { 0 };
    FFTProcessor fftProcessorPre;
    FFTProcessor fftProcessorPost;
    FFTProcessor fftProcessorTrigger;       // what the detector hears
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };
    std::atomic<float>* rawBypass = nullptr;

    // Undo history of user edits only (gestures and preset loads), never
    // host automation or MIDI CC. Created in the constructor body, after the
    // parameters exist.
    std::unique_ptr<ParameterUndo> parameterUndo;

    // A/B state storage (saved with the session). Guarded because hosts may
    // call get/setStateInformation off the message thread.
    static constexpr const char* kABTreeType = "ABCompare";
    juce::CriticalSection abLock;
    bool currentIsA = true;
    juce::ValueTree stateA;
    juce::ValueTree stateB;

    // Shares this track's spectrum, so that the EQ and the multiband can show
    // where it clashes with others. Never touches the audio.
    pfs::TrackLink trackLink { pfs::link::PluginKind::compressor };

    // Lets the windows of the other Advanced plugins show and change the settings
    // of this one. Goes first, because it uses everything above.
    pfs::HostTrack hostTrack;
    std::unique_ptr<pfs::SettingsPublisher> settingsPublisher;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedCompressorProcessor)
};
