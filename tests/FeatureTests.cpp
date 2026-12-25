/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Sidechain EQ, triggers, auto threshold, three-band TTM, wet/dry controls,
// character routing, fixed lookahead, presets and session upgrades.

#include <juce_audio_processors/juce_audio_processors.h>
#include "TestHelpers.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/SidechainEQ.h"
#include "dsp/AutoThreshold.h"
#include "dsp/HostSyncPulse.h"
#include "dsp/MIDITrigger.h"
#include "dsp/ThreeBandSplitter.h"
#include "parameters/ParameterIDs.h"
#include "parameters/StateMigration.h"

using namespace TestHelpers;

namespace
{
    constexpr double kRate = 48000.0;

    void setParam (AdvancedCompressorProcessor& p, const char* id, float value)
    {
        auto* param = p.getAPVTS().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }
    float getParam (AdvancedCompressorProcessor& p, const char* id) { return p.getAPVTS().getRawParameterValue (id)->load(); }

    using Settings = std::vector<std::pair<const char*, float>>;
    using Source = std::function<float (int channel, int sample)>;

    struct FakePlayHead : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override { return info; }
        PositionInfo info;
    };

    // Plays `source` through a plugin with these settings (a sidechain source
    // goes to the sidechain input) and returns the output.
    juce::AudioBuffer<float> render (const Settings& settings, const Source& source, int length, int block = 256,
                                     const Source& sidechain = nullptr, int* latency = nullptr, double bpm = 0.0)
    {
        AdvancedCompressorProcessor p;
        for (auto [id, value] : settings)
            setParam (p, id, value);
        p.enableAllBuses();
        p.setRateAndBufferSizeDetails (kRate, block);
        p.prepareToPlay (kRate, block);
        if (latency != nullptr)
            *latency = p.getLatencySamples();

        FakePlayHead playHead;
        if (bpm > 0.0)
            p.setPlayHead (&playHead);

        juce::AudioBuffer<float> out (2, length);
        juce::MidiBuffer midi;
        for (int start = 0; start < length; start += block)
        {
            const int n = juce::jmin (block, length - start);
            juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), n);
            b.clear();
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < n; ++i)
                    b.setSample (ch, i, ch < 2 ? source (ch, start + i) : (sidechain ? sidechain (ch - 2, start + i) : 0.0f));
            playHead.info.setBpm (bpm);
            playHead.info.setIsPlaying (true);
            playHead.info.setPpqPosition (start * bpm / (60.0 * kRate));
            p.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, start, b, ch, 0, n);
        }
        p.setPlayHead (nullptr);
        return out;
    }

    Source sine (double hz, float left, float right)
    {
        return [=] (int ch, int i) { return (ch == 0 ? left : right) * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / kRate); };
    }

    // Level of one frequency in one channel, in dB relative to a sine of amplitude 1
    float toneDB (const juce::AudioBuffer<float>& b, int ch, double hz, int start, int num)
    {
        double re = 0.0, im = 0.0;
        for (int i = start; i < start + num; ++i)
        {
            const double w = juce::MathConstants<double>::twoPi * hz * i / kRate;
            re += b.getSample (ch, i) * std::cos (w);
            im += b.getSample (ch, i) * std::sin (w);
        }
        return 20.0f * (float) std::log10 (2.0 * std::sqrt (re * re + im * im) / num + 1.0e-12);
    }

    float maxDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int start = 0)
    {
        float worst = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = start; i < a.getNumSamples(); ++i)
                worst = std::max (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return worst;
    }

    const Settings kNeutral { { ParamIDs::kRatio, 1.0f } };
    Settings neutralWith (const Settings& more)
    {
        auto all = kNeutral;
        all.insert (all.end(), more.begin(), more.end());
        return all;
    }
}

class SidechainEQTests : public juce::UnitTest
{
public:
    SidechainEQTests() : juce::UnitTest ("Sidechain EQ", "AdvancedCompressor") {}

    // Gain in dB of a sine in one channel; `other` is the amplitude in the other
    static float measure (SidechainEQ& eq, double hz, int channel = 0, float other = 0.0f)
    {
        eq.reset();
        const int total = 48000, start = 24000;
        juce::AudioBuffer<float> b (2, total);
        for (int i = 0; i < total; ++i)
        {
            const float s = (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / kRate);
            float l = channel == 0 ? s : other * s, r = channel == 1 ? s : other * s;
            eq.processStereo (l, r);
            b.setSample (0, i, l);
            b.setSample (1, i, r);
        }
        return toneDB (b, channel, hz, start, total - start);
    }

    static SidechainBand band (int shape, float freq, float gain = 0.0f, float q = 1.0f, int slope = 1, int channel = 0)
    {
        return { true, freq, gain, q, slope, shape, channel };
    }

    void runTest() override
    {
        beginTest ("The drawn curve is what the filter does, for every shape and slope");
        {
            for (int shape = SidechainBand::Bell; shape <= SidechainBand::BrickwallHighCut; ++shape)
                for (int slope = 0; slope < (SidechainBand::usesSlope (shape) ? 5 : 1); ++slope)
                {
                    SidechainEQ eq;
                    eq.prepare (kRate);
                    eq.setBand (2, band (shape, 1000.0f, 9.0f, 1.4f, slope));
                    for (double hz : { 60.0, 400.0, 900.0, 1100.0, 3000.0, 12000.0 })
                    {
                        const float drawn = (float) eq.getBandMagnitude (2, hz);
                        const float real = measure (eq, hz);
                        if (drawn > -90.0f)
                            expectWithinAbsoluteError (real, drawn, 0.15f, "shape " + juce::String (shape) + " slope " + juce::String (slope) + " at " + juce::String (hz));
                        else
                            expect (real < -85.0f);
                    }
                }
        }

        beginTest ("Shapes do what their names say");
        {
            SidechainEQ eq;
            eq.prepare (kRate);
            auto at = [&] (const SidechainBand& b, double hz) { eq.setBand (0, b); return measure (eq, hz); };
            expectWithinAbsoluteError (at (band (SidechainBand::Bell, 1000, 6), 1000), 6.0f, 0.05f);
            expect (at (band (SidechainBand::Notch, 1000), 1000) < -40.0f);
            expectWithinAbsoluteError (at (band (SidechainBand::BandPass, 1000), 1000), 0.0f, 0.05f);
            expect (at (band (SidechainBand::BandPass, 1000), 100) < -15.0f);
            expectWithinAbsoluteError (at (band (SidechainBand::TiltShelf, 1000, 6), 20), -at (band (SidechainBand::TiltShelf, 1000, 6), 20000), 0.5f, "tilt is not symmetric");
            expectWithinAbsoluteError (at (band (SidechainBand::AllPass, 1000), 1000), 0.0f, 0.05f);
            expect (at (band (SidechainBand::BrickwallLowCut, 1000), 700) < -60.0f);
            expectWithinAbsoluteError (at (band (SidechainBand::BrickwallLowCut, 1000), 1500), 0.0f, 0.2f);
            expect (at (band (SidechainBand::BrickwallHighCut, 1000), 1500) < -60.0f);
            for (int slope = 0; slope < 5; ++slope)
            {
                const float dbPerOct[] = { 6, 12, 24, 48, 96 };
                const float fall = at (band (SidechainBand::LowCut, 4000, 0, 1, slope), 2000) - at (band (SidechainBand::LowCut, 4000, 0, 1, slope), 1000);
                expectWithinAbsoluteError (fall, dbPerOct[slope], dbPerOct[slope] * 0.12f + 0.3f, "slope");
            }
        }

        beginTest ("A band can sit on left, right, mid or side alone");
        {
            auto gain = [&] (int channel, int heardIn, float other)
            {
                SidechainEQ eq;
                eq.prepare (kRate);
                eq.setBand (0, band (SidechainBand::Bell, 1000, 12, 1, 1, channel));
                return measure (eq, 1000.0, heardIn, other);
            };
            expectWithinAbsoluteError (gain (SidechainBand::Left, 0, 0.5f), 12.0f, 0.05f);
            expectWithinAbsoluteError (gain (SidechainBand::Left, 1, 0.5f), 0.0f, 0.05f);
            expectWithinAbsoluteError (gain (SidechainBand::Right, 1, 0.5f), 12.0f, 0.05f);
            expectWithinAbsoluteError (gain (SidechainBand::Right, 0, 0.5f), 0.0f, 0.05f);
            expectWithinAbsoluteError (gain (SidechainBand::Mid, 0, 1.0f), 12.0f, 0.05f);     // pure mid
            expectWithinAbsoluteError (gain (SidechainBand::Mid, 0, -1.0f), 0.0f, 0.05f);     // pure side
            expectWithinAbsoluteError (gain (SidechainBand::Side, 0, -1.0f), 12.0f, 0.05f);
            expectWithinAbsoluteError (gain (SidechainBand::Side, 0, 1.0f), 0.0f, 0.05f);
        }
    }
};
static SidechainEQTests sidechainEQTests;

class TriggerTests : public juce::UnitTest
{
public:
    TriggerTests() : juce::UnitTest ("Triggers", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Host sync pulses sit on the beat, at any speed, length and buffer size");
        {
            for (float speed : { 100.0f, 66.6667f, 150.0f })
                for (float length : { 50.0f, 20.0f })
                    for (int block : { 64, 777 })
                    {
                        HostSyncPulse pulse;
                        pulse.prepare (kRate);
                        pulse.setDivision (2);      // 1/4
                        pulse.setShape (0);         // square
                        pulse.setSpeed (speed);
                        pulse.setLength (length);
                        FakePlayHead head;
                        std::vector<float> out (96000);
                        for (int start = 0; start < (int) out.size(); start += block)
                        {
                            head.info.setBpm (125.0);
                            head.info.setIsPlaying (true);
                            head.info.setPpqPosition (start * 125.0 / (60.0 * kRate));
                            pulse.processBlock (&head, out.data() + start, juce::jmin (block, (int) out.size() - start));
                        }
                        const double period = 60.0 / 125.0 * kRate * 100.0 / speed;
                        int wrong = 0;
                        for (int i = 0; i < (int) out.size(); ++i)
                        {
                            const double phase = std::fmod ((double) i / period, 1.0);
                            if (std::abs (phase - length / 100.0) < 1.0e-3 || phase < 1.0e-3 || phase > 0.999)
                                continue;
                            wrong += (out[(size_t) i] > 0.5f) != (phase < length / 100.0);
                        }
                        expectEquals (wrong, 0);
                    }
        }

        beginTest ("The pulse is silent while the host is stopped");
        {
            HostSyncPulse pulse;
            pulse.prepare (kRate);
            FakePlayHead head;
            head.info.setBpm (120.0);
            head.info.setPpqPosition (0.0);
            head.info.setIsPlaying (false);
            std::vector<float> out (512, 1.0f);
            pulse.processBlock (&head, out.data(), 512);
            expectEquals (*std::max_element (out.begin(), out.end()), 0.0f);
        }

        beginTest ("Host sync ducks the audio in tempo");
        {
            const auto out = render ({ { ParamIDs::kHostSync, 1.0f }, { ParamIDs::kThreshold, -30.0f }, { ParamIDs::kRatio, 10.0f },
                                       { ParamIDs::kAttack, 1.0f }, { ParamIDs::kRelease, 20.0f } },
                                     sine (1000.0, 0.1f, 0.1f), 96000, 256, nullptr, nullptr, 120.0);
            // 1/4 at 120 bpm: 0.25 s down, 0.25 s up
            const float down = toneDB (out, 0, 1000.0, 48000 + 6000, 4800), up = toneDB (out, 0, 1000.0, 48000 + 18000, 4800);
            expect (down < up - 15.0f, "down " + juce::String (down) + " up " + juce::String (up));
            expectWithinAbsoluteError (up, -20.0f, 0.5f);
        }

        beginTest ("A MIDI trigger holds until the last held note ends");
        {
            MIDITrigger trigger;
            trigger.prepare (kRate);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
            midi.addEvent (juce::MidiMessage::noteOn (1, 64, 1.0f), 4800);
            midi.addEvent (juce::MidiMessage::noteOff (1, 60), 9600);
            midi.addEvent (juce::MidiMessage::noteOff (1, 64), 19200);
            std::vector<float> out (38400);
            trigger.processBlock (midi, out.data(), (int) out.size());
            expect (out[4000] > 0.95f);
            expect (out[18000] > 0.95f, "let go although a note is still held");
            expect (out[38000] < 0.01f);
        }

        beginTest ("The sidechain level moves the trigger, not the audio");
        {
            const Settings base { { ParamIDs::kThreshold, -30.0f }, { ParamIDs::kRatio, 4.0f }, { ParamIDs::kKnee, 0.0f } };
            auto quiet = base, loud = base;
            quiet.push_back ({ ParamIDs::kSCLevel, -36.0f });
            loud.push_back ({ ParamIDs::kSCLevel, 8.0f });
            const auto in = sine (1000.0, 0.1f, 0.1f);
            expectWithinAbsoluteError (toneDB (render (quiet, in, 48000), 0, 1000.0, 24000, 24000), -20.0f, 0.05f);
            const float a = toneDB (render (base, in, 48000), 0, 1000.0, 24000, 24000);
            const float b = toneDB (render (loud, in, 48000), 0, 1000.0, 24000, 24000);
            expectWithinAbsoluteError (a - b, 6.0f, 0.6f);      // 8 dB more over a 4:1 ratio, less the ripple
        }

        beginTest ("Listening to the external sidechain is in time with the audio");
        {
            int latency = 0;
            const Source silence = [] (int, int) { return 0.0f; };
            const Source click = [] (int ch, int i) { return i == 1000 ? (ch == 0 ? 0.5f : 0.25f) : 0.0f; };
            const auto out = render ({ { ParamIDs::kSCExternal, 1.0f }, { ParamIDs::kSCAudition, 1.0f }, { ParamIDs::kLookahead, 5.0f } },
                                     silence, 4096, 128, click, &latency);
            expect (latency >= 240);
            expectWithinAbsoluteError (out.getSample (0, 1000 + latency), 0.5f, 1.0e-4f);
            expectWithinAbsoluteError (out.getSample (1, 1000 + latency), 0.25f, 1.0e-4f);
        }

        beginTest ("Hearing the gain reduction: silent while nothing is compressed");
        {
            const Settings base { { ParamIDs::kTrigAudition, 1.0f }, { ParamIDs::kThreshold, -30.0f } };
            const auto below = render (base, sine (1000.0, 0.005f, 0.005f), 24000);
            const auto above = render (base, sine (1000.0, 0.5f, 0.5f), 24000);
            expect (rmsDB (below, 0, 12000, 12000) < -120.0f);
            expect (rmsDB (above, 0, 12000, 12000) > -20.0f);
        }
    }
};
static TriggerTests triggerTests;

class AutoThresholdTests : public juce::UnitTest
{
public:
    AutoThresholdTests() : juce::UnitTest ("Auto threshold", "AdvancedCompressor") {}

    void runTest() override
    {
        const Settings settings { { ParamIDs::kAutoThresh, 1.0f }, { ParamIDs::kThreshold, -24.0f }, { ParamIDs::kRatio, 4.0f } };

        // Notes of 300 ms with gaps
        auto notes = [] (float amplitude)
        {
            return [amplitude] (int, int i)
            {
                const float env = (i % 24000) < 14400 ? 1.0f : 0.1f;
                return amplitude * env * (float) std::sin (juce::MathConstants<double>::twoPi * 500.0 * i / kRate);
            };
        };

        beginTest ("Loud and quiet material is compressed by the same amount");
        {
            float reduction[2];
            int k = 0;
            for (float dB : { -6.0f, -36.0f })
            {
                const float amp = juce::Decibels::decibelsToGain (dB);
                const auto out = render (settings, notes (amp), 480000);
                reduction[k++] = toneDB (out, 0, 500.0, 432000 + 4800, 7200) - dB;
            }
            expectWithinAbsoluteError (reduction[0], reduction[1], 0.3f);
            expect (reduction[0] < -1.0f, "no compression at all");
        }

        beginTest ("A fade at the start of playback does not count as the level");
        {
            AutoThreshold follower;
            follower.prepare (kRate);
            auto run = [&] (int from, int to)
            {
                for (int i = from; i < to; ++i)
                    follower.processSample (std::abs (0.25f * juce::jmin (1.0f, (float) i / 480.0f) * (float) std::sin (0.05 * i)));
                return follower.getThresholdOffset();
            };
            const float early = run (0, 2400);
            expectWithinAbsoluteError (early, run (2400, 240000), 1.0f);
        }

        beginTest ("The result does not depend on the buffer size");
        {
            const auto a = render (settings, notes (0.4f), 96000, 512);
            const auto b = render (settings, notes (0.4f), 96000, 37);
            expect (maxDifference (a, b) < 1.0e-6f);
        }

        beginTest ("A pause does not pull the threshold down");
        {
            AutoThreshold follower;
            follower.prepare (kRate);
            for (int i = 0; i < 240000; ++i)
                follower.processSample (0.5f);
            const float before = follower.getThresholdOffset();
            for (int i = 0; i < 480000; ++i)
                follower.processSample (0.0f);
            expectWithinAbsoluteError (follower.getThresholdOffset(), before, 1.5f);
        }
    }
};
static AutoThresholdTests autoThresholdTests;

class TTMTests : public juce::UnitTest
{
public:
    TTMTests() : juce::UnitTest ("Three-band TTM", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("The three bands sum to a flat response, and the dry signal matches their phase");
        {
            ThreeBandSplitter splitter;
            ThreeBandPhase phase;
            splitter.prepare (kRate);
            phase.prepare (kRate);
            juce::Random rng (3);
            float worst = 0.0f;
            for (int i = 0; i < 48000; ++i)
            {
                const float x = rng.nextFloat() - 0.5f;
                const auto bands = splitter.process (x);
                worst = std::max (worst, std::abs (bands[0] + bands[1] + bands[2] - phase.process (x)));
            }
            expect (worst < 1.0e-4f, juce::String (worst));
        }

        beginTest ("At ratio 1 it is flat at every mix");
        {
            for (float mix : { 50.0f, 100.0f })
                for (double hz : { 40.0, 90.0, 300.0, 2500.0, 9000.0 })
                {
                    const auto out = render (neutralWith ({ { ParamIDs::kCompStyle, 13.0f }, { ParamIDs::kMix, mix } }),
                                             sine (hz, 0.25f, 0.25f), 48000);
                    expectWithinAbsoluteError (toneDB (out, 0, hz, 24000, 24000), -12.04f, 0.05f, juce::String (hz));
                }
        }

        beginTest ("A loud bass does not pull down the treble");
        {
            const Settings s { { ParamIDs::kCompStyle, 13.0f }, { ParamIDs::kThreshold, -20.0f }, { ParamIDs::kRatio, 4.0f }, { ParamIDs::kKnee, 0.0f } };
            const auto treble = sine (8000.0, 0.1f, 0.1f);
            const auto bass = sine (40.0, 0.8f, 0.8f);
            const auto alone = render (s, treble, 96000);
            const auto both = render (s, [&] (int ch, int i) { return treble (ch, i) + bass (ch, i); }, 96000);
            expectWithinAbsoluteError (toneDB (both, 0, 8000.0, 48000, 48000), toneDB (alone, 0, 8000.0, 48000, 48000), 0.3f);
            expect (toneDB (both, 0, 40.0, 48000, 48000) < -6.0f, "bass is not compressed");
        }

        beginTest ("Noise floor and silence are not blown up");
        {
            const auto out = render ({ { ParamIDs::kCompStyle, 13.0f }, { ParamIDs::kThreshold, -10.0f }, { ParamIDs::kRatio, 100.0f } },
                                     sine (1000.0, 3.0e-5f, 3.0e-5f), 48000);       // -90 dB
            expect (rmsDB (out, 0, 24000, 24000) < -88.0f);
        }
    }
};
static TTMTests ttmTests;

class WetDryTests : public juce::UnitTest
{
public:
    WetDryTests() : juce::UnitTest ("Wet, dry, stereo and character", "AdvancedCompressor") {}

    void runTest() override
    {
        const auto tone = sine (1000.0, 0.2f, 0.1f);
        auto level = [&] (const Settings& s, int ch) { return toneDB (render (s, tone, 24000), ch, 1000.0, 12000, 12000); };
        const float inL = 20.0f * std::log10 (0.2f), inR = 20.0f * std::log10 (0.1f);

        beginTest ("Dry gain adds the untouched signal");
        {
            expectWithinAbsoluteError (level (neutralWith ({ { ParamIDs::kDryGain, -60.0f } }), 0), inL, 0.01f);
            expectWithinAbsoluteError (level (neutralWith ({ { ParamIDs::kDryGain, 0.0f } }), 0), inL + 6.02f, 0.01f);
            expectWithinAbsoluteError (level (neutralWith ({ { ParamIDs::kDryGain, 0.0f }, { ParamIDs::kLookahead, 5.0f }, { ParamIDs::kOversample, 2.0f } }), 0),
                                       inL + 6.02f, 0.02f, "dry and wet are not in time");
        }

        beginTest ("Wet pan: left/right or mid/side");
        {
            expect (level (neutralWith ({ { ParamIDs::kWetPan, 1.0f }, { ParamIDs::kWetPanMode, 1.0f } }), 0) < -100.0f);
            expectWithinAbsoluteError (level (neutralWith ({ { ParamIDs::kWetPan, 1.0f }, { ParamIDs::kWetPanMode, 1.0f } }), 1), inR, 0.01f);
            // Fully to mid leaves (0.2 + 0.1) / 2 on both sides
            for (int ch : { 0, 1 })
                expectWithinAbsoluteError (level (neutralWith ({ { ParamIDs::kWetPan, -1.0f }, { ParamIDs::kWetPanMode, 0.0f } }), ch), 20.0f * std::log10 (0.15f), 0.01f);
        }

        beginTest ("M/S amount: 100 compresses only the target, 0 both");
        {
            const Source mid = sine (1000.0, 0.5f, 0.5f), side = sine (300.0, 0.05f, -0.05f);
            const Source both = [=] (int ch, int i) { return mid (ch, i) + side (ch, i); };
            auto run = [&] (float amount)
            {
                return render ({ { ParamIDs::kStereoMode, 3.0f }, { ParamIDs::kMSAmount, amount }, { ParamIDs::kThreshold, -30.0f } }, both, 48000);
            };
            const auto full = run (100.0f), none = run (0.0f);
            const float midIn = 20.0f * std::log10 (0.5f), sideIn = 20.0f * std::log10 (0.05f);
            expectWithinAbsoluteError (toneDB (full, 0, 1000.0, 24000, 24000), midIn, 0.05f);   // mid only triggers
            expect (toneDB (full, 0, 300.0, 24000, 24000) < sideIn - 6.0f);
            expect (toneDB (none, 0, 1000.0, 24000, 24000) < midIn - 6.0f);
            expectWithinAbsoluteError (toneDB (none, 0, 300.0, 24000, 24000), toneDB (full, 0, 300.0, 24000, 24000), 0.1f);
        }

        beginTest ("Character before the compression hears the loud input");
        {
            // The 3rd harmonic shows how hard the saturation is driven
            auto harmonic = [&] (float route)
            {
                const auto out = render ({ { ParamIDs::kCharMode, 1.0f }, { ParamIDs::kCharDrive, 12.0f }, { ParamIDs::kCharRoute, route },
                                           { ParamIDs::kThreshold, -40.0f }, { ParamIDs::kRatio, 10.0f }, { ParamIDs::kOversample, 1.0f } },
                                         sine (1000.0, 0.5f, 0.5f), 48000);
                return toneDB (out, 0, 3000.0, 24000, 24000) - toneDB (out, 0, 1000.0, 24000, 24000);
            };
            expect (harmonic (1.0f) > harmonic (0.0f) + 10.0f);
        }

        beginTest ("A fixed maximum lookahead keeps the latency while the lookahead moves");
        {
            int a = 0, b = 0, c = 0;
            const Settings fixed { { ParamIDs::kLookaheadMax, 5.0f }, { ParamIDs::kThreshold, -30.0f } };    // 10 ms
            auto shortLA = fixed, longLA = fixed;
            shortLA.push_back ({ ParamIDs::kLookahead, 1.0f });
            longLA.push_back ({ ParamIDs::kLookahead, 10.0f });
            const auto noise = [] (int, int i) { return 0.4f * (float) std::sin (0.37 * i) * ((i / 6000) % 2 == 0 ? 0.05f : 1.0f); };
            const auto shortOut = render (shortLA, noise, 48000, 256, nullptr, &a);
            render (longLA, noise, 48000, 256, nullptr, &b);
            expectEquals (a, 480);
            expectEquals (b, 480);

            // Same sound as 1 ms with an automatic maximum, only later
            const auto automatic = render ({ { ParamIDs::kThreshold, -30.0f }, { ParamIDs::kLookahead, 1.0f } }, noise, 48000, 256, nullptr, &c);
            expectEquals (c, 48);
            float worst = 0.0f;
            for (int i = 2000; i < 48000; ++i)
                worst = std::max (worst, std::abs (shortOut.getSample (0, i) - automatic.getSample (0, i - (a - c))));
            expect (worst < 1.0e-5f, juce::String (worst));
        }

        beginTest ("The bypass parameter passes the input, delayed by the latency");
        {
            int latency = 0;
            const auto out = render ({ { ParamIDs::kBypass, 1.0f }, { ParamIDs::kThreshold, -40.0f }, { ParamIDs::kLookahead, 5.0f } }, tone, 24000, 256, nullptr, &latency);
            float worst = 0.0f;
            for (int i = 4000; i < 24000; ++i)
                worst = std::max (worst, std::abs (out.getSample (0, i) - tone (0, i - latency)));
            expect (worst < 1.0e-5f, juce::String (worst));
        }
    }
};
static WetDryTests wetDryTests;

class SessionTests : public juce::UnitTest
{
public:
    SessionTests() : juce::UnitTest ("Presets and sessions", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Old M>S sessions keep their sound: M/S amount becomes 0");
        {
            auto load = [] (int mode)
            {
                AdvancedCompressorProcessor a;
                setParam (a, ParamIDs::kStereoMode, (float) mode);
                auto state = a.getAPVTS().copyState();
                state.removeChild (StateMigration::findParameter (state, ParamIDs::kMSAmount), nullptr);
                juce::MemoryBlock data;
                juce::AudioProcessor::copyXmlToBinary (*state.createXml(), data);
                AdvancedCompressorProcessor b;
                b.setStateInformation (data.getData(), (int) data.getSize());
                return getParam (b, ParamIDs::kMSAmount);
            };
            expectEquals (load (3), 0.0f);
            expectEquals (load (4), 0.0f);
            expectEquals (load (1), 100.0f);
            expectEquals (load (0), 100.0f);
        }

        beginTest ("Sessions saved after an old version loaded a user preset load again");
        {
            AdvancedCompressorProcessor a;
            setParam (a, ParamIDs::kThreshold, -33.0f);
            auto xml = a.getAPVTS().copyState().createXml();
            xml->setTagName ("ParameterState");
            juce::MemoryBlock data;
            juce::AudioProcessor::copyXmlToBinary (*xml, data);
            AdvancedCompressorProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());
            expectWithinAbsoluteError (getParam (b, ParamIDs::kThreshold), -33.0f, 0.01f);
        }

        beginTest ("A user preset brings back its settings, leaves the global ones, and the session still saves");
        {
            AdvancedCompressorProcessor a;
            auto& presets = a.getPresetManager();
            const juce::String name = "pfs unit test " + juce::Uuid().toString().substring (0, 8);
            setParam (a, ParamIDs::kThreshold, -37.0f);
            setParam (a, "sc_band2_freq", 432.0f);
            expect (presets.saveCurrentAsPreset (name));
            setParam (a, ParamIDs::kThreshold, -10.0f);
            setParam (a, "sc_band2_freq", 1000.0f);
            setParam (a, ParamIDs::kOversample, 2.0f);

            int index = -1;
            for (int i = 0; i < (int) presets.getAllPresets().size(); ++i)
                if (presets.getAllPresets()[(size_t) i].name == name)
                    index = i;
            expect (index >= 0);
            if (index >= 0)
            {
                presets.applyPreset (index);
                expectWithinAbsoluteError (getParam (a, ParamIDs::kThreshold), -37.0f, 0.01f);
                expectWithinAbsoluteError (getParam (a, "sc_band2_freq"), 432.0f, 0.5f);
                expectEquals (getParam (a, ParamIDs::kOversample), 2.0f);

                juce::MemoryBlock data;
                a.getStateInformation (data);
                AdvancedCompressorProcessor b;
                b.setStateInformation (data.getData(), (int) data.getSize());
                expectWithinAbsoluteError (getParam (b, ParamIDs::kThreshold), -37.0f, 0.01f);
                presets.deleteUserPreset (index);
            }
        }

        beginTest ("Auto threshold can be locked against presets");
        {
            AdvancedCompressorProcessor a;
            setParam (a, ParamIDs::kAutoThresh, 1.0f);
            a.getPresetManager().setAutoThresholdLocked (true);
            a.getPresetManager().applyPreset (0);
            expectEquals (getParam (a, ParamIDs::kAutoThresh), 1.0f);
            a.getPresetManager().setAutoThresholdLocked (false);
            a.getPresetManager().applyPreset (0);
            expectEquals (getParam (a, ParamIDs::kAutoThresh), 0.0f);
        }

        beginTest ("Copying to the other A/B slot works from both sides");
        {
            AdvancedCompressorProcessor p;
            p.toggleAB();                                   // on B
            setParam (p, ParamIDs::kThreshold, -44.0f);
            p.copyToOtherSlot();
            setParam (p, ParamIDs::kThreshold, -5.0f);
            p.toggleAB();                                   // on A: has the copy
            expectWithinAbsoluteError (getParam (p, ParamIDs::kThreshold), -44.0f, 0.01f);
            p.toggleAB();
            expectWithinAbsoluteError (getParam (p, ParamIDs::kThreshold), -5.0f, 0.01f);
        }

        beginTest ("The window comes back in its size, and compact mode with it");
        {
            AdvancedCompressorProcessor a;
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor (a.createEditor());
                editor->setSize (1100, 700);
            }
            juce::MemoryBlock data;
            a.getStateInformation (data);
            AdvancedCompressorProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());
            std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
            expectEquals (editor->getWidth(), 1100);
            expectEquals (editor->getHeight(), 700);

            auto& e = dynamic_cast<AdvancedCompressorEditor&> (*editor);
            for (int tab = 0; tab < 3; ++tab)
            {
                e.getControlStrip().setActiveTab (tab);
                e.setCompact (true);
                expect (e.getHeight() < 450, "compact height " + juce::String (e.getHeight()));
                e.setCompact (false);
                expectEquals (e.getHeight(), 700);
            }
        }
    }
};
static SessionTests sessionTests;
