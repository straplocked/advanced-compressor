/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Host automation and state round-trip for every parameter.

#include <juce_audio_processors/juce_audio_processors.h>
#include "TestHelpers.h"
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

using namespace TestHelpers;

namespace
{
    constexpr double kSR = 48000.0;
    constexpr int kBlock = 128;

    void setAllToDefault (AdvancedCompressorProcessor& p)
    {
        for (auto* param : p.getParameters())
            param->setValueNotifyingHost (param->getDefaultValue());
    }

    juce::String idOf (juce::AudioProcessorParameter* param)
    {
        if (auto* withID = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            return withID->paramID;
        return param->getName (64);
    }

    // Parameters whose job is a hard switch of what is heard. A step in the
    // output when they flip is the expected behaviour (Pro-C does the same),
    // so they are checked for NaN/denormals/level but not for clicks.
    bool isHardSwitch (const juce::String& id)
    {
        static const juce::StringArray ids {
            ParamIDs::kCompStyle, ParamIDs::kDelta, ParamIDs::kSCAudition, ParamIDs::kSCExternal,
            ParamIDs::kMIDITrigger, ParamIDs::kHostSync, ParamIDs::kSyncDiv, ParamIDs::kSyncShape,
            ParamIDs::kCharMode, ParamIDs::kStereoMode, ParamIDs::kAutoGain, ParamIDs::kAutoThresh,
            ParamIDs::kTrigAudition, ParamIDs::kWetPanMode, ParamIDs::kCharRoute
        };
        if (ids.contains (id))
            return true;
        // Switches of the sidechain bands: the detector hears another signal
        for (const auto& band : ParamIDs::kSidechainBands)
            for (auto* bandID : { band.on, band.slope, band.shape, band.channel })
                if (id == bandID)
                    return true;
        return false;
    }

    struct SweepResult
    {
        bool finite = true;
        bool denormalFree = true;
        float maxStepRatio = 0.0f;   // largest |y[n]-y[n-1]| / largest |y|
        float peak = 0.0f;
    };
}

class AutomationTests : public juce::UnitTest
{
public:
    AutomationTests() : juce::UnitTest ("Automation and state", "AdvancedCompressor") {}

    SweepResult sweep (AdvancedCompressorProcessor& p, juce::AudioProcessorParameter* param)
    {
        SweepResult r;
        setAllToDefault (p);
        p.prepareToPlay (kSR, kBlock);

        juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), kBlock);
        juce::MidiBuffer midi;
        int phase = 0;
        float prev = 0.0f;
        bool havePrev = false;
        float maxStep = 0.0f;
        const int warm = 40, ramp = 120, hold = 20, settle = 40;   // blocks
        const int totalBlocks = warm + ramp + hold + settle + 40;

        for (int blk = 0; blk < totalBlocks; ++blk)
        {
            // warm-up at default, ramp 0 -> 1, hold, jump 1 -> 0, settle, then silence
            float v = param->getDefaultValue();
            if (blk >= warm && blk < warm + ramp)                 v = (float) (blk - warm) / (float) (ramp - 1);
            else if (blk >= warm + ramp && blk < warm + ramp + hold) v = 1.0f;
            else if (blk >= warm + ramp + hold)                   v = 0.0f;
            param->setValueNotifyingHost (v);

            if (blk < totalBlocks - 40)
            {
                fillSine (b, 220.0, kSR, 0.5f, phase);
                // Fade the source out over the last 8 blocks so the silence
                // tail (which drives envelopes towards the denormal range)
                // does not itself start with a step.
                const int fadeStart = totalBlocks - 48;
                if (blk >= fadeStart)
                    for (int i = 0; i < kBlock; ++i)
                        for (int ch = 0; ch < b.getNumChannels(); ++ch)
                            b.setSample (ch, i, b.getSample (ch, i)
                                                  * juce::jmax (0.0f, 1.0f - (float) ((blk - fadeStart) * kBlock + i) / (8.0f * kBlock)));
            }
            else
            {
                b.clear();
            }

            p.processBlock (b, midi);

            for (int i = 0; i < kBlock; ++i)
            {
                for (int ch = 0; ch < b.getNumChannels(); ++ch)
                {
                    const float y = b.getSample (ch, i);
                    r.finite = r.finite && std::isfinite (y);
                    r.denormalFree = r.denormalFree && std::fpclassify (y) != FP_SUBNORMAL;
                    r.peak = juce::jmax (r.peak, std::abs (y));
                }
                const float y0 = b.getSample (0, i);
                if (havePrev && blk >= 4)
                    maxStep = juce::jmax (maxStep, std::abs (y0 - prev));
                prev = y0;
                havePrev = true;
            }
        }
        p.releaseResources();
        r.maxStepRatio = r.peak > 0.0f ? maxStep / r.peak : 0.0f;
        return r;
    }

    void runTest() override
    {
        beginTest ("Automating every parameter across its range: finite, denormal-free, no clicks");
        {
            AdvancedCompressorProcessor p;
            p.setPlayConfigDetails (2, 2, kSR, kBlock);

            // A 220 Hz sine at -6 dBFS steps by at most 2*pi*220/48000 = 0.029 of its peak
            // per sample. Gain changes, GR movement and saturation add to that, but
            // a click (a jump to a different part of the waveform) is far larger.
            const float clickRatio = 0.06f;
            juce::StringArray report;

            for (auto* param : p.getParameters())
            {
                const auto id = idOf (param);
                const auto r = sweep (p, param);
                report.add (id + " " + juce::String (r.maxStepRatio, 3));

                expect (r.finite, id + ": non-finite output");
                expect (r.denormalFree, id + ": denormal output");
                expect (r.peak < 64.0f, id + ": runaway level " + juce::String (r.peak));
                if (! isHardSwitch (id))
                    expect (r.maxStepRatio < clickRatio, id + ": click, step/peak " + juce::String (r.maxStepRatio, 3));
            }
            logMessage ("Max step / peak per parameter: " + report.joinIntoString (", "));
        }

        beginTest ("State round-trip: each parameter set alone survives save and load");
        {
            AdvancedCompressorProcessor ref;
            for (auto* param : ref.getParameters())
            {
                AdvancedCompressorProcessor a;
                auto* pa = a.getParameters()[param->getParameterIndex()];
                // A non-default value that is exactly representable for discrete params
                const int steps = pa->getNumSteps();
                float v = pa->getDefaultValue() < 0.5f ? 0.8f : 0.2f;
                if (pa->isDiscrete() && steps > 1 && steps < 1000)
                    v = std::round (v * (float) (steps - 1)) / (float) (steps - 1);
                pa->setValueNotifyingHost (v);
                const float expected = pa->getValue();

                juce::MemoryBlock state;
                a.getStateInformation (state);
                AdvancedCompressorProcessor b;
                b.setStateInformation (state.getData(), (int) state.getSize());

                const auto id = idOf (pa);
                for (int i = 0; i < a.getParameters().size(); ++i)
                    expectWithinAbsoluteError (b.getParameters()[i]->getValue(), a.getParameters()[i]->getValue(), 1.0e-5f,
                                               id + " -> " + idOf (a.getParameters()[i]));
                expect (std::abs (expected - pa->getDefaultValue()) > 1.0e-4f || pa->getNumSteps() <= 1,
                        id + ": test value equals default");
            }
        }

        beginTest ("State round-trip is stable (save -> load -> save gives the same bytes)");
        {
            AdvancedCompressorProcessor a;
            juce::Random rng (7);
            for (auto* param : a.getParameters())
                param->setValueNotifyingHost (rng.nextFloat());
            juce::MemoryBlock s1, s2;
            a.getStateInformation (s1);
            AdvancedCompressorProcessor b;
            b.setStateInformation (s1.getData(), (int) s1.getSize());
            b.getStateInformation (s2);
            expect (s1 == s2, "state bytes differ after a round trip");
        }

        beginTest ("Loading state while playing keeps the output finite and click-free");
        {
            AdvancedCompressorProcessor src;
            juce::Random rng (11);
            for (auto* param : src.getParameters())
            {
                const auto id = idOf (param);
                if (id == ParamIDs::kOversample || id == ParamIDs::kLookahead || id == ParamIDs::kThreshold)
                    param->setValueNotifyingHost (rng.nextFloat());
            }
            juce::MemoryBlock state;
            src.getStateInformation (state);

            AdvancedCompressorProcessor p;
            p.setPlayConfigDetails (2, 2, kSR, kBlock);
            p.prepareToPlay (kSR, kBlock);
            juce::AudioBuffer<float> b (2, kBlock);
            juce::MidiBuffer midi;
            int phase = 0;
            float prev = 0.0f, worst = 0.0f;
            for (int blk = 0; blk < 200; ++blk)
            {
                if (blk == 60)
                    p.setStateInformation (state.getData(), (int) state.getSize());
                fillSine (b, 220.0, kSR, 0.5f, phase);
                p.processBlock (b, midi);
                for (int i = 0; i < kBlock; ++i)
                {
                    if (blk > 2)
                        worst = juce::jmax (worst, std::abs (b.getSample (0, i) - prev));
                    prev = b.getSample (0, i);
                }
                expect (allFinite (b));
            }
            logMessage ("Max step across state load: " + juce::String (worst, 4));
            expect (worst < 0.12f * 0.5f * 4.0f, "click on state load: " + juce::String (worst));
            p.releaseResources();
        }
    }
};

static AutomationTests automationTests;
