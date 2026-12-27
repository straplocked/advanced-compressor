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
#include "ParameterIDs.h"
#include "../dsp/SidechainEQ.h"
#include "../utils/Constants.h"
#include <array>

inline std::array<SidechainBand, SidechainEQ::kNumBands> defaultSidechainBands()
{
    return { { { false, 20.0f,    0.0f, 1.0f,    1, SidechainBand::LowCut,    0 },
               { false, 200.0f,   0.0f, 0.7071f, 1, SidechainBand::LowShelf,  0 },
               { true,  1000.0f,  0.0f, 1.0f,    1, SidechainBand::Bell,      0 },
               { true,  3000.0f,  0.0f, 1.0f,    1, SidechainBand::Bell,      0 },
               { false, 8000.0f,  0.0f, 0.7071f, 1, SidechainBand::HighShelf, 0 },
               { false, 20000.0f, 0.0f, 1.0f,    1, SidechainBand::HighCut,   0 } } };
}

struct CompressorParameters
{
    float threshold   = -20.0f;
    float ratio       = 4.0f;
    float knee        = 6.0f;
    float range       = 60.0f;
    float attackMs    = 10.0f;
    float releaseMs   = 100.0f;
    float holdMs      = 0.0f;
    float lookaheadMs = 0.0f;
    int   lookaheadMax = 0;       // getMaxLookaheadNames(): 0 = latency follows the knob
    bool  autoRelease = false;
    bool  trueRatio = false;
    int   style       = 0;

    float inputGain   = 0.0f;
    float inputPan    = 0.0f;
    float outputGain  = 0.0f;
    float outputPan   = 0.0f;
    float wetGain     = 0.0f;
    bool  autoGain    = false;
    float mix         = 100.0f;
    float dryGain     = Constants::kMinDryGain;   // off
    float wetPan      = 0.0f;
    bool  wetPanLR    = false;    // false: M/S

    bool  scExternal  = false;
    bool  scAudition  = false;
    bool  delta       = false;
    int   charMode    = 0;
    float charDrive   = 0.0f;
    bool  charPre     = false;
    bool  autoThresh  = false;
    std::array<SidechainBand, SidechainEQ::kNumBands> scBands = defaultSidechainBands();
    float scLevel     = 0.0f;
    bool  trigAudition = false;

    float stereoLink  = 100.0f;
    int   stereoMode  = 0;
    float msAmount    = 100.0f;   // M/S modes: how much the other channel is left alone

    bool  midiTrigger = false;
    bool  hostSync    = false;
    int   syncDiv     = 2;   // default 1/4
    int   syncShape   = 0;   // default Square
    float syncSpeed   = 100.0f;
    float syncLength  = 50.0f;

    bool  analyzerOn  = true;
    bool  analyzerPre = false;
    int   oversample  = 0;
    bool  compactMode = false;
    int   meterScale  = 3;  // default 60 dB
};

class CompressorParameterAttachment
{
public:
    CompressorParameterAttachment() = default;

    void init (juce::AudioProcessorValueTreeState& apvts)
    {
        rawThreshold   = apvts.getRawParameterValue (ParamIDs::kThreshold);
        rawRatio       = apvts.getRawParameterValue (ParamIDs::kRatio);
        rawKnee        = apvts.getRawParameterValue (ParamIDs::kKnee);
        rawRange       = apvts.getRawParameterValue (ParamIDs::kRange);
        rawAttack      = apvts.getRawParameterValue (ParamIDs::kAttack);
        rawRelease     = apvts.getRawParameterValue (ParamIDs::kRelease);
        rawHold        = apvts.getRawParameterValue (ParamIDs::kHold);
        rawLookahead   = apvts.getRawParameterValue (ParamIDs::kLookahead);
        rawAutoRelease = apvts.getRawParameterValue (ParamIDs::kAutoRelease);
        rawTrueRatio = apvts.getRawParameterValue (ParamIDs::kTrueRatio);
        rawStyle       = apvts.getRawParameterValue (ParamIDs::kCompStyle);

        rawInputGain   = apvts.getRawParameterValue (ParamIDs::kInputGain);
        rawInputPan    = apvts.getRawParameterValue (ParamIDs::kInputPan);
        rawOutputGain  = apvts.getRawParameterValue (ParamIDs::kOutputGain);
        rawOutputPan   = apvts.getRawParameterValue (ParamIDs::kOutputPan);
        rawWetGain     = apvts.getRawParameterValue (ParamIDs::kWetGain);
        rawAutoGain    = apvts.getRawParameterValue (ParamIDs::kAutoGain);
        rawMix         = apvts.getRawParameterValue (ParamIDs::kMix);

        rawSCExternal  = apvts.getRawParameterValue (ParamIDs::kSCExternal);
        rawSCAudition  = apvts.getRawParameterValue (ParamIDs::kSCAudition);
        rawDelta       = apvts.getRawParameterValue (ParamIDs::kDelta);
        rawCharMode    = apvts.getRawParameterValue (ParamIDs::kCharMode);
        rawCharDrive   = apvts.getRawParameterValue (ParamIDs::kCharDrive);
        rawAutoThresh  = apvts.getRawParameterValue (ParamIDs::kAutoThresh);
        for (size_t i = 0; i < rawBands.size(); ++i)
        {
            const auto& ids = ParamIDs::kSidechainBands[i];
            const char* names[] = { ids.on, ids.freq, ids.gain, ids.q, ids.slope, ids.shape, ids.channel };
            for (size_t k = 0; k < rawBands[i].size(); ++k)
                rawBands[i][k] = apvts.getRawParameterValue (names[k]);
        }
        rawSCLevel      = apvts.getRawParameterValue (ParamIDs::kSCLevel);
        rawTrigAudition = apvts.getRawParameterValue (ParamIDs::kTrigAudition);
        rawMSAmount     = apvts.getRawParameterValue (ParamIDs::kMSAmount);
        rawSyncSpeed    = apvts.getRawParameterValue (ParamIDs::kSyncSpeed);
        rawSyncLength   = apvts.getRawParameterValue (ParamIDs::kSyncLength);
        rawDryGain      = apvts.getRawParameterValue (ParamIDs::kDryGain);
        rawWetPan       = apvts.getRawParameterValue (ParamIDs::kWetPan);
        rawWetPanMode   = apvts.getRawParameterValue (ParamIDs::kWetPanMode);
        rawCharRoute    = apvts.getRawParameterValue (ParamIDs::kCharRoute);
        rawLookaheadMax = apvts.getRawParameterValue (ParamIDs::kLookaheadMax);

        rawStereoLink  = apvts.getRawParameterValue (ParamIDs::kStereoLink);
        rawStereoMode  = apvts.getRawParameterValue (ParamIDs::kStereoMode);

        rawMIDITrigger = apvts.getRawParameterValue (ParamIDs::kMIDITrigger);
        rawHostSync    = apvts.getRawParameterValue (ParamIDs::kHostSync);
        rawSyncDiv     = apvts.getRawParameterValue (ParamIDs::kSyncDiv);
        rawSyncShape   = apvts.getRawParameterValue (ParamIDs::kSyncShape);

        rawAnalyzerOn  = apvts.getRawParameterValue (ParamIDs::kAnalyzerOn);
        rawAnalyzerPre = apvts.getRawParameterValue (ParamIDs::kAnalyzerPre);
        rawOversample  = apvts.getRawParameterValue (ParamIDs::kOversample);
        rawCompactMode = apvts.getRawParameterValue (ParamIDs::kCompactMode);
        rawMeterScale  = apvts.getRawParameterValue (ParamIDs::kMeterScale);
    }

    CompressorParameters getCurrentParameters() const
    {
        CompressorParameters p;
        p.threshold   = rawThreshold->load();
        p.ratio       = rawRatio->load();
        p.knee        = rawKnee->load();
        p.range       = rawRange->load();
        p.attackMs    = rawAttack->load();
        p.releaseMs   = rawRelease->load();
        p.holdMs      = rawHold->load();
        p.lookaheadMs = rawLookahead->load();
        p.autoRelease = rawAutoRelease->load() >= 0.5f;
        p.trueRatio = rawTrueRatio->load() >= 0.5f;
        p.style       = (int) rawStyle->load();

        p.inputGain   = rawInputGain->load();
        p.inputPan    = rawInputPan->load();
        p.outputGain  = rawOutputGain->load();
        p.outputPan   = rawOutputPan->load();
        p.wetGain     = rawWetGain->load();
        p.autoGain    = rawAutoGain->load() >= 0.5f;
        p.mix         = rawMix->load();

        p.scExternal  = rawSCExternal->load() >= 0.5f;
        p.scAudition  = rawSCAudition->load() >= 0.5f;
        p.delta       = rawDelta->load() >= 0.5f;
        p.charMode    = (int) rawCharMode->load();
        p.charDrive   = rawCharDrive->load();
        p.autoThresh  = rawAutoThresh->load() >= 0.5f;
        for (size_t i = 0; i < rawBands.size(); ++i)
        {
            const auto& raw = rawBands[i];
            p.scBands[i] = { raw[0]->load() >= 0.5f, raw[1]->load(), raw[2]->load(), raw[3]->load(),
                             (int) raw[4]->load(), (int) raw[5]->load(), (int) raw[6]->load() };
        }
        p.scLevel      = rawSCLevel->load();
        p.trigAudition = rawTrigAudition->load() >= 0.5f;
        p.msAmount     = rawMSAmount->load();
        p.syncSpeed    = rawSyncSpeed->load();
        p.syncLength   = rawSyncLength->load();
        p.dryGain      = rawDryGain->load();
        p.wetPan       = rawWetPan->load();
        p.wetPanLR     = rawWetPanMode->load() >= 0.5f;
        p.charPre      = rawCharRoute->load() >= 0.5f;
        p.lookaheadMax = (int) rawLookaheadMax->load();

        p.stereoLink  = rawStereoLink->load();
        p.stereoMode  = (int) rawStereoMode->load();

        p.midiTrigger = rawMIDITrigger->load() >= 0.5f;
        p.hostSync    = rawHostSync->load() >= 0.5f;
        p.syncDiv     = (int) rawSyncDiv->load();
        p.syncShape   = (int) rawSyncShape->load();

        p.analyzerOn  = rawAnalyzerOn->load() >= 0.5f;
        p.analyzerPre = rawAnalyzerPre->load() >= 0.5f;
        p.oversample  = (int) rawOversample->load();
        p.compactMode = rawCompactMode->load() >= 0.5f;
        p.meterScale  = (int) rawMeterScale->load();
        return p;
    }

private:
    std::atomic<float>* rawThreshold   = nullptr;
    std::atomic<float>* rawRatio       = nullptr;
    std::atomic<float>* rawKnee        = nullptr;
    std::atomic<float>* rawRange       = nullptr;
    std::atomic<float>* rawAttack      = nullptr;
    std::atomic<float>* rawRelease     = nullptr;
    std::atomic<float>* rawHold        = nullptr;
    std::atomic<float>* rawLookahead   = nullptr;
    std::atomic<float>* rawAutoRelease = nullptr;
    std::atomic<float>* rawTrueRatio = nullptr;
    std::atomic<float>* rawStyle       = nullptr;

    std::atomic<float>* rawInputGain   = nullptr;
    std::atomic<float>* rawInputPan    = nullptr;
    std::atomic<float>* rawOutputGain  = nullptr;
    std::atomic<float>* rawOutputPan   = nullptr;
    std::atomic<float>* rawWetGain     = nullptr;
    std::atomic<float>* rawAutoGain    = nullptr;
    std::atomic<float>* rawMix         = nullptr;

    std::atomic<float>* rawSCExternal  = nullptr;
    std::atomic<float>* rawSCAudition  = nullptr;
    std::atomic<float>* rawDelta       = nullptr;
    std::atomic<float>* rawCharMode    = nullptr;
    std::atomic<float>* rawCharDrive   = nullptr;
    std::atomic<float>* rawAutoThresh  = nullptr;
    std::array<std::array<std::atomic<float>*, 7>, SidechainEQ::kNumBands> rawBands {};
    std::atomic<float>* rawSCLevel      = nullptr;
    std::atomic<float>* rawTrigAudition = nullptr;
    std::atomic<float>* rawMSAmount     = nullptr;
    std::atomic<float>* rawSyncSpeed    = nullptr;
    std::atomic<float>* rawSyncLength   = nullptr;
    std::atomic<float>* rawDryGain      = nullptr;
    std::atomic<float>* rawWetPan       = nullptr;
    std::atomic<float>* rawWetPanMode   = nullptr;
    std::atomic<float>* rawCharRoute    = nullptr;
    std::atomic<float>* rawLookaheadMax = nullptr;

    std::atomic<float>* rawStereoLink  = nullptr;
    std::atomic<float>* rawStereoMode  = nullptr;

    std::atomic<float>* rawMIDITrigger = nullptr;
    std::atomic<float>* rawHostSync    = nullptr;
    std::atomic<float>* rawSyncDiv     = nullptr;
    std::atomic<float>* rawSyncShape   = nullptr;

    std::atomic<float>* rawAnalyzerOn  = nullptr;
    std::atomic<float>* rawAnalyzerPre = nullptr;
    std::atomic<float>* rawOversample  = nullptr;
    std::atomic<float>* rawCompactMode = nullptr;
    std::atomic<float>* rawMeterScale  = nullptr;
};
