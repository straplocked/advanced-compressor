/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <juce_core/juce_core.h>
#include "TestHelpers.h"
#include "dsp/CompressorEngine.h"
#include "dsp/CharacterProcessor.h"
#include "dsp/CompressorCore.h"
#include "dsp/DelayLine.h"
#include "dsp/StaticCurve.h"
#include "utils/CompressorMath.h"

using namespace TestHelpers;

namespace
{
    constexpr double kSR = 48000.0;

    CompressorParameters neutralParams()
    {
        CompressorParameters p;
        p.threshold = 0.0f;
        p.ratio = 1.0f;
        p.knee = 0.0f;
        p.analyzerOn = false;
        return p;
    }

    // Runs `input` through a freshly prepared engine in blocks of `block`.
    juce::AudioBuffer<float> runEngine (const CompressorParameters& p, const juce::AudioBuffer<float>& input,
                                        int block, int preparedBlock = -1, CompressorEngine* reuse = nullptr)
    {
        CompressorEngine local;
        auto& engine = reuse != nullptr ? *reuse : local;
        engine.updateParameters (p);
        engine.prepare (kSR, preparedBlock > 0 ? preparedBlock : block, input.getNumChannels());
        engine.updateParameters (p);

        juce::AudioBuffer<float> out (input);
        juce::MidiBuffer midi;
        for (int start = 0; start < out.getNumSamples(); start += block)
        {
            const int len = juce::jmin (block, out.getNumSamples() - start);
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), out.getNumChannels(), start, len);
            engine.updateParameters (p);
            engine.process (view, nullptr, midi, nullptr);
        }
        return out;
    }
}

class GainComputerTests : public juce::UnitTest
{
public:
    GainComputerTests() : juce::UnitTest ("Static curve", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Hard knee matches 1 - 1/R slope");
        expectWithinAbsoluteError (CompressorMath::computeGainReduction (-10.0f, -20.0f, 4.0f, 0.0f, 60.0f), -7.5f, 1e-4f);
        expectWithinAbsoluteError (CompressorMath::computeGainReduction (-30.0f, -20.0f, 4.0f, 0.0f, 60.0f), 0.0f, 1e-6f);

        beginTest ("Soft knee: continuous and (1-1/R)K/8 at threshold");
        const float k = 12.0f;
        expectWithinAbsoluteError (CompressorMath::computeGainReduction (-20.0f, -20.0f, 4.0f, k, 60.0f), -0.75f * k / 8.0f, 1e-4f);
        expectWithinAbsoluteError (CompressorMath::computeGainReduction (-14.0f + 1e-4f, -20.0f, 4.0f, k, 60.0f),
                                   CompressorMath::computeGainReduction (-14.0f - 1e-4f, -20.0f, 4.0f, k, 60.0f), 1e-3f);

        beginTest ("Range limits gain reduction");
        expectWithinAbsoluteError (CompressorMath::computeGainReduction (0.0f, -40.0f, 100.0f, 0.0f, 6.0f), -6.0f, 1e-4f);
    }
};

class EngineDSPTests : public juce::UnitTest
{
public:
    EngineDSPTests() : juce::UnitTest ("Engine DSP", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Steady-state GR on a 0 dBFS sine matches static curve (Clean, peak)");
        {
            auto p = neutralParams();
            p.style = 0; p.threshold = -20.0f; p.ratio = 4.0f; p.knee = 0.0f;
            p.attackMs = 1.0f; p.releaseMs = 500.0f;
            juce::AudioBuffer<float> in (2, (int) kSR);
            int ph = 0;
            fillSine (in, 1000.0, kSR, 1.0f, ph);
            auto out = runEngine (p, in, 512);
            // Peak of the last 100 ms should be ~ -15 dB (0 dBFS peak, 4:1 above -20)
            const float peak = out.getMagnitude (0, out.getNumSamples() - 4800, 4800);
            expectWithinAbsoluteError (juce::Decibels::gainToDecibels (peak), -15.0f, 1.0f);
        }

        beginTest ("Steady-state GR equals the displayed static curve for every style (incl. feedback)");
        for (int style = 0; style < 14; ++style)
        {
            for (float levelDB : { -40.0f, -26.0f, -20.0f, -6.0f })
            {
                auto p = neutralParams();
                p.style = style; p.threshold = -24.0f; p.ratio = 4.0f; p.knee = 6.0f; p.range = 40.0f;
                p.attackMs = 1.0f; p.releaseMs = 20.0f;
                const float amp = juce::Decibels::decibelsToGain (levelDB);
                juce::AudioBuffer<float> in (2, 48000);
                for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (in.getWritePointer (ch), amp, 48000);
                auto out = runEngine (p, in, 512);
                const float measured = juce::Decibels::gainToDecibels (out.getSample (0, 47999) / amp);
                const float expected = StaticCurve::gainDB (levelDB, p.threshold, p.ratio, p.knee, p.range, style);
                expectWithinAbsoluteError (measured, expected, 0.05f,
                                           "style " + juce::String (style) + " @ " + juce::String (levelDB) + " dB");
            }
        }

        beginTest ("Release follows the release knob (peak detector has no hidden decay)");
        {
            // Punch: peak, no program-dependent release, releaseScale 0.5
            auto p = neutralParams();
            p.style = 6; p.threshold = -30.0f; p.ratio = 10.0f; p.knee = 0.0f;
            p.attackMs = 0.1f; p.releaseMs = 40.0f;   // effective 20 ms
            CompressorCore core;
            core.prepare (kSR);
            core.setStyle (CompressorStyle::Punch);
            core.setThreshold (p.threshold); core.setRatio (p.ratio); core.setKnee (0.0f);
            core.setRange (60.0f); core.setAttack (p.attackMs); core.setRelease (p.releaseMs); core.setHold (0.0f);
            for (int i = 0; i < 4800; ++i)
                core.processSidechain (i % 2 == 0 ? 1.0f : -1.0f);
            const float gr0 = core.getCurrentGR();
            expect (gr0 < -20.0f, "should be compressing hard");
            // 5 time constants (100 ms) of silence -> < 2 % of the initial GR left
            for (int i = 0; i < 4800; ++i)
                core.processSidechain (0.0f);
            expect (std::abs (core.getCurrentGR()) < 0.02f * std::abs (gr0),
                    "GR after 5 tau: " + juce::String (core.getCurrentGR()) + " from " + juce::String (gr0));
        }

        beginTest ("Style ratio scaling never expands");
        {
            auto p = neutralParams();
            p.style = 9;  // Smooth, ratioScale 0.7
            p.threshold = -40.0f; p.ratio = 1.0f; p.knee = 0.0f;
            juce::AudioBuffer<float> in (2, 9600);
            int ph = 0;
            fillSine (in, 200.0, kSR, 0.5f, ph);
            auto out = runEngine (p, in, 256);
            expect (out.getMagnitude (0, 4800, 4800) <= in.getMagnitude (0, 4800, 4800) * 1.001f);
        }

        beginTest ("Dry/wet mix stays phase-aligned with lookahead + oversampling");
        for (int os : { 0, 1, 2 })
        {
            auto p = neutralParams();
            p.lookaheadMs = 3.0f;
            p.oversample = os;
            p.mix = 50.0f;
            juce::AudioBuffer<float> in (2, 24000);
            int ph = 0;
            fillSine (in, 1234.0, kSR, 0.5f, ph);   // not a multiple of the lookahead period
            auto out = runEngine (p, in, 480);
            const float inDB = rmsDB (in, 0, 12000, 12000);
            const float outDB = rmsDB (out, 0, 12000, 12000);
            expectWithinAbsoluteError (outDB, inDB, 0.1f, "OS index " + juce::String (os));
        }

        beginTest ("Delta with no gain change is (near) silent when latency > 0");
        {
            auto p = neutralParams();
            p.lookaheadMs = 5.0f;
            p.oversample = 1;
            p.delta = true;
            juce::AudioBuffer<float> in (2, 24000);
            int ph = 0;
            fillSine (in, 440.0, kSR, 0.5f, ph);
            auto out = runEngine (p, in, 512);
            expect (rmsDB (out, 0, 12000, 12000) < -60.0f, "delta residual " + juce::String (rmsDB (out, 0, 12000, 12000)));
        }

        beginTest ("Reported latency equals the measured impulse delay");
        for (int os : { 0, 1, 3 })
        {
            auto p = neutralParams();
            p.lookaheadMs = 2.0f;
            p.oversample = os;
            CompressorEngine engine;
            juce::AudioBuffer<float> in (2, 8192);
            in.clear();
            in.setSample (0, 100, 1.0f);
            in.setSample (1, 100, 1.0f);
            auto out = runEngine (p, in, 512, -1, &engine);
            int peakIdx = 0;
            for (int i = 0; i < out.getNumSamples(); ++i)
                if (std::abs (out.getSample (0, i)) > std::abs (out.getSample (0, peakIdx)))
                    peakIdx = i;
            expectEquals (peakIdx - 100, engine.getLatencySamples(), "OS index " + juce::String (os));
        }

        beginTest ("Blocks larger than prepared size are processed safely and identically");
        {
            auto p = neutralParams();
            p.threshold = -20.0f; p.ratio = 4.0f; p.lookaheadMs = 1.0f; p.oversample = 1;
            juce::AudioBuffer<float> in (2, 4096);
            int ph = 0;
            fillSine (in, 300.0, kSR, 0.8f, ph);
            auto big = runEngine (p, in, 4096, 64);
            auto small = runEngine (p, in, 64, 64);
            expect (allFinite (big));
            float maxDiff = 0.0f;
            for (int i = 0; i < in.getNumSamples(); ++i)
                maxDiff = std::max (maxDiff, std::abs (big.getSample (0, i) - small.getSample (0, i)));
            expect (maxDiff < 1e-5f, "max diff " + juce::String (maxDiff));
        }

        beginTest ("Output gain changes are smoothed (no zipper steps)");
        {
            auto p = neutralParams();
            CompressorEngine engine;
            engine.prepare (kSR, 256, 2);
            engine.updateParameters (p);
            juce::AudioBuffer<float> b (2, 256);
            juce::MidiBuffer midi;
            b.clear(); for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (b.getWritePointer (ch), 0.25f, 256);
            engine.process (b, nullptr, midi, nullptr);
            p.outputGain = 12.0f;
            engine.updateParameters (p);
            float maxStep = 0.0f, prev = b.getSample (0, 255);
            for (int blk = 0; blk < 8; ++blk)
            {
                for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (b.getWritePointer (ch), 0.25f, 256);
                engine.process (b, nullptr, midi, nullptr);
                for (int i = 0; i < 256; ++i) { maxStep = std::max (maxStep, std::abs (b.getSample (0, i) - prev)); prev = b.getSample (0, i); }
            }
            expect (maxStep < 0.01f, "largest per-sample step " + juce::String (maxStep));
            expectWithinAbsoluteError (prev, 0.25f * juce::Decibels::decibelsToGain (12.0f), 1e-3f);
        }

        beginTest ("Pan is continuous through centre");
        {
            auto p = neutralParams();
            p.outputPan = 0.002f;
            juce::AudioBuffer<float> in (2, 4800);
            for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (in.getWritePointer (ch), 0.5f, 4800);
            auto out = runEngine (p, in, 480);
            expectWithinAbsoluteError (out.getSample (0, 4799), 0.5f * (1.0f - 0.002f), 1e-3f);
            expectWithinAbsoluteError (out.getSample (1, 4799), 0.5f, 1e-3f);
        }

        beginTest ("Hostile sidechain input (NaN/Inf) never reaches the output");
        {
            auto p = neutralParams();
            p.threshold = -20.0f; p.ratio = 4.0f; p.scExternal = true;
            CompressorEngine engine;
            engine.prepare (kSR, 256, 2);
            engine.updateParameters (p);
            juce::AudioBuffer<float> b (2, 256), sc (2, 256);
            juce::MidiBuffer midi;
            int ph = 0;
            bool finite = true;
            for (int blk = 0; blk < 20; ++blk)
            {
                fillSine (b, 100.0, kSR, 0.5f, ph);
                sc.clear();
                sc.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
                sc.setSample (1, 20, std::numeric_limits<float>::infinity());
                engine.process (b, &sc, midi, nullptr);
                finite = finite && allFinite (b);
            }
            expect (finite);
        }

        beginTest ("Mono, sample-rate changes and every style/OS/character combination stay finite");
        {
            CompressorEngine engine;
            juce::MidiBuffer midi;
            for (double sr : { 44100.0, 96000.0, 22050.0 })
            {
                for (int chans : { 1, 2 })
                {
                    engine.prepare (sr, 128, chans);
                    for (int style = 0; style < 14; ++style)
                    {
                        auto p = neutralParams();
                        p.style = style; p.threshold = -30.0f; p.ratio = 8.0f; p.knee = 6.0f;
                        p.charMode = style % 4; p.charDrive = 24.0f; p.oversample = style % 3;
                        p.stereoMode = style % 5; p.lookaheadMs = 1.0f; p.autoGain = true;
                        engine.updateParameters (p);
                        juce::AudioBuffer<float> b (chans, 128);
                        int ph = 0;
                        fillSine (b, 60.0, sr, 1.0f, ph);
                        engine.process (b, nullptr, midi, nullptr);
                        expect (allFinite (b), "style " + juce::String (style));
                        expect (b.getMagnitude (0, 0, 128) < 8.0f, "style " + juce::String (style) + " runaway");
                    }
                }
            }
        }
    }
};

class CharacterTests : public juce::UnitTest
{
public:
    CharacterTests() : juce::UnitTest ("Character", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Bright waveshaper is bounded at maximum drive");
        CharacterProcessor cp;
        cp.prepare (kSR);
        cp.setMode (CharacterMode::Bright);
        cp.setDrive (24.0f);
        float maxOut = 0.0f;
        for (int i = 0; i < 4800; ++i)
            maxOut = std::max (maxOut, std::abs (cp.processSample ((float) std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * i / kSR))));
        expect (maxOut < 2.0f, "peak " + juce::String (maxOut));

        beginTest ("Saturation aliasing drops with oversampling");
        auto aliasEnergy = [] (int os)
        {
            // 7 kHz sine, Tube at 18 dB drive; the 7th harmonic (49 kHz) aliases to -1 kHz.
            CompressorParameters p;
            p.threshold = 0.0f; p.ratio = 1.0f; p.knee = 0.0f; p.analyzerOn = false;
            p.charMode = 2; p.charDrive = 18.0f; p.oversample = os;
            juce::AudioBuffer<float> in (1, 16384);
            int ph = 0;
            fillSine (in, 7000.0, kSR, 0.9f, ph);
            auto out = runEngine (p, in, 512);
            // Measure energy at 1 kHz (alias of 7*7k = 49k -> |48k-49k|) with a Goertzel.
            const int n = 8192, start = 8000;
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 / kSR;
            double s1 = 0, s2 = 0, c = 2 * std::cos (w);
            for (int i = 0; i < n; ++i) { double s0 = out.getSample (0, start + i) + c * s1 - s2; s2 = s1; s1 = s0; }
            return 10.0 * std::log10 ((s1 * s1 + s2 * s2 - c * s1 * s2) / (n * n) + 1e-30);
        };
        const double a1 = aliasEnergy (0), a4 = aliasEnergy (2);
        logMessage ("Alias @1 kHz: 1x " + juce::String (a1, 1) + " dB, 4x " + juce::String (a4, 1) + " dB");
        expect (a4 < a1 - 20.0, "4x should cut aliasing by > 20 dB");
    }
};

class DelayLineTests : public juce::UnitTest
{
public:
    DelayLineTests() : juce::UnitTest ("DelayLine", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Delays by exactly N samples across block boundaries");
        DelayLine d;
        d.prepare (1, 100);
        juce::AudioBuffer<float> b (1, 32);
        std::vector<float> outAll;
        for (int blk = 0; blk < 4; ++blk)
        {
            for (int i = 0; i < 32; ++i) b.setSample (0, i, (float) (blk * 32 + i));
            d.process (b, 37);
            for (int i = 0; i < 32; ++i) outAll.push_back (b.getSample (0, i));
        }
        expectEquals (outAll[37], 0.0f);
        expectEquals (outAll[100], 63.0f);
    }
};

class FastTanhTests : public juce::UnitTest
{
public:
    FastTanhTests() : juce::UnitTest ("Character fast tanh", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("fastTanh matches std::tanh within 1e-6 over the full range");
        double worst = 0.0;
        for (int i = -2000000; i <= 2000000; ++i)
        {
            const float x = (float) i * 1.0e-5f;   // -20 .. 20, fine steps
            worst = juce::jmax (worst, std::abs ((double) CharacterProcessor::fastTanh (x) - std::tanh ((double) x)));
        }
        for (float x : { 1.0e-30f, -1.0e-30f, 0.0f, 3.9e-3f, 4.1e-3f, 8.99f, 9.01f, 1.0e6f, -1.0e6f })
            worst = juce::jmax (worst, std::abs ((double) CharacterProcessor::fastTanh (x) - std::tanh ((double) x)));
        logMessage ("Worst abs error: " + juce::String (worst, 10));
        expect (worst < 1.0e-6, "error " + juce::String (worst, 10));
    }
};

static FastTanhTests fastTanhTests;
static GainComputerTests gainComputerTests;
static EngineDSPTests engineDSPTests;
static CharacterTests characterTests;
static DelayLineTests delayLineTests;

// Not part of the default run: ./AdvancedCompressorTests AdvancedCompressorBench
class EngineBenchmark : public juce::UnitTest
{
public:
    EngineBenchmark() : juce::UnitTest ("CPU per oversampling factor", "AdvancedCompressorBench") {}

    void runTest() override
    {
        beginTest ("10 s stereo @ 48 kHz, 512-sample blocks, Clean + Tube");
        juce::AudioBuffer<float> in (2, 480000);
        int ph = 0;
        fillSine (in, 220.0, kSR, 0.7f, ph);
        // AC_BENCH_OS=<index> limits the run to one factor (for profiling).
        const auto only = juce::SystemStats::getEnvironmentVariable ("AC_BENCH_OS", {});
        for (int os = 0; os <= 5; ++os)
        {
            if (only.isNotEmpty() && only.getIntValue() != os)
                continue;
            auto p = neutralParams();
            p.threshold = -20.0f; p.ratio = 4.0f; p.lookaheadMs = 2.0f; p.charMode = 1; p.charDrive = 6.0f;
            p.oversample = os;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto out = runEngine (p, in, 512);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
            CompressorEngine e;
            e.prepare (kSR, 512, 2);
            auto q = neutralParams(); q.oversample = os;
            e.updateParameters (q);
            logMessage (juce::String (1 << os) + "x: " + juce::String (ms / 100.0, 2) + " % of one core (realtime), filter latency "
                        + juce::String (e.getLatencySamples()) + " samples");
            expect (allFinite (out));
        }
    }
};

static EngineBenchmark engineBenchmark;
