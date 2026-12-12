/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <juce_audio_processors/juce_audio_processors.h>
#include "TestHelpers.h"
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

using namespace TestHelpers;

class ProcessorTests : public juce::UnitTest
{
public:
    ProcessorTests() : juce::UnitTest ("Processor", "AdvancedCompressor") {}

    static void setParam (AdvancedCompressorProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.getAPVTS().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    void runTest() override
    {
        beginTest ("State round-trip restores every parameter");
        {
            AdvancedCompressorProcessor a;
            juce::Random rng (1234);
            for (auto* param : a.getParameters())
                param->setValueNotifyingHost (rng.nextFloat());

            juce::MemoryBlock state;
            a.getStateInformation (state);

            AdvancedCompressorProcessor b;
            b.setStateInformation (state.getData(), (int) state.getSize());

            auto pa = a.getParameters();
            auto pb = b.getParameters();
            expectEquals (pa.size(), pb.size());
            for (int i = 0; i < pa.size(); ++i)
            {
                if (pa[i]->isDiscrete() || pa[i]->isBoolean())
                    expectEquals (pb[i]->getCurrentValueAsText(), pa[i]->getCurrentValueAsText(), pa[i]->getName (64));
                else
                    expectWithinAbsoluteError (pb[i]->getValue(), pa[i]->getValue(), 1e-6f, pa[i]->getName (64));
            }
        }

        beginTest ("Garbage state is ignored");
        {
            AdvancedCompressorProcessor p;
            const char junk[] = "not a valid state blob";
            p.setStateInformation (junk, (int) sizeof (junk));
            p.setStateInformation (nullptr, 0);
            expect (true);
        }

        beginTest ("Bus layouts: mono and stereo accepted, others rejected");
        {
            AdvancedCompressorProcessor p;
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::mono());
            l.inputBuses.add (juce::AudioChannelSet::disabled());
            l.outputBuses.add (juce::AudioChannelSet::mono());
            expect (p.checkBusesLayoutSupported (l));
            l.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            l.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            expect (p.checkBusesLayoutSupported (l));
            l.inputBuses.getReference (0) = juce::AudioChannelSet::create5point1();
            l.outputBuses.getReference (0) = juce::AudioChannelSet::create5point1();
            expect (! p.checkBusesLayoutSupported (l));
        }

        beginTest ("Latency is reported in prepareToPlay and bypass is latency-compensated");
        {
            AdvancedCompressorProcessor p;
            setParam (p, ParamIDs::kLookahead, 5.0f);
            setParam (p, ParamIDs::kOversample, 1.0f);
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            const int latency = p.getLatencySamples();
            expect (latency >= 240, "latency " + juce::String (latency));

            juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), 512);
            juce::MidiBuffer midi;
            std::vector<float> out;
            for (int blk = 0; blk < 4; ++blk)
            {
                b.clear();
                if (blk == 0) { b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f); }
                p.processBlockBypassed (b, midi);
                for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
            }
            expectWithinAbsoluteError (out[(size_t) latency], 1.0f, 1e-6f);
            expectWithinAbsoluteError (out[0], 0.0f, 1e-6f);
            p.releaseResources();
        }

        beginTest ("processBlock with sidechain bus, varying block sizes, stays finite");
        {
            AdvancedCompressorProcessor p;
            setParam (p, ParamIDs::kThreshold, -30.0f);
            setParam (p, ParamIDs::kSCExternal, 1.0f);
            p.enableAllBuses();
            p.prepareToPlay (44100.0, 256);
            juce::MidiBuffer midi;
            int ph = 0;
            for (int n : { 256, 1, 17, 1024, 0, 255 })
            {
                juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), n);
                fillSine (b, 220.0, 44100.0, 0.7f, ph);
                p.processBlock (b, midi);
                expect (allFinite (b), "block " + juce::String (n));
            }
            p.releaseResources();
        }

        beginTest ("MIDI learn: learn, apply CC, persist through state");
        {
            AdvancedCompressorProcessor p;
            auto& learn = p.getMIDILearnManager();
            learn.startLearning (ParamIDs::kThreshold);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, 0), 0);
            learn.processMidi (midi);
            expect (! learn.isLearning());
            expectEquals (learn.getParamForCC (74), juce::String (ParamIDs::kThreshold));
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -60.0f, 0.01f);

            juce::MemoryBlock state;
            p.getStateInformation (state);
            AdvancedCompressorProcessor q;
            q.setStateInformation (state.getData(), (int) state.getSize());
            expectEquals (q.getMIDILearnManager().getParamForCC (74), juce::String (ParamIDs::kThreshold));
        }

        beginTest ("Undo reverts one edit gesture at a time");
        {
            AdvancedCompressorProcessor p;
            auto* thr = p.getAPVTS().getParameter (ParamIDs::kThreshold);
            auto gesture = [&] (float plain)
            {
                thr->beginChangeGesture();
                thr->setValueNotifyingHost (thr->convertTo0to1 (plain));
                thr->endChangeGesture();
                p.getAPVTS().copyState();   // flushes parameter values into the ValueTree
            };
            gesture (-30.0f);
            gesture (-45.0f);
            p.getUndoManager().undo();
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -30.0f, 0.05f);
        }

        beginTest ("Host automation and MIDI CC never enter the undo history");
        {
            AdvancedCompressorProcessor p;
            auto* thr = p.getAPVTS().getParameter (ParamIDs::kThreshold);
            auto* ratio = p.getAPVTS().getParameter (ParamIDs::kRatio);
            for (int i = 0; i < 200; ++i)   // automation playback: no gestures
            {
                thr->setValueNotifyingHost ((float) i / 200.0f);
                p.getAPVTS().copyState();
            }
            expect (! p.getUndoManager().canUndo(), "automation was recorded as an undo step");

            // A user gesture, then automation moves the value again: undo
            // returns to the value before the gesture, redo to its end value.
            thr->setValueNotifyingHost (thr->convertTo0to1 (-12.0f));
            ratio->beginChangeGesture();
            ratio->setValueNotifyingHost (ratio->convertTo0to1 (8.0f));
            ratio->endChangeGesture();
            const float ratioBefore = 4.0f;
            for (int i = 0; i < 50; ++i)
                thr->setValueNotifyingHost ((float) i / 50.0f);
            expect (p.getUndoManager().undo());
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kRatio)->load(), ratioBefore, 0.01f);
            expect (! p.getUndoManager().canUndo(), "only the gesture should be undoable");
            expect (p.getUndoManager().redo());
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kRatio)->load(), 8.0f, 0.01f);
        }

        beginTest ("A preset load is one undo step");
        {
            AdvancedCompressorProcessor p;
            auto& pm = p.getPresetManager();
            expect (pm.getAllPresets().size() > 1);
            setParam (p, ParamIDs::kThreshold, -7.0f);   // not a gesture: not undoable itself
            std::vector<float> before;
            for (auto* prm : p.getParameters())
                before.push_back (prm->getValue());

            pm.applyPreset (1);
            bool changed = false;
            for (size_t i = 0; i < before.size(); ++i)
                changed = changed || p.getParameters()[(int) i]->getValue() != before[i];
            expect (changed, "preset 1 should change something");

            expect (p.getUndoManager().undo());
            for (size_t i = 0; i < before.size(); ++i)
                expectWithinAbsoluteError (p.getParameters()[(int) i]->getValue(), before[i], 1.0e-6f,
                                           p.getParameters()[(int) i]->getName (64));
            expect (! p.getUndoManager().canUndo());
        }

        beginTest ("A/B slots are saved with the session");
        {
            AdvancedCompressorProcessor p;
            setParam (p, ParamIDs::kThreshold, -10.0f);
            p.toggleAB();                                  // on B
            setParam (p, ParamIDs::kThreshold, -40.0f);

            juce::MemoryBlock state;
            p.getStateInformation (state);
            AdvancedCompressorProcessor q;
            q.setStateInformation (state.getData(), (int) state.getSize());
            expect (! q.isStateA(), "should reload on B");
            expectWithinAbsoluteError (q.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -40.0f, 0.05f);
            q.toggleAB();                                  // back to A
            expectWithinAbsoluteError (q.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -10.0f, 0.05f);

            // Saving again does not nest A/B trees inside each other
            juce::MemoryBlock s2, s3;
            q.getStateInformation (s2);
            AdvancedCompressorProcessor r;
            r.setStateInformation (s2.getData(), (int) s2.getSize());
            r.getStateInformation (s3);
            expect (s2 == s3, "A/B state not stable across round trips");
            auto xml = juce::AudioProcessor::getXmlFromBinary (s3.getData(), (int) s3.getSize());
            int abCount = 0;
            std::function<void (const juce::XmlElement&)> count = [&] (const juce::XmlElement& e)
            {
                if (e.hasTagName ("ABCompare")) ++abCount;
                for (auto* c : e.getChildIterator()) count (*c);
            };
            count (*xml);
            expectEquals (abCount, 1);
        }

        beginTest ("A/B toggle swaps and restores");
        {
            AdvancedCompressorProcessor p;
            setParam (p, ParamIDs::kThreshold, -10.0f);
            p.toggleAB();      // now on B (B starts as default/unset -> keeps current)
            setParam (p, ParamIDs::kThreshold, -40.0f);
            p.toggleAB();      // back to A
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -10.0f, 0.05f);
            p.toggleAB();      // B again
            expectWithinAbsoluteError (p.getAPVTS().getRawParameterValue (ParamIDs::kThreshold)->load(), -40.0f, 0.05f);
        }
    }
};

static ProcessorTests processorTests;
