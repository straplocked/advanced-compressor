/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * True Ratio: the feedback styles (Classic, Bus, Vari-Mu) reach the dialled
 * ratio instead of stopping at 2:1.
 */

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/CompressorEngine.h"
#include "dsp/StaticCurve.h"
#include "parameters/ParameterIDs.h"

namespace
{
    constexpr double kSR = 48000.0;
    constexpr float kThreshold = -40.0f;

    juce::AudioBuffer<float> makeTone (float levelDB, int numSamples)
    {
        juce::AudioBuffer<float> tone (2, numSamples);
        const float amp = juce::Decibels::decibelsToGain (levelDB);
        for (int i = 0; i < numSamples; ++i)
            for (int ch = 0; ch < 2; ++ch)
                tone.setSample (ch, i, amp * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / kSR));
        return tone;
    }

    CompressorParameters makeParams (CompressorStyle style, float ratio, bool trueRatio)
    {
        CompressorParameters p;
        p.style = (int) style;
        p.threshold = kThreshold;
        p.ratio = ratio;
        p.knee = 0.0f;
        p.attackMs = 5.0f;
        p.releaseMs = 50.0f;
        p.trueRatio = trueRatio;
        p.analyzerOn = false;
        return p;
    }

    juce::AudioBuffer<float> render (const CompressorParameters& p, juce::AudioBuffer<float> audio)
    {
        CompressorEngine engine;
        engine.updateParameters (p);
        engine.prepare (kSR, 512, 2);
        juce::MidiBuffer midi;
        for (int start = 0; start < audio.getNumSamples(); start += 512)
        {
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, start,
                                           juce::jmin (512, audio.getNumSamples() - start));
            engine.updateParameters (p);
            engine.process (view, nullptr, midi, nullptr);
        }
        return audio;
    }

    /** Level of a steady tone after the compressor, in the last 100 ms. */
    float outputLevel (const CompressorParameters& p, float inputDB)
    {
        const auto out = render (p, makeTone (inputDB, 48000));
        return juce::Decibels::gainToDecibels (out.getRMSLevel (0, 48000 - 4800, 4800) * juce::MathConstants<float>::sqrt2);
    }

    /** What a rise of the input is divided by, far above the threshold. */
    float measuredRatio (CompressorStyle style, float ratio, bool trueRatio)
    {
        const auto p = makeParams (style, ratio, trueRatio);
        return 20.0f / (outputLevel (p, 0.0f) - outputLevel (p, -20.0f));
    }

    bool isFeedback (int style) { return getStyleBehavior (static_cast<CompressorStyle> (style)).feedback; }
}

class TrueRatioTests : public juce::UnitTest
{
public:
    TrueRatioTests() : juce::UnitTest ("True ratio", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("Off: the feedback styles stay below 2:1. On: Classic and Bus give the dialled ratio");
        for (auto style : { CompressorStyle::Classic, CompressorStyle::Bus })
            for (float ratio : { 2.0f, 4.0f, 10.0f, 100.0f })
            {
                const auto where = "style " + juce::String ((int) style) + ", " + juce::String (ratio) + ":1";
                expectLessThan (measuredRatio (style, ratio, false), 2.05f, where);
                expectWithinAbsoluteError (1.0f / measuredRatio (style, ratio, true), 1.0f / ratio, 0.01f, where);
            }

        beginTest ("On: Vari-Mu gets to the dialled ratio 20 dB over the threshold, gently before that");
        for (float ratio : { 4.0f, 10.0f })
        {
            const auto p = makeParams (CompressorStyle::VariMu, ratio, true);
            auto ratioAt = [&] (float overDB)
            {
                // The RMS detector reads a sine 3 dB below its peak
                const float in = kThreshold + overDB + 3.01f;
                return overDB / (outputLevel (p, in) - in + overDB);
            };
            expectWithinAbsoluteError (1.0f / ratioAt (30.0f), 1.0f / ratio, 0.02f);
            expectLessThan (ratioAt (5.0f), 0.6f * ratio);
            expect (measuredRatio (CompressorStyle::VariMu, ratio, false) < 2.05f);
        }

        beginTest ("The displayed curve is what the engine does, for every style");
        for (int style = 0; style < 14; ++style)
            for (float levelDB : { -50.0f, -36.0f, -20.0f, -3.0f })
            {
                auto p = makeParams (static_cast<CompressorStyle> (style), 6.0f, true);
                p.knee = 6.0f;
                juce::AudioBuffer<float> in (2, 48000);
                const float amp = juce::Decibels::decibelsToGain (levelDB);
                for (int ch = 0; ch < 2; ++ch)
                    juce::FloatVectorOperations::fill (in.getWritePointer (ch), amp, in.getNumSamples());
                const auto out = render (p, in);
                expectWithinAbsoluteError (juce::Decibels::gainToDecibels (out.getSample (0, 47999) / amp),
                                           StaticCurve::gainDB (levelDB, p.threshold, p.ratio, p.knee, p.range, style, true), 0.05f,
                                           "style " + juce::String (style) + " @ " + juce::String (levelDB) + " dB");
            }

        beginTest ("The other styles do not change");
        for (int style = 0; style < 14; ++style)
        {
            const auto tone = makeTone (-10.0f, 9600);
            const auto off = render (makeParams (static_cast<CompressorStyle> (style), 4.0f, false), tone);
            const auto on = render (makeParams (static_cast<CompressorStyle> (style), 4.0f, true), tone);
            bool same = true;
            for (int i = 0; i < tone.getNumSamples(); ++i)
                same = same && juce::exactlyEqual (off.getSample (0, i), on.getSample (0, i));
            expect (same != isFeedback (style), "style " + juce::String (style));
        }

        beginTest ("Switching while it plays moves the gain at the speed of the attack");
        for (auto style : { CompressorStyle::Classic, CompressorStyle::Bus, CompressorStyle::VariMu })
        {
            CompressorCore core;
            core.prepare (kSR);
            core.setThreshold (kThreshold);
            core.setRatio (10.0f);
            core.setAttack (5.0f);
            core.setRelease (50.0f);
            float previous = 0.0f, biggestStep = 0.0f;
            for (int i = 0; i < 48000; ++i)
            {
                core.setStyle (style, (i / 12000) % 2 == 1);
                const float gain = core.processSidechain (0.7f * (float) std::sin (juce::MathConstants<double>::twoPi * 100.0 * i / kSR));
                if (i >= 6000)
                    biggestStep = std::max (biggestStep, std::abs (gain - previous));
                previous = gain;
            }
            expectLessThan (biggestStep, 0.2f, "style " + juce::String ((int) style));
        }

        beginTest ("Off by default, and off in sessions from before it existed");
        {
            AdvancedCompressorProcessor p;
            auto* parameter = p.getAPVTS().getParameter (ParamIDs::kTrueRatio);
            expectEquals (parameter->getDefaultValue(), 0.0f);

            juce::MemoryBlock state;
            p.getStateInformation (state);
            auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto* saved = xml->getChildByAttribute ("id", ParamIDs::kTrueRatio);
            expect (saved != nullptr);
            xml->removeChildElement (saved, true);
            juce::MemoryBlock oldState;
            juce::AudioProcessor::copyXmlToBinary (*xml, oldState);

            parameter->setValueNotifyingHost (1.0f);
            p.setStateInformation (oldState.getData(), (int) oldState.getSize());
            expectEquals (parameter->getValue(), 0.0f);
        }

        beginTest ("The button is only active for the styles it changes");
        {
            AdvancedCompressorProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* button = find (*editor, "bottom.trueRatio");
            expect (button != nullptr);
            auto* style = p.getAPVTS().getParameter (ParamIDs::kCompStyle);
            for (int i = 0; i < 14; ++i)
            {
                style->setValueNotifyingHost (style->convertTo0to1 ((float) i));
                expect (button->isEnabled() == isFeedback (i), "style " + juce::String (i));
            }
        }
    }

private:
    static juce::Component* find (juce::Component& parent, const juce::String& id)
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getComponentID() == id)
                return child;
            if (auto* found = find (*child, id))
                return found;
        }
        return nullptr;
    }
};

static TrueRatioTests trueRatioTests;
