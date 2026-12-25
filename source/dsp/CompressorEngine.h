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

#include <juce_audio_basics/juce_audio_basics.h>
#include "CompressorCore.h"
#include "SidechainEQ.h"
#include "Oversampler.h"
#include "AutoGainComputer.h"
#include "MidSideProcessor.h"
#include "CharacterProcessor.h"
#include "AutoThreshold.h"
#include "MIDITrigger.h"
#include "HostSyncPulse.h"
#include "DelayLine.h"
#include "ThreeBandSplitter.h"
#include "../parameters/CompressorParameterAttachment.h"
#include "../metering/LevelMeterData.h"
#include <vector>
#include <array>
#include <atomic>

class CompressorEngine
{
public:
    CompressorEngine();

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void updateParameters (const CompressorParameters& params);

    // Real-time safe for any block size: blocks longer than the prepared
    // maximum are processed in sub-blocks.
    void process (juce::AudioBuffer<float>& buffer,
                  const juce::AudioBuffer<float>* sidechainBuffer,
                  const juce::MidiBuffer& midiMessages,
                  juce::AudioPlayHead* playHead);

    LevelMeterData& getMeterData() { return meterData; }
    float getCurrentGR() const;

    // Total latency in samples at the host rate (lookahead + oversampling filters).
    int getLatencySamples() const;
    int getMaxLatencySamples() const { return dryDelay.getMaxDelay(); }

    // True while a lookahead/oversampling change is being faded in or out.
    bool isLatencyTransitionActive() const { return transition != Transition::idle; }

    // Lookahead/oversampling changes during playback are faded out, applied
    // at silence, held until the new path is primed, then faded back in.
    static constexpr double kTransitionFadeMs = 10.0;

    // For the display (message thread): the trigger level in dB after level, EQ
    // and auto threshold, and how far auto threshold has moved the threshold.
    float getTriggerLevelDB() const { return displayTriggerDB.load (std::memory_order_relaxed); }
    float getThresholdOffsetDB() const { return displayOffsetDB.load (std::memory_order_relaxed); }

    // The trigger signal of the last block after the sidechain EQ, for the
    // analyzer (audio thread, right after process()).
    const juce::AudioBuffer<float>& getTriggerSignal() const { return scEQBuffer; }
    int getNumTriggerSamples() const { return numTriggerSamples; }

    // Auto gain (static, Pro-C style): makeup in dB for the current curve.
    static float computeStaticAutoGainDB (float threshold, float ratio, float knee, float range, int style);

private:
    void processChunk (juce::AudioBuffer<float>& buffer,
                       const juce::AudioBuffer<float>* sidechainBuffer,
                       const juce::MidiBuffer& midiMessages,
                       int midiOffset,
                       juce::AudioPlayHead* playHead);

    void prepareRateDependent (double processingRate);
    void applyCoreParameters();

    // Latency-changing settings (lookahead, oversampling) requested by the
    // parameters vs. the ones the audio path currently runs with.
    int computeTargetLookahead (const CompressorParameters& params) const;
    void prepareTriggerGains (const juce::AudioBuffer<float>& trigger, int numSamples, bool isPulse);
    void renderAuditionedPulse (float* output, int numSamples);
    void resetBands();
    bool isTTM() const { return cachedParams.style == (int) CompressorStyle::TTM; }
    template <typename Fn> void forEachCore (Fn&& fn);
    bool latencyChangePending() const;
    void applyLatencyChange();   // switches to the targets (at silence)
    void applyTransitionGain (juce::AudioBuffer<float>& buffer);

    enum class Transition { idle, fadingOut, holding, fadingIn };

    double currentSampleRate = 44100.0;
    double processingRate = 44100.0;  // sample rate the detector/envelope run at
    int currentBlockSize = 512;
    int preparedChannels = 2;
    int targetFactorIndex = 0;
    int targetLookaheadSamples = 0;

    Transition transition = Transition::idle;
    float transitionGain = 1.0f;   // 0..1, shaped with smoothstep when applied
    float transitionStep = 0.0f;   // per host sample
    int transitionHold = 0;        // samples of silence left before fading in
    bool hasProcessed = false;     // audio has run since prepare/reset
    int samplesSinceFactorSwitch = 0;   // host samples the current wet path has run (saturating)

    // Per-channel compressor cores (L, R)
    std::array<CompressorCore, 2> cores;
    SidechainEQ sidechainEQ;

    // TTM compresses three bands on their own. The low band uses `cores`.
    std::array<std::array<CompressorCore, 2>, ThreeBandSplitter::kNumBands - 1> upperCores;
    std::array<ThreeBandSplitter, 2> audioBands, triggerBands;
    std::array<ThreeBandPhase, 2> dryPhase;
    bool ttmRunning = false;

    Oversampler oversampler;     // main signal
    Oversampler scOversampler;   // external sidechain (same filters => same latency)
    std::array<CharacterProcessor, 2> characterProcessors;
    AutoThreshold autoThreshold;
    MIDITrigger midiTrigger;
    HostSyncPulse hostSyncPulse;

    // Lookahead delay line (runs at the oversampled rate)
    std::vector<std::vector<float>> lookaheadBuffer;
    int lookaheadWritePos = 0;
    int lookaheadSamples = 0;   // at host rate

    // Delays the trigger when a fixed maximum lookahead is longer than the
    // lookahead in use (oversampled rate)
    std::array<std::vector<float>, 2> triggerDelay;
    int triggerDelayPos = 0;

    // Dry path, delayed by the total latency so mix/delta stay aligned
    juce::AudioBuffer<float> dryBuffer;
    DelayLine dryDelay;

    // Post-SC-EQ sidechain buffer for enhanced audition (host rate)
    juce::AudioBuffer<float> scEQBuffer;
    int numTriggerSamples = 0;
    DelayLine auditionDelay;
    double pulseTonePhase = 0.0;

    // Gain per host sample that the compression applied, for Audition Triggering
    juce::AudioBuffer<float> appliedGain;

    // Trigger gain per host sample: sidechain level and auto threshold
    std::vector<float> triggerGain;

    // MIDI trigger / host sync envelope buffer (mono, host rate)
    std::vector<float> triggerBuffer;

    // Smoothed gains (zipper-free automation)
    juce::SmoothedValue<float> inGainL, inGainR, outGainL, outGainR, wetGainSm, mixSm,
                               wetPanA, wetPanB, dryGainSm, scLevelSm;
    std::array<juce::SmoothedValue<float>*, 10> smoothers()
    {
        return { &inGainL, &inGainR, &outGainL, &outGainR, &wetGainSm, &mixSm, &wetPanA, &wetPanB, &dryGainSm, &scLevelSm };
    }

    // Current parameters (cached)
    CompressorParameters cachedParams;
    std::atomic<float> displayTriggerDB { -100.0f }, displayOffsetDB { 0.0f };

    // Applied gain change (after linking / M-S routing) for metering
    float meterGRL = 0.0f, meterGRR = 0.0f;

    // Metering
    LevelMeterData meterData;
};
