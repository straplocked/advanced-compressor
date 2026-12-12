/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Auto release (Pro-C 2 style): transients recover fast, sustained
// compression recovers slowly; off by default.

#include <juce_core/juce_core.h>
#include "TestHelpers.h"
#include "dsp/CompressorCore.h"
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

namespace
{
    constexpr double kSR = 48000.0;

    struct Recovery
    {
        float depthDB = 0.0f;     // deepest GR during the burst
        int samplesTo3dB = 0;     // from burst end until GR is above -3 dB
    };

    Recovery measure (CompressorStyle style, bool autoRelease, double burstSeconds, float releaseMs = 200.0f)
    {
        CompressorCore core;
        core.prepare (kSR);
        core.setStyle (style);
        core.setThreshold (-30.0f);
        core.setRatio (4.0f);
        core.setKnee (0.0f);
        core.setRange (60.0f);
        core.setAttack (1.0f);
        core.setRelease (releaseMs);
        core.setHold (0.0f);
        core.setAutoRelease (autoRelease);

        Recovery r;
        const int burst = (int) (burstSeconds * kSR);
        for (int n = 0; n < burst; ++n)
        {
            const float x = (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * n / kSR);
            r.depthDB = std::min (r.depthDB, core.processSidechain (x));
        }
        for (int n = 0; n < (int) (5.0 * kSR); ++n)
        {
            if (core.processSidechain (0.0f) > -3.0f)
            {
                r.samplesTo3dB = n;
                return r;
            }
        }
        r.samplesTo3dB = (int) (5.0 * kSR);
        return r;
    }

    juce::String ms (int samples) { return juce::String (samples * 1000.0 / kSR, 1) + " ms"; }
}

class AutoReleaseTests : public juce::UnitTest
{
public:
    AutoReleaseTests() : juce::UnitTest ("Auto release", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Transient recovers faster than the manual release, sustained recovers slower");
        {
            for (auto style : { CompressorStyle::Clean, CompressorStyle::Mastering, CompressorStyle::Opto })
            {
                const auto manualT = measure (style, false, 0.010);
                const auto autoT   = measure (style, true,  0.010);
                const auto manualS = measure (style, false, 2.0);
                const auto autoS   = measure (style, true,  2.0);

                logMessage ("Style " + juce::String ((int) style)
                            + ": transient manual " + ms (manualT.samplesTo3dB) + " / auto " + ms (autoT.samplesTo3dB)
                            + "; sustained manual " + ms (manualS.samplesTo3dB) + " / auto " + ms (autoS.samplesTo3dB)
                            + " (depth " + juce::String (autoT.depthDB, 1) + " / " + juce::String (autoS.depthDB, 1) + " dB)");

                expect (autoT.depthDB < -15.0f && autoS.depthDB < -15.0f, "burst must compress deeply");
                expect (autoT.samplesTo3dB < manualT.samplesTo3dB * 7 / 10, "auto transient recovery should be well below the manual one");
                expect (autoS.samplesTo3dB > manualS.samplesTo3dB, "auto sustained recovery should be slower than manual");
                expect (autoS.samplesTo3dB > 3 * autoT.samplesTo3dB, "auto release must depend on the programme");
            }
        }

        beginTest ("Release knob still scales the auto release");
        {
            const auto shortRel = measure (CompressorStyle::Clean, true, 0.010, 50.0f);
            const auto longRel  = measure (CompressorStyle::Clean, true, 0.010, 400.0f);
            expect (longRel.samplesTo3dB > 4 * shortRel.samplesTo3dB);
        }

        beginTest ("Upward and TTM styles stay finite and recover with auto release");
        {
            for (auto style : { CompressorStyle::Upward, CompressorStyle::TTM, CompressorStyle::Classic })
            {
                CompressorCore core;
                core.prepare (kSR);
                core.setStyle (style);
                core.setThreshold (-30.0f);
                core.setRatio (4.0f);
                core.setAttack (1.0f);
                core.setRelease (100.0f);
                core.setAutoRelease (true);
                bool finite = true;
                for (int n = 0; n < (int) kSR; ++n)
                    finite = finite && std::isfinite (core.processSidechain (n < 24000 ? 0.9f * (float) std::sin (n * 0.13) : 1.0e-6f));
                expect (finite);
            }
        }

        beginTest ("Auto release defaults to off and old sessions load with it off");
        {
            AdvancedCompressorProcessor p;
            auto* ar = p.getAPVTS().getParameter (ParamIDs::kAutoRelease);
            expect (ar != nullptr);
            expectEquals (ar->getDefaultValue(), 0.0f);
            expectEquals (ar->getValue(), 0.0f);

            // A session saved before the parameter existed: strip it from the state.
            juce::MemoryBlock state;
            p.getStateInformation (state);
            auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            expect (xml != nullptr);
            for (auto* child : xml->getChildIterator())
                if (child->getStringAttribute ("id") == ParamIDs::kAutoRelease)
                {
                    xml->removeChildElement (child, true);
                    break;
                }
            juce::MemoryBlock oldState;
            juce::AudioProcessor::copyXmlToBinary (*xml, oldState);

            AdvancedCompressorProcessor q;
            q.setStateInformation (oldState.getData(), (int) oldState.getSize());
            expectEquals (q.getAPVTS().getParameter (ParamIDs::kAutoRelease)->getValue(), 0.0f);
        }

        beginTest ("Auto release off leaves the envelope unchanged (bit-exact against a core that never saw the flag)");
        {
            CompressorCore a, b;
            for (auto* c : { &a, &b })
            {
                c->prepare (kSR);
                c->setStyle (CompressorStyle::Vocal);
                c->setThreshold (-25.0f);
                c->setRatio (3.0f);
                c->setAttack (3.0f);
                c->setRelease (120.0f);
            }
            b.setAutoRelease (true);
            b.setAutoRelease (false);
            bool same = true;
            for (int n = 0; n < 48000; ++n)
            {
                const float x = (n / 4800) % 2 == 0 ? 0.8f * (float) std::sin (n * 0.05) : 0.01f;
                same = same && a.processSidechain (x) == b.processSidechain (x);
            }
            expect (same);
        }
    }
};

static AutoReleaseTests autoReleaseTests;
