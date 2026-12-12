/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Lookahead and oversampling changes during playback must not click.
// The engine fades the output out, switches at silence, waits until the new
// path is primed, and fades back in.

#include <algorithm>
#include <juce_core/juce_core.h>
#include "TestHelpers.h"
#include "dsp/CompressorEngine.h"
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

using namespace TestHelpers;

namespace
{
    constexpr double kSR = 48000.0;
    constexpr int kBlock = 256;

    // Largest sample-to-sample step of channel 0 in [start, end).
    float maxStep (const std::vector<float>& y, size_t start, size_t end)
    {
        float m = 0.0f;
        for (size_t i = std::max<size_t> (start, 1); i < end && i < y.size(); ++i)
            m = juce::jmax (m, std::abs (y[i] - y[i - 1]));
        return m;
    }

    float peakIn (const std::vector<float>& y, size_t start, size_t end)
    {
        float m = 0.0f;
        for (size_t i = start; i < end && i < y.size(); ++i)
            m = juce::jmax (m, std::abs (y[i]));
        return m;
    }

    // Runs a sine through the engine; `change` may edit params before each block.
    template <typename ChangeFn>
    std::vector<float> runWithChanges (CompressorEngine& engine, CompressorParameters p, int totalSamples,
                                       float amp, double freq, ChangeFn change,
                                       std::vector<int>* latencyPerBlock = nullptr)
    {
        engine.updateParameters (p);
        engine.prepare (kSR, kBlock, 2);
        engine.updateParameters (p);

        std::vector<float> out;
        juce::AudioBuffer<float> b (2, kBlock);
        juce::MidiBuffer midi;
        int phase = 0;
        for (int start = 0; start < totalSamples; start += kBlock)
        {
            change (start, p);
            engine.updateParameters (p);
            fillSine (b, freq, kSR, amp, phase);
            engine.process (b, nullptr, midi, nullptr);
            for (int i = 0; i < kBlock; ++i)
                out.push_back (b.getSample (0, i));
            if (latencyPerBlock != nullptr)
                latencyPerBlock->push_back (engine.getLatencySamples());
        }
        return out;
    }

    CompressorParameters neutral()
    {
        CompressorParameters p;
        p.threshold = 0.0f;
        p.ratio = 1.0f;
        p.knee = 0.0f;
        p.analyzerOn = false;
        return p;
    }
}

class LatencyTransitionTests : public juce::UnitTest
{
public:
    LatencyTransitionTests() : juce::UnitTest ("Latency transitions", "AdvancedCompressor") {}

    void runTest() override
    {
        // 100 Hz at -6 dBFS: the largest natural step is 2*pi*100/48000*0.5 = 0.0065.
        const float amp = 0.5f;
        const double freq = 100.0;
        const float naturalStep = (float) (2.0 * juce::MathConstants<double>::pi * freq / kSR * amp);
        const float clickLimit = 3.0f * naturalStep;

        beginTest ("Lookahead and oversampling changes while playing do not click");
        {
            CompressorEngine engine;
            std::vector<int> lat;
            const int total = (int) (2.5 * kSR);
            auto y = runWithChanges (engine, neutral(), total, amp, freq, [] (int start, CompressorParameters& p)
            {
                if (start >= (int) (0.5 * kSR)) p.lookaheadMs = 5.0f;                       // 0 -> 5 ms
                if (start >= (int) (1.0 * kSR)) p.oversample = 2;                           // 1x -> 4x
                if (start >= (int) (1.5 * kSR)) { p.lookaheadMs = 20.0f; p.oversample = 1; } // both at once
                if (start >= (int) (2.0 * kSR)) { p.lookaheadMs = 0.0f; p.oversample = 0; }  // back to zero latency
            }, &lat);

            const float step = maxStep (y, (size_t) (0.1 * kSR), y.size());
            logMessage ("Max step " + juce::String (step, 5) + " (sine alone " + juce::String (naturalStep, 5) + ")");
            expect (step < clickLimit, "max sample step " + juce::String (step));
            expect (std::all_of (y.begin(), y.end(), [] (float v) { return std::isfinite (v); }));
            expect (! engine.isLatencyTransitionActive());
            expectEquals (engine.getLatencySamples(), 0);
        }

        beginTest ("After a change the output is the input delayed by the newly reported latency");
        {
            CompressorEngine engine;
            std::vector<int> lat;
            const int total = (int) (1.0 * kSR);
            auto y = runWithChanges (engine, neutral(), total, amp, freq, [] (int start, CompressorParameters& p)
            {
                if (start >= (int) (0.3 * kSR)) { p.lookaheadMs = 3.0f; p.oversample = 3; }   // 8x
            }, &lat);

            const int latency = lat.back();
            expect (latency > (int) (0.003 * kSR), "latency " + juce::String (latency));
            double worst = 0.0;
            for (int n = (int) (0.8 * kSR); n < total; ++n)
            {
                const double x = amp * std::sin (2.0 * juce::MathConstants<double>::pi * freq * (n - latency) / kSR);
                worst = juce::jmax (worst, std::abs (x - (double) y[(size_t) n]));
            }
            logMessage ("Alignment error after switch: " + juce::String (worst, 6));
            expect (worst < 2.0e-3, "alignment error " + juce::String (worst));
        }

        beginTest ("Oversampling change keeps the gain reduction (no level jump after the fade-in)");
        {
            CompressorParameters p = neutral();
            p.threshold = -30.0f;
            p.ratio = 4.0f;
            p.attackMs = 5.0f;
            p.releaseMs = 80.0f;
            CompressorEngine engine;
            const int total = (int) (2.0 * kSR);
            auto y = runWithChanges (engine, p, total, amp, freq, [] (int start, CompressorParameters& q)
            {
                if (start >= (int) (1.0 * kSR)) q.oversample = 3;
            });

            const float before = peakIn (y, (size_t) (0.7 * kSR), (size_t) (1.0 * kSR));
            const float justAfter = peakIn (y, (size_t) (1.0 * kSR), (size_t) (1.2 * kSR));
            const float settled = peakIn (y, (size_t) (1.7 * kSR), (size_t) (2.0 * kSR));
            logMessage ("Peak before " + juce::String (before, 4) + ", during/after switch " + juce::String (justAfter, 4)
                        + ", settled " + juce::String (settled, 4));
            expectWithinAbsoluteError (juce::Decibels::gainToDecibels (settled), juce::Decibels::gainToDecibels (before), 0.5f);
            expect (justAfter < before * juce::Decibels::decibelsToGain (1.0f), "overshoot after the switch");
            expect (maxStep (y, (size_t) (0.1 * kSR), y.size()) < clickLimit);
        }

        beginTest ("Rapid changes (every block, and undone mid-fade) stay click-free and finite");
        {
            CompressorEngine engine;
            juce::Random rng (99);
            const int total = (int) (1.5 * kSR);
            auto y = runWithChanges (engine, neutral(), total, amp, freq, [&] (int start, CompressorParameters& p)
            {
                if (start < (int) (0.2 * kSR))
                    return;
                if (start < (int) (0.8 * kSR))
                {
                    p.oversample = rng.nextInt (4);
                    p.lookaheadMs = rng.nextFloat() * 20.0f;
                }
                else
                {
                    // A change that is reverted on the next block
                    p.lookaheadMs = (start / kBlock) % 2 == 0 ? 10.0f : 0.0f;
                    p.oversample = 0;
                }
            });
            expect (std::all_of (y.begin(), y.end(), [] (float v) { return std::isfinite (v); }));
            size_t where = 0;
            for (size_t i = (size_t) (0.1 * kSR); i < y.size(); ++i)
                if (std::abs (y[i] - y[i - 1]) >= clickLimit) { where = i; break; }
            expect (where == 0, "step of " + juce::String (where > 0 ? std::abs (y[where] - y[where - 1]) : 0.0f)
                                 + " at " + juce::String ((double) where / kSR, 4) + " s");
        }

        beginTest ("Before playback a change applies at once (no fade, latency exact)");
        {
            CompressorEngine engine;
            auto p = neutral();
            p.lookaheadMs = 10.0f;
            engine.updateParameters (p);
            engine.prepare (kSR, kBlock, 2);
            expect (! engine.isLatencyTransitionActive());
            expectEquals (engine.getLatencySamples(), 480);
            p.lookaheadMs = 0.0f;
            engine.updateParameters (p);   // no audio yet
            expect (! engine.isLatencyTransitionActive());
            expectEquals (engine.getLatencySamples(), 0);
        }

        beginTest ("Processor reports the new latency once the switch has happened");
        {
            AdvancedCompressorProcessor proc;
            proc.setPlayConfigDetails (2, 2, kSR, kBlock);
            proc.prepareToPlay (kSR, kBlock);
            expectEquals (proc.getLatencySamples(), 0);

            auto* la = proc.getAPVTS().getParameter (ParamIDs::kLookahead);
            la->setValueNotifyingHost (la->convertTo0to1 (5.0f));

            juce::AudioBuffer<float> b (2, kBlock);
            juce::MidiBuffer midi;
            int phase = 0;
            for (int i = 0; i < 20; ++i)
            {
                fillSine (b, freq, kSR, amp, phase);
                proc.processBlock (b, midi);
            }
            expectEquals (proc.getLatencySamples(), 240);
            proc.releaseResources();
        }
    }
};

static LatencyTransitionTests latencyTransitionTests;
