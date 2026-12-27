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

#include "CompressorEngine.h"
#include "StaticCurve.h"
#include "../utils/MathUtils.h"
#include <limits>

namespace
{
    constexpr double kGainSmoothingSeconds = 0.02;

    // Balance law: unity at centre, attenuates the opposite side. Continuous
    // through centre (the previous constant-power law jumped by -3 dB as soon
    // as the knob left 0).
    inline void panGains (float pan, float& left, float& right)
    {
        pan = juce::jlimit (-1.0f, 1.0f, pan);
        left  = pan > 0.0f ? 1.0f - pan : 1.0f;
        right = pan < 0.0f ? 1.0f + pan : 1.0f;
    }

    inline float sanitize (float x)
    {
        // Guards the feedback/envelope state against NaN/Inf from hostile input.
        return std::isfinite (x) ? x : 0.0f;
    }
}

CompressorEngine::CompressorEngine() = default;

void CompressorEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    currentSampleRate = sampleRate;
    currentBlockSize = juce::jmax (1, maxBlockSize);
    preparedChannels = juce::jlimit (1, 2, numChannels);

    oversampler.prepare (sampleRate, currentBlockSize, preparedChannels);
    scOversampler.prepare (sampleRate, currentBlockSize, 2);
    targetFactorIndex = juce::jlimit (0, Oversampler::kMaxFactorIndex, cachedParams.oversample);
    oversampler.setFactor (targetFactorIndex);
    scOversampler.setFactor (targetFactorIndex);

    for (auto& cp : characterProcessors)
        cp.prepare (sampleRate);
    autoThreshold.prepare (sampleRate);
    midiTrigger.prepare (sampleRate);
    hostSyncPulse.prepare (sampleRate);

    // Lookahead buffer (max 20 ms) at the highest oversampled rate
    const int maxFactor = 1 << Oversampler::kMaxFactorIndex;
    const int maxLookaheadSamples = (int) std::ceil (Constants::kMaxLookaheadMs * 0.001 * sampleRate) + 1;
    lookaheadBuffer.resize ((size_t) preparedChannels);
    for (auto& ch : lookaheadBuffer)
        ch.assign ((size_t) (maxLookaheadSamples * maxFactor + 1), 0.0f);
    lookaheadWritePos = 0;

    dryBuffer.setSize (preparedChannels, currentBlockSize);
    dryDelay.prepare (preparedChannels, maxLookaheadSamples + oversampler.getMaxLatencySamples());
    scEQBuffer.setSize (preparedChannels, currentBlockSize);
    triggerBuffer.assign ((size_t) currentBlockSize, 0.0f);

    auditionDelay.prepare (preparedChannels, dryDelay.getMaxDelay());
    appliedGain.setSize (2, currentBlockSize);
    triggerGain.assign ((size_t) currentBlockSize, 1.0f);
    for (auto& phase : dryPhase)
        phase.prepare (sampleRate);
    for (auto& line : triggerDelay)
        line.assign ((size_t) (maxLookaheadSamples * maxFactor + 1), 0.0f);

    for (auto* sv : smoothers())
        sv->reset (sampleRate, kGainSmoothingSeconds);

    meterData.prepare (sampleRate);

    transitionStep = (float) (1.0 / juce::jmax (1.0, kTransitionFadeMs * 0.001 * sampleRate));
    prepareRateDependent (oversampler.getUpsampledRate());

    hasProcessed = false;
    updateParameters (cachedParams);
    reset();
}

void CompressorEngine::prepareRateDependent (double rate)
{
    processingRate = rate;
    forEachCore ([rate] (CompressorCore& core) { core.prepare (rate); });
    sidechainEQ.prepare (rate);
    for (auto* set : { &audioBands, &triggerBands })
        for (auto& splitter : *set)
            splitter.prepare (rate);
    for (auto& line : triggerDelay)
        std::fill (line.begin(), line.end(), 0.0f);
    for (auto& ch : lookaheadBuffer)
        std::fill (ch.begin(), ch.end(), 0.0f);
    lookaheadWritePos = 0;
    applyCoreParameters();
}

template <typename Fn>
void CompressorEngine::forEachCore (Fn&& fn)
{
    for (auto& core : cores)
        fn (core);
    for (auto& band : upperCores)
        for (auto& core : band)
            fn (core);
}

// A fresh start for the three TTM bands
void CompressorEngine::resetBands()
{
    for (auto* set : { &audioBands, &triggerBands })
        for (auto& splitter : *set)
            splitter.reset();
    for (auto& phase : dryPhase)
        phase.reset();
    for (auto& band : upperCores)
        for (auto& core : band)
            core.reset();
}

void CompressorEngine::reset()
{
    forEachCore ([] (CompressorCore& core) { core.reset(); });
    resetBands();
    sidechainEQ.reset();
    for (auto& line : triggerDelay)
        std::fill (line.begin(), line.end(), 0.0f);
    auditionDelay.reset();
    pulseTonePhase = 0.0;
    numTriggerSamples = 0;
    displayTriggerDB = -100.0f;
    displayOffsetDB = 0.0f;
    oversampler.reset();
    scOversampler.reset();
    for (auto& cp : characterProcessors)
        cp.reset();
    autoThreshold.reset();
    midiTrigger.reset();

    for (auto& ch : lookaheadBuffer)
        std::fill (ch.begin(), ch.end(), 0.0f);
    lookaheadWritePos = 0;
    dryDelay.reset();

    for (auto* sv : smoothers())
        sv->setCurrentAndTargetValue (sv->getTargetValue());

    meterGRL = meterGRR = 0.0f;
    meterData.reset();

    // A reset starts a new stream: any pending latency change applies now.
    // Cleared buffers are valid history for a stream that starts from silence.
    hasProcessed = false;
    if (latencyChangePending())
        applyLatencyChange();
    samplesSinceFactorSwitch = std::numeric_limits<int>::max() / 2;
    transition = Transition::idle;
    transitionGain = 1.0f;
    transitionHold = 0;
}

int CompressorEngine::computeTargetLookahead (const CompressorParameters& params) const
{
    // With a fixed maximum the audio is always delayed by that maximum
    const float fixed = ParamIDs::getMaxLookaheadMs (params.lookaheadMax);
    return juce::jlimit (0, (int) std::ceil (Constants::kMaxLookaheadMs * 0.001 * currentSampleRate),
                         CompressorMath::msToSamples (fixed >= 0.0f ? fixed : params.lookaheadMs, currentSampleRate));
}

bool CompressorEngine::latencyChangePending() const
{
    return targetFactorIndex != oversampler.getFactorIndex() || targetLookaheadSamples != lookaheadSamples;
}

void CompressorEngine::applyLatencyChange()
{
    if (targetFactorIndex != oversampler.getFactorIndex())
    {
        // Every factor is pre-built, so this is allocation-free. The new
        // filters start from silence; the envelope keeps its GR.
        oversampler.setFactor (targetFactorIndex);
        scOversampler.setFactor (targetFactorIndex);
        processingRate = oversampler.getUpsampledRate();
        forEachCore ([this] (CompressorCore& core) { core.changeSampleRateKeepingState (processingRate); });
        sidechainEQ.prepare (processingRate);
        for (auto* set : { &audioBands, &triggerBands })
            for (auto& splitter : *set)
                splitter.prepare (processingRate);
        for (auto& line : triggerDelay)
            std::fill (line.begin(), line.end(), 0.0f);
        for (auto& ch : lookaheadBuffer)
            std::fill (ch.begin(), ch.end(), 0.0f);
        lookaheadWritePos = 0;
        applyCoreParameters();
        samplesSinceFactorSwitch = 0;
    }

    // The lookahead line and the oversampling filters only hold valid history
    // for as long as the current factor has run (the line is cleared on a
    // factor switch). Stay silent until the new path has produced a full
    // latency of real output, then fade in.
    lookaheadSamples = targetLookaheadSamples;
    transitionHold = juce::jmax (0, lookaheadSamples + oversampler.getLatencySamples() - samplesSinceFactorSwitch);
}

void CompressorEngine::applyTransitionGain (juce::AudioBuffer<float>& buffer)
{
    if (transition == Transition::idle)
        return;

    const int n = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    for (int i = 0; i < n; ++i)
    {
        switch (transition)
        {
            case Transition::fadingOut:
                transitionGain = juce::jmax (0.0f, transitionGain - transitionStep);
                break;
            case Transition::holding:
                transitionGain = 0.0f;
                if (--transitionHold <= 0)
                    transition = Transition::fadingIn;
                break;
            case Transition::fadingIn:
                transitionGain = juce::jmin (1.0f, transitionGain + transitionStep);
                if (transitionGain >= 1.0f)
                    transition = Transition::idle;
                break;
            case Transition::idle:
                break;
        }

        const float g = transitionGain * transitionGain * (3.0f - 2.0f * transitionGain);   // smoothstep
        for (int ch = 0; ch < numCh; ++ch)
            buffer.getWritePointer (ch)[i] *= g;
    }
}

void CompressorEngine::applyCoreParameters()
{
    const auto& params = cachedParams;
    auto style = static_cast<CompressorStyle> (params.style);

    // Style ratio scaling is clamped at 1:1 (Smooth scales by 0.7, which
    // made ratio 1.2 an expander). Shared with the knee display.
    const float effectiveKnee = StaticCurve::effectiveKnee (params.knee, params.style);
    const float effectiveRatio = StaticCurve::effectiveRatio (params.ratio, params.style);

    auto apply = [&] (CompressorCore& core)
    {
        core.setStyle (style, params.trueRatio);
        core.setThreshold (params.threshold);
        core.setRatio (effectiveRatio);
        core.setKnee (effectiveKnee);
        core.setRange (params.range);
        core.setAttack (params.attackMs);
        core.setRelease (params.releaseMs);
        core.setHold (params.holdMs);
        core.setAutoRelease (params.autoRelease);
    };

    if (isTTM())
        forEachCore (apply);
    else
        for (auto& core : cores)
            apply (core);

    for (int i = 0; i < SidechainEQ::kNumBands; ++i)
        sidechainEQ.setBand (i, params.scBands[(size_t) i]);
}

float CompressorEngine::computeStaticAutoGainDB (float threshold, float ratio, float knee, float range, int style)
{
    auto behavior = getStyleBehavior (static_cast<CompressorStyle> (style));
    if (behavior.upward)
        return 0.0f;
    return AutoGainComputer::computeMakeupDB (threshold,
                                              StaticCurve::effectiveRatio (ratio, style),
                                              StaticCurve::effectiveKnee (knee, style),
                                              range);
}

void CompressorEngine::updateParameters (const CompressorParameters& params)
{
    if (params.autoThresh && ! cachedParams.autoThresh)
        autoThreshold.reset();
    cachedParams = params;

    applyCoreParameters();

    // Lookahead and oversampling change the latency and the wet path. Before
    // audio runs they apply at once; during playback they are faded.
    targetFactorIndex = juce::jlimit (0, Oversampler::kMaxFactorIndex, params.oversample);
    targetLookaheadSamples = computeTargetLookahead (params);
    if (! hasProcessed)
    {
        if (latencyChangePending())
            applyLatencyChange();
        samplesSinceFactorSwitch = std::numeric_limits<int>::max() / 2;
        transition = Transition::idle;
        transitionGain = 1.0f;
    }
    else if (latencyChangePending())
    {
        if (transition != Transition::fadingOut)
            transition = Transition::fadingOut;   // continues from the current gain
    }
    else if (transition == Transition::fadingOut)
    {
        transition = Transition::fadingIn;        // change was undone before it applied
    }

    // Character processing (runs at the oversampled rate)
    auto charMode = static_cast<CharacterMode> (params.charMode);
    for (auto& cp : characterProcessors)
    {
        cp.setMode (charMode);
        cp.setDrive (params.charDrive);
    }

    hostSyncPulse.setDivision (params.syncDiv);
    hostSyncPulse.setShape (params.syncShape);
    hostSyncPulse.setSpeed (params.syncSpeed);
    hostSyncPulse.setLength (params.syncLength);

    // Smoothed gain targets
    float l, r;
    const float inG = MathUtils::dbToGain (params.inputGain);
    panGains (params.inputPan, l, r);
    inGainL.setTargetValue (inG * l);
    inGainR.setTargetValue (inG * r);

    const float outG = MathUtils::dbToGain (params.outputGain);
    panGains (params.outputPan, l, r);
    outGainL.setTargetValue (outG * l);
    outGainR.setTargetValue (outG * r);

    float wetDB = params.wetGain;
    if (params.autoGain)
        wetDB += computeStaticAutoGainDB (params.threshold, params.ratio, params.knee, params.range, params.style);
    wetGainSm.setTargetValue (MathUtils::dbToGain (wetDB));
    mixSm.setTargetValue (juce::jlimit (0.0f, 2.0f, params.mix / 100.0f));

    panGains (params.wetPan, l, r);     // mid and side, or left and right
    wetPanA.setTargetValue (l);
    wetPanB.setTargetValue (r);
    dryGainSm.setTargetValue (params.dryGain <= Constants::kMinDryGain ? 0.0f : MathUtils::dbToGain (params.dryGain));
    scLevelSm.setTargetValue (MathUtils::dbToGain (params.scLevel));
}

// Fills triggerGain: the sidechain level, and with auto threshold the gain that
// brings the trigger to a fixed level (the same as moving the threshold).
void CompressorEngine::prepareTriggerGains (const juce::AudioBuffer<float>& trigger, int numSamples, bool isPulse)
{
    const bool follow = cachedParams.autoThresh && ! isPulse;
    const int numCh = juce::jmin (2, trigger.getNumChannels());
    for (int i = 0; i < numSamples; ++i)
    {
        float g = scLevelSm.getNextValue();
        if (follow)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
                peak = std::max (peak, std::abs (sanitize (trigger.getSample (ch, i))));
            g *= autoThreshold.processSample (peak);
        }
        triggerGain[(size_t) i] = g;
    }
    displayOffsetDB.store (follow ? autoThreshold.getThresholdOffset() : 0.0f, std::memory_order_relaxed);
}

// A pulse is a level, not a sound: listening to it plays a tone that follows it.
void CompressorEngine::renderAuditionedPulse (float* output, int numSamples)
{
    const double step = 440.0 / currentSampleRate;
    for (int i = 0; i < numSamples; ++i)
    {
        output[i] = 0.25f * triggerBuffer[(size_t) i] * (float) std::sin (juce::MathConstants<double>::twoPi * pulseTonePhase);
        pulseTonePhase += step;
        pulseTonePhase -= std::floor (pulseTonePhase);
    }
}

void CompressorEngine::process (juce::AudioBuffer<float>& buffer,
                                 const juce::AudioBuffer<float>* sidechainBuffer,
                                 const juce::MidiBuffer& midiMessages,
                                 juce::AudioPlayHead* playHead)
{
    const int total = buffer.getNumSamples();
    const int numCh = juce::jmin (buffer.getNumChannels(), preparedChannels);
    if (total <= 0 || numCh <= 0)
        return;

    // Process in views of at most the prepared size (views over existing
    // memory do not allocate). A pending lookahead/oversampling change also
    // splits the block at the sample where the fade-out reaches silence.
    int start = 0;
    while (start < total)
    {
        if (transition == Transition::fadingOut && transitionGain <= 0.0f)
        {
            applyLatencyChange();
            transition = Transition::holding;
            if (transitionHold <= 0)
                transition = Transition::fadingIn;
        }

        int len = juce::jmin (currentBlockSize, total - start);
        if (transition == Transition::fadingOut)
            len = juce::jmin (len, juce::jmax (1, (int) std::ceil (transitionGain / transitionStep)));

        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), numCh, start, len);

        if (sidechainBuffer != nullptr && sidechainBuffer->getNumChannels() > 0
            && sidechainBuffer->getNumSamples() >= start + len)
        {
            juce::AudioBuffer<float> scView (const_cast<float* const*> (sidechainBuffer->getArrayOfReadPointers()),
                                             juce::jmin (2, sidechainBuffer->getNumChannels()), start, len);
            processChunk (view, &scView, midiMessages, start, playHead);
        }
        else
        {
            processChunk (view, nullptr, midiMessages, start, playHead);
        }
        start += len;
    }

    // Switch as soon as silence is reached so the new latency is reported
    // with this block.
    if (transition == Transition::fadingOut && transitionGain <= 0.0f)
    {
        applyLatencyChange();
        transition = transitionHold > 0 ? Transition::holding : Transition::fadingIn;
    }
}

void CompressorEngine::processChunk (juce::AudioBuffer<float>& buffer,
                                      const juce::AudioBuffer<float>* sidechainBuffer,
                                      const juce::MidiBuffer& midiMessages,
                                      int midiOffset,
                                      juce::AudioPlayHead* playHead)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    // Generate MIDI trigger / host sync envelopes (host rate)
    const bool useMIDITrigger = cachedParams.midiTrigger;
    const bool useHostSync = cachedParams.hostSync && ! useMIDITrigger;

    if (useMIDITrigger)
        midiTrigger.processBlock (midiMessages, triggerBuffer.data(), numSamples, midiOffset);
    else if (useHostSync)
        hostSyncPulse.processBlock (playHead, triggerBuffer.data(), numSamples, midiOffset);

    // Input gain + pan (smoothed)
    {
        float* L = buffer.getWritePointer (0);
        float* R = numChannels >= 2 ? buffer.getWritePointer (1) : nullptr;
        for (int i = 0; i < numSamples; ++i)
        {
            const float gl = inGainL.getNextValue();
            const float gr = inGainR.getNextValue();
            if (R != nullptr)
            {
                L[i] *= gl;
                R[i] *= gr;
            }
            else
            {
                L[i] *= juce::jmax (gl, gr);   // pan is meaningless in mono
            }
        }
    }

    meterData.pushInputLevel (buffer);

    // Dry copy, delayed by the full plugin latency so mix/delta line up
    const int latency = getLatencySamples();
    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);
    juce::AudioBuffer<float> dry (dryBuffer.getArrayOfWritePointers(), numChannels, numSamples);
    dryDelay.process (dry, latency);

    // The three TTM bands turn the phase around their crossovers. The dry
    // signal does the same, so that mixing the two does not comb.
    const bool ttm = isTTM();
    if (ttm && ! ttmRunning)
        resetBands();
    ttmRunning = ttm;
    if (ttm)
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = dry.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                data[i] = dryPhase[(size_t) ch].process (data[i]);
        }

    // M/S mode routing
    const bool isMidMode   = cachedParams.stereoMode == 1;
    const bool isSideMode  = cachedParams.stereoMode == 2;
    const bool isMidToSide = cachedParams.stereoMode == 3;
    const bool isSideToMid = cachedParams.stereoMode == 4;
    const bool needMS = (isMidMode || isSideMode || isMidToSide || isSideToMid) && numChannels >= 2;

    const bool useExternalSC = cachedParams.scExternal && sidechainBuffer != nullptr
                               && sidechainBuffer->getNumChannels() > 0;
    const bool usePulse = useMIDITrigger || useHostSync;
    prepareTriggerGains (useExternalSC ? *sidechainBuffer : buffer, numSamples, usePulse);

    // ---- Oversampled section ----
    juce::dsp::AudioBlock<float> hostBlock (buffer);
    auto osBlock = oversampler.upsample (hostBlock);
    const int factor = oversampler.getFactor();
    // factor is a power of two: shift/mask instead of a per-sample integer division
    const int factorShift = oversampler.getFactorIndex();
    const int factorMask = factor - 1;
    const int osSamples = (int) osBlock.getNumSamples();

    // Character saturation at the oversampled rate (reduces aliasing), before
    // or after the compression
    auto processCharacter = [&]
    {
        if (cachedParams.charMode <= 0)
            return;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = osBlock.getChannelPointer ((size_t) ch);
            auto& charProc = characterProcessors[(size_t) ch];
            for (int i = 0; i < osSamples; ++i)
                data[i] = charProc.processSample (data[i]);
        }
    };
    if (cachedParams.charPre)
        processCharacter();

    juce::dsp::AudioBlock<float> scOsBlock;
    if (useExternalSC)
    {
        juce::dsp::AudioBlock<float> scHost (const_cast<float* const*> (sidechainBuffer->getArrayOfReadPointers()),
                                             (size_t) juce::jmin (2, sidechainBuffer->getNumChannels()),
                                             (size_t) numSamples);
        scOsBlock = scOversampler.upsample (scHost);
    }

    float* osL = osBlock.getChannelPointer (0);
    float* osR = numChannels >= 2 ? osBlock.getChannelPointer (1) : nullptr;
    const float* scInL = useExternalSC ? scOsBlock.getChannelPointer (0) : osL;
    const float* scInR = useExternalSC ? (scOsBlock.getNumChannels() >= 2 ? scOsBlock.getChannelPointer (1) : scInL)
                                       : (osR != nullptr ? osR : osL);

    // Meter shows the deepest gain change of the block (not just its last sample)
    float blockGRL = 0.0f, blockGRR = 0.0f;
    float triggerPeak = 0.0f;

    const bool stereo = numChannels >= 2;
    const float stereoLink = needMS ? 0.0f : juce::jlimit (0.0f, 1.0f, cachedParams.stereoLink / 100.0f);
    const float otherShare = 1.0f - juce::jlimit (0.0f, 1.0f, cachedParams.msAmount / 100.0f);

    // Turns the gain change of each detector into the gain change of each
    // channel: linked stereo, or one of mid and side triggering.
    auto route = [&] (float& grL, float& grR)
    {
        if (! needMS)
        {
            if (stereo && stereoLink > 0.0f)
            {
                // Link on the larger gain change (downward: most negative)
                const float linkedGR = std::min (grL, grR);
                grL = grL + stereoLink * (linkedGR - grL);
                grR = grR + stereoLink * (linkedGR - grR);
            }
            return;
        }
        const float trigger = isMidMode || isMidToSide ? grL : grR;
        const bool targetIsMid = isMidMode || isSideToMid;
        grL = targetIsMid ? trigger : trigger * otherShare;
        grR = targetIsMid ? trigger * otherShare : trigger;
    };

    const int laSamples = lookaheadSamples * factor;
    const int maxLA = (int) lookaheadBuffer[0].size();
    const int usedLookahead = juce::jmin (lookaheadSamples, CompressorMath::msToSamples (cachedParams.lookaheadMs, currentSampleRate));
    const int scDelay = (lookaheadSamples - usedLookahead) * factor;
    const int maxScDelay = (int) triggerDelay[0].size();

    float ttmMeterL = meterGRL, ttmMeterR = meterGRR;

    for (int i = 0; i < osSamples; ++i)
    {
        const int hi = i >> factorShift;
        const bool hostSample = (i & factorMask) == 0;

        // Trigger: level, EQ (left/right), then mid/side
        float scL, scR;
        if (usePulse)
        {
            scL = scR = triggerBuffer[(size_t) hi] * triggerGain[(size_t) hi];
        }
        else
        {
            scL = sanitize (scInL[i]) * triggerGain[(size_t) hi];
            if (stereo)
            {
                scR = sanitize (scInR[i]) * triggerGain[(size_t) hi];
                sidechainEQ.processStereo (scL, scR);
            }
            else
            {
                scL = scR = sidechainEQ.processMono (scL);
            }
        }

        if (hostSample)
        {
            scEQBuffer.setSample (0, hi, scL);
            if (stereo)
                scEQBuffer.setSample (1, hi, scR);
        }
        triggerPeak = std::max (triggerPeak, std::max (std::abs (scL), std::abs (scR)));

        if (needMS && ! usePulse)
        {
            const float mid = 0.5f * (scL + scR);
            scR = 0.5f * (scL - scR);
            scL = mid;
        }

        // Always written, so that a later change of the delay reads valid history
        {
            triggerDelay[0][(size_t) triggerDelayPos] = scL;
            triggerDelay[1][(size_t) triggerDelayPos] = scR;
            if (scDelay > 0)
            {
                int readPos = triggerDelayPos - scDelay;
                if (readPos < 0)
                    readPos += maxScDelay;
                scL = triggerDelay[0][(size_t) readPos];
                scR = triggerDelay[1][(size_t) readPos];
            }
            if (++triggerDelayPos >= maxScDelay)
                triggerDelayPos = 0;
        }

        // Audio through the lookahead line. It is written even at zero
        // lookahead so that a later change reads valid history.
        float audioL = osL[i], audioR = stereo ? osR[i] : 0.0f;
        if (needMS)
        {
            const float mid = 0.5f * (audioL + audioR);
            audioR = 0.5f * (audioL - audioR);
            audioL = mid;
        }
        {
            int readPos = lookaheadWritePos - laSamples;
            if (readPos < 0)
                readPos += maxLA;
            lookaheadBuffer[0][(size_t) lookaheadWritePos] = audioL;
            audioL = lookaheadBuffer[0][(size_t) readPos];
            if (stereo)
            {
                lookaheadBuffer[1][(size_t) lookaheadWritePos] = audioR;
                audioR = lookaheadBuffer[1][(size_t) readPos];
            }
            if (++lookaheadWritePos >= maxLA)
                lookaheadWritePos = 0;
        }

        float grL, grR;
        if (ttm)
        {
            const auto trigL = triggerBands[0].process (scL);
            const auto trigR = stereo ? triggerBands[1].process (scR) : trigL;
            const auto bandsL = audioBands[0].process (audioL);
            const auto bandsR = stereo ? audioBands[1].process (audioR) : bandsL;

            audioL = audioR = 0.0f;
            float power = 1.0e-12f, reducedL = 1.0e-12f, reducedR = 1.0e-12f;
            for (size_t b = 0; b < bandsL.size(); ++b)
            {
                auto& bandCores = b == 0 ? cores : upperCores[b - 1];
                float gL = bandCores[0].processSidechain (trigL[b]);
                float gR = stereo ? bandCores[1].processSidechain (trigR[b]) : gL;
                route (gL, gR);
                const float linL = MathUtils::dbToGain (gL);
                const float linR = juce::exactlyEqual (gR, gL) ? linL : MathUtils::dbToGain (gR);
                audioL += bandsL[b] * linL;
                audioR += bandsR[b] * linR;

                // The meter shows the gain change of the whole signal
                if ((i & 15) == 0)
                {
                    const float p = bandCores[0].getMeanSquare() + (stereo ? bandCores[1].getMeanSquare() : 0.0f);
                    power += p;
                    reducedL += p * linL * linL;
                    reducedR += p * linR * linR;
                }
            }
            if ((i & 15) == 0)
            {
                ttmMeterL = 0.5f * MathUtils::gainToDb (reducedL / power);
                ttmMeterR = 0.5f * MathUtils::gainToDb (reducedR / power);
            }
            grL = ttmMeterL;
            grR = ttmMeterR;
        }
        else
        {
            grL = cores[0].processSidechain (scL);
            grR = stereo ? cores[1].processSidechain (scR) : grL;
            route (grL, grR);

            // Linked stereo (the default) gives equal GR on both sides, and no GR
            // needs no conversion: skip the exp2 where it is redundant.
            const float gainL = grL == 0.0f ? 1.0f : MathUtils::dbToGain (grL);
            const float gainR = juce::exactlyEqual (grR, grL) ? gainL : (juce::exactlyEqual (grR, 0.0f) ? 1.0f : MathUtils::dbToGain (grR));
            audioL *= gainL;
            audioR *= gainR;
        }

        if (needMS)
        {
            osL[i] = audioL + audioR;
            osR[i] = audioL - audioR;
        }
        else
        {
            osL[i] = audioL;
            if (stereo)
                osR[i] = audioR;
        }

        if (hostSample && cachedParams.trigAudition)
        {
            appliedGain.setSample (0, hi, MathUtils::dbToGain (grL));
            appliedGain.setSample (1, hi, MathUtils::dbToGain (grR));
        }

        if (std::abs (grL) > std::abs (blockGRL)) blockGRL = grL;
        if (std::abs (grR) > std::abs (blockGRR)) blockGRR = grR;
    }
    meterGRL = blockGRL;
    meterGRR = blockGRR;
    numTriggerSamples = numSamples;
    displayTriggerDB.store (triggerPeak > 1.0e-5f ? MathUtils::gainToDb (triggerPeak) : -100.0f, std::memory_order_relaxed);

    if (! cachedParams.charPre)
        processCharacter();

    oversampler.downsample (hostBlock);
    // ---- End oversampled section ----

    meterData.pushGainReduction (meterGRL, numChannels >= 2 ? meterGRR : meterGRL);

    // Wet gain (incl. static auto gain), wet pan, dry/wet mix (0-200 %) and
    // dry gain, all smoothed. Delta is what the processing removed or added.
    const bool panMS = ! cachedParams.wetPanLR;
    for (int i = 0; i < numSamples; ++i)
    {
        const float wg = wetGainSm.getNextValue();
        const float mx = mixSm.getNextValue();
        const float panA = wetPanA.getNextValue(), panB = wetPanB.getNextValue();
        const float dg = dryGainSm.getNextValue() * (cachedParams.delta ? 0.0f : 1.0f);

        if (numChannels >= 2 && (panA != 1.0f || panB != 1.0f))
        {
            float& l = buffer.getWritePointer (0)[i];
            float& r = buffer.getWritePointer (1)[i];
            if (panMS)
            {
                const float mid = 0.5f * (l + r) * panA, side = 0.5f * (l - r) * panB;
                l = mid + side;
                r = mid - side;
            }
            else
            {
                l *= panA;
                r *= panB;
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* wet = buffer.getWritePointer (ch);
            const float d = dry.getSample (ch, i);
            wet[i] = d + mx * (wet[i] * wg - d) + dg * d;
            if (cachedParams.delta)
                wet[i] = d - wet[i];
        }
    }

    // Listen to the trigger signal, in time with the rest of the mix
    if (cachedParams.scAudition)
    {
        if (usePulse)
        {
            renderAuditionedPulse (scEQBuffer.getWritePointer (0), numSamples);
            if (numChannels >= 2)
                scEQBuffer.copyFrom (1, 0, scEQBuffer, 0, 0, numSamples);
        }
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.copyFrom (ch, 0, scEQBuffer, ch, 0, numSamples);
        auditionDelay.process (buffer, latency);
    }
    else
    {
        // Keeps its history current for when listening starts
        auditionDelay.push (juce::AudioBuffer<float> (scEQBuffer.getArrayOfWritePointers(), numChannels, numSamples));
    }

    if (cachedParams.trigAudition && ! cachedParams.scAudition)
    {
        // Audition Triggering: the input, only as loud as it is being
        // compressed. Silent while the compressor does nothing.
        for (int i = 0; i < numSamples; ++i)
        {
            const float a = std::abs (1.0f - appliedGain.getSample (0, i));
            const float b = std::abs (1.0f - appliedGain.getSample (1, i));
            if (needMS)
            {
                const float l = dry.getSample (0, i), r = dry.getSample (1, i);
                const float mid = 0.5f * (l + r) * a, side = 0.5f * (l - r) * b;
                buffer.setSample (0, i, mid + side);
                buffer.setSample (1, i, mid - side);
            }
            else
            {
                buffer.setSample (0, i, dry.getSample (0, i) * a);
                if (numChannels >= 2)
                    buffer.setSample (1, i, dry.getSample (1, i) * b);
            }
        }
    }

    // Output gain + pan (smoothed)
    {
        float* L = buffer.getWritePointer (0);
        float* R = numChannels >= 2 ? buffer.getWritePointer (1) : nullptr;
        for (int i = 0; i < numSamples; ++i)
        {
            const float gl = outGainL.getNextValue();
            const float gr = outGainR.getNextValue();
            if (R != nullptr)
            {
                L[i] *= gl;
                R[i] *= gr;
            }
            else
            {
                L[i] *= juce::jmax (gl, gr);
            }
        }
    }

    applyTransitionGain (buffer);
    hasProcessed = true;
    if (samplesSinceFactorSwitch < std::numeric_limits<int>::max() / 2)
        samplesSinceFactorSwitch += numSamples;

    meterData.pushOutputLevel (buffer);
}

float CompressorEngine::getCurrentGR() const
{
    return std::min (meterGRL, meterGRR);
}

int CompressorEngine::getLatencySamples() const
{
    return lookaheadSamples + oversampler.getLatencySamples();
}
