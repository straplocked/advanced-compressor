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

    for (auto* sv : { &inGainL, &inGainR, &outGainL, &outGainR, &wetGainSm, &mixSm })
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
    for (auto& core : cores)
        core.prepare (rate);
    for (auto& sc : sidechainEQ)
        sc.prepare (rate);
    for (auto& ch : lookaheadBuffer)
        std::fill (ch.begin(), ch.end(), 0.0f);
    lookaheadWritePos = 0;
    applyCoreParameters();
}

void CompressorEngine::reset()
{
    for (auto& core : cores)
        core.reset();
    for (auto& sc : sidechainEQ)
        sc.reset();
    oversampler.reset();
    scOversampler.reset();
    for (auto& cp : characterProcessors)
        cp.reset();
    autoThreshold.reset();
    midiTrigger.reset();
    hostSyncPulse.reset();

    for (auto& ch : lookaheadBuffer)
        std::fill (ch.begin(), ch.end(), 0.0f);
    lookaheadWritePos = 0;
    dryDelay.reset();

    for (auto* sv : { &inGainL, &inGainR, &outGainL, &outGainR, &wetGainSm, &mixSm })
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
    return juce::jlimit (0, (int) std::ceil (Constants::kMaxLookaheadMs * 0.001 * currentSampleRate),
                         CompressorMath::msToSamples (params.lookaheadMs, currentSampleRate));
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
        for (auto& core : cores)
            core.changeSampleRateKeepingState (processingRate);
        for (auto& sc : sidechainEQ)
        {
            sc.prepare (processingRate);
            sc.reset();
        }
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
    auto behavior = getStyleBehavior (style);

    juce::ignoreUnused (behavior);
    // Style ratio scaling is clamped at 1:1 (Smooth scales by 0.7, which
    // made ratio 1.2 an expander). Shared with the knee display.
    const float effectiveKnee = StaticCurve::effectiveKnee (params.knee, params.style);
    const float effectiveRatio = StaticCurve::effectiveRatio (params.ratio, params.style);

    for (auto& core : cores)
    {
        core.setStyle (style);
        core.setThreshold (effectiveThreshold);
        core.setRatio (effectiveRatio);
        core.setKnee (effectiveKnee);
        core.setRange (params.range);
        core.setAttack (params.attackMs);
        core.setRelease (params.releaseMs);
        core.setHold (params.holdMs);
        core.setAutoRelease (params.autoRelease);
    }

    for (auto& sc : sidechainEQ)
    {
        sc.setLowCut (params.scLCFreq, params.scLCOn, params.scLCSlope);
        sc.setLowShelf (params.scLSFreq, params.scLSGain, params.scLSOn);
        sc.setBand1 (params.scBandFreq, params.scBandGain, params.scBandQ);
        sc.setBand2 (params.scBand2Freq, params.scBand2Gain, params.scBand2Q);
        sc.setHighShelf (params.scHSFreq, params.scHSGain, params.scHSOn);
        sc.setHighCut (params.scHCFreq, params.scHCOn, params.scHCSlope);
    }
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
    cachedParams = params;
    effectiveThreshold = params.threshold;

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

    autoThreshold.setEnabled (params.autoThresh);

    hostSyncPulse.setDivision (params.syncDiv);
    hostSyncPulse.setShape (params.syncShape);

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
        hostSyncPulse.processBlock (playHead, triggerBuffer.data(), numSamples);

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

    // Feed auto threshold tracker
    if (cachedParams.autoThresh)
    {
        float blockPeak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            blockPeak = std::max (blockPeak, buffer.getMagnitude (ch, 0, numSamples));
        float blockPeakDB = blockPeak > 1e-10f ? 20.0f * std::log10 (blockPeak) : -80.0f;
        autoThreshold.pushLevel (blockPeakDB);

        float offset = autoThreshold.getThresholdOffset();
        float t = juce::jlimit (-80.0f, 20.0f, cachedParams.threshold + offset);
        if (std::abs (t - effectiveThreshold) > 0.01f)
        {
            effectiveThreshold = t;
            for (auto& core : cores)
                core.setThreshold (effectiveThreshold);
        }
    }

    // Dry copy, delayed by the full plugin latency so mix/delta line up
    const int latency = getLatencySamples();
    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);
    juce::AudioBuffer<float> dry (dryBuffer.getArrayOfWritePointers(), numChannels, numSamples);
    dryDelay.process (dry, latency);

    // M/S mode routing
    const bool isMidMode   = cachedParams.stereoMode == 1;
    const bool isSideMode  = cachedParams.stereoMode == 2;
    const bool isMidToSide = cachedParams.stereoMode == 3;
    const bool isSideToMid = cachedParams.stereoMode == 4;
    const bool needMS = (isMidMode || isSideMode || isMidToSide || isSideToMid) && numChannels >= 2;

    if (needMS)
        MidSideProcessor::encode (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);

    // ---- Oversampled section ----
    juce::dsp::AudioBlock<float> hostBlock (buffer);
    auto osBlock = oversampler.upsample (hostBlock);
    const int factor = oversampler.getFactor();
    // factor is a power of two: shift/mask instead of a per-sample integer division
    const int factorShift = oversampler.getFactorIndex();
    const int factorMask = factor - 1;
    const int osSamples = (int) osBlock.getNumSamples();

    const bool useExternalSC = cachedParams.scExternal && sidechainBuffer != nullptr
                               && sidechainBuffer->getNumChannels() > 0;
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

    const float stereoLink = (isMidMode || isSideMode) ? 0.0f : juce::jlimit (0.0f, 1.0f, cachedParams.stereoLink / 100.0f);
    const int laSamples = lookaheadSamples * factor;
    const int maxLA = (int) lookaheadBuffer[0].size();

    for (int i = 0; i < osSamples; ++i)
    {
        float scL, scR;
        if (useMIDITrigger || useHostSync)
        {
            scL = scR = triggerBuffer[(size_t) (i >> factorShift)];
        }
        else
        {
            scL = scInL[i];
            scR = scInR[i];
        }

        scL = sidechainEQ[0].processSample (sanitize (scL));
        scR = numChannels >= 2 ? sidechainEQ[1].processSample (sanitize (scR)) : scL;

        if ((i & factorMask) == 0)
        {
            const int hi = i >> factorShift;
            scEQBuffer.setSample (0, hi, scL);
            if (numChannels >= 2)
                scEQBuffer.setSample (1, hi, scR);
        }

        float grL = cores[0].processSidechain (scL);
        float grR = (numChannels >= 2) ? cores[1].processSidechain (scR) : grL;

        if (numChannels >= 2 && stereoLink > 0.0f)
        {
            // Link on the larger gain change (downward: most negative)
            const float linkedGR = std::min (grL, grR);
            grL = grL + stereoLink * (linkedGR - grL);
            grR = grR + stereoLink * (linkedGR - grR);
        }

        if (isMidMode) grR = 0.0f;
        if (isSideMode) grL = 0.0f;
        if (isMidToSide) grR = grL;
        if (isSideToMid) grL = grR;

        // Linked stereo (the default) gives equal GR on both sides, and no GR
        // needs no conversion: skip the exp2 where it is redundant.
        const float gainL = grL == 0.0f ? 1.0f : MathUtils::dbToGain (grL);
        const float gainR = grR == grL ? gainL : (grR == 0.0f ? 1.0f : MathUtils::dbToGain (grR));

        // The line is written even at zero lookahead so that a later
        // lookahead change reads valid history (read == write at 0).
        {
            int readPos = lookaheadWritePos - laSamples;
            if (readPos < 0)
                readPos += maxLA;

            lookaheadBuffer[0][(size_t) lookaheadWritePos] = osL[i];
            osL[i] = lookaheadBuffer[0][(size_t) readPos] * gainL;
            if (osR != nullptr)
            {
                lookaheadBuffer[1][(size_t) lookaheadWritePos] = osR[i];
                osR[i] = lookaheadBuffer[1][(size_t) readPos] * gainR;
            }
            if (++lookaheadWritePos >= maxLA)
                lookaheadWritePos = 0;
        }

        if (std::abs (grL) > std::abs (blockGRL)) blockGRL = grL;
        if (std::abs (grR) > std::abs (blockGRR)) blockGRR = grR;
    }
    meterGRL = blockGRL;
    meterGRR = blockGRR;

    if (needMS)
        MidSideProcessor::decode (osL, osR, osSamples);

    // Character saturation at the oversampled rate (reduces aliasing)
    if (cachedParams.charMode > 0)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = osBlock.getChannelPointer ((size_t) ch);
            auto& charProc = characterProcessors[(size_t) ch];
            for (int i = 0; i < osSamples; ++i)
                data[i] = charProc.processSample (data[i]);
        }
    }

    oversampler.downsample (hostBlock);
    // ---- End oversampled section ----

    meterData.pushGainReduction (meterGRL, numChannels >= 2 ? meterGRR : meterGRL);

    // Wet gain (incl. static auto gain) and dry/wet mix (0-200 %), smoothed
    for (int i = 0; i < numSamples; ++i)
    {
        const float wg = wetGainSm.getNextValue();
        const float mx = mixSm.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* wet = buffer.getWritePointer (ch);
            const float d = dry.getSample (ch, i);
            wet[i] = d + mx * (wet[i] * wg - d);
        }
    }

    // Delta mode: what the processing removed/added, latency-aligned
    if (cachedParams.delta)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* wet = buffer.getWritePointer (ch);
            const float* d = dry.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
                wet[i] = d[i] - wet[i];
        }
    }

    // SC audition: replace output with post-EQ sidechain signal
    if (cachedParams.scAudition)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.copyFrom (ch, 0, scEQBuffer, std::min (ch, scEQBuffer.getNumChannels() - 1), 0, numSamples);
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
