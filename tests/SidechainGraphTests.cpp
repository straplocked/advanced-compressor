/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Mouse and keys in the sidechain EQ graph: several bands at once, typed
 * values, clipboard, undo.
 */

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "parameters/SidechainBandEditor.h"
#include "ui/components/SidechainEQDisplay.h"
#include "utils/Constants.h"

namespace
{
    using Band = SidechainBand;
    using Editor = SidechainBandEditor;

    const auto kLeft = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    // Cmd on macOS, where Ctrl-click is a right-click; Ctrl elsewhere
    const auto kCmd = kLeft.withFlags (juce::ModifierKeys::commandModifier);
    const auto kShift = kLeft.withFlags (juce::ModifierKeys::shiftModifier);
    const auto kAlt = kLeft.withFlags (juce::ModifierKeys::altModifier);

    struct Graph
    {
        Graph()
        {
            display.setSize (600, 300);
            // A low cut, two bells and a high shelf
            set (0, { true, 100.0f, 0.0f, 1.0f, 1, Band::LowCut, Band::Stereo });
            set (2, { true, 500.0f, -6.0f, 1.0f, 1, Band::Bell, Band::Stereo });
            set (3, { true, 2000.0f, 4.0f, 2.0f, 1, Band::Bell, Band::Mid });
            set (4, { true, 8000.0f, 3.0f, 0.7f, 1, Band::HighShelf, Band::Stereo });
            p.getUndoManager().clearUndoHistory();
            display.selectBand (0);
            display.selectBand (2);
            wheel ({ 5.0f, 5.0f }, 0.1f);       // reads the bands
        }

        void set (int band, const Band& b)
        {
            const float values[] = { b.on ? 1.0f : 0.0f, b.freq, b.gain, b.q, (float) b.slope, (float) b.shape, (float) b.channel };
            for (int s = 0; s < Editor::numSettings; ++s)
                bands.set (band, (Editor::Setting) s, values[s]);
        }

        juce::MouseEvent event (juce::Point<float> at, juce::Point<float> down, juce::ModifierKeys mods, int clicks = 1)
        {
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                     &display, &display, now, down, now, clicks, at != down };
        }

        void drag (juce::Point<float> from, juce::Point<float> by, juce::ModifierKeys mods = kLeft)
        {
            display.mouseDown (event (from, from, mods));
            for (float t : { 0.3f, 0.7f, 1.0f })
                display.mouseDrag (event (from + by * t, from, mods));
            display.mouseUp (event (from + by, from, mods));
        }

        void click (int band, juce::ModifierKeys mods = kLeft)
        {
            const auto at = display.getDotPosition (band);
            display.mouseDown (event (at, at, mods));
            display.mouseUp (event (at, at, mods));
        }

        void doubleClick (juce::Point<float> at)
        {
            display.mouseDown (event (at, at, kLeft));
            display.mouseUp (event (at, at, kLeft));
            display.mouseDown (event (at, at, kLeft, 2));
            display.mouseDoubleClick (event (at, at, kLeft, 2));
            display.mouseUp (event (at, at, kLeft, 2));
        }

        void wheel (juce::Point<float> at, float delta, juce::ModifierKeys mods = {})
        {
            display.mouseWheelMove (event (at, at, mods), { 0.0f, delta, false, false, false });
        }

        bool press (int key, juce::ModifierKeys mods = {}) { return display.keyPressed (juce::KeyPress (key, mods, 0)); }
        bool undo() { return p.getUndoManager().undo(); }

        juce::TextEditor* valueEditor() const { return dynamic_cast<juce::TextEditor*> (display.findChildWithID ("sc.value")); }

        void type (const juce::String& text)
        {
            valueEditor()->setText (text, false);
            valueEditor()->onReturnKey();
        }

        AdvancedCompressorProcessor p;
        SidechainEQDisplay display { p };
        Editor bands { p.getAPVTS(), p.getParameterUndo() };
    };

    const auto kCmdKey = juce::ModifierKeys (juce::ModifierKeys::commandModifier);
    using Bands = std::vector<int>;
}

class SidechainGraphTests : public juce::UnitTest
{
public:
    SidechainGraphTests() : juce::UnitTest ("Sidechain graph", "AdvancedCompressor") {}

    void runTest() override
    {
        // Leave the clipboard of whoever runs the tests as it was
        const auto clipboard = juce::SystemClipboard::getTextFromClipboard();
        testSelection();
        testDragging();
        testWheelAndKeys();
        testTyping();
        testClipboard();
        juce::SystemClipboard::copyTextToClipboard (clipboard);
    }

private:
    void expectBand (const Band& actual, const Band& expected, const juce::String& what)
    {
        expect (actual.on == expected.on && actual.shape == expected.shape && actual.slope == expected.slope
                    && actual.channel == expected.channel, what);
        expectWithinAbsoluteError (actual.freq / expected.freq, 1.0f, 0.002f, what);
        expectWithinAbsoluteError (actual.gain, expected.gain, 0.06f, what);
        expectWithinAbsoluteError (actual.q / expected.q, 1.0f, 0.01f, what);
    }

    void testSelection()
    {
        beginTest ("Clicks and the box select bands");
        Graph g;
        g.click (3);
        expect (g.display.getSelectedBands() == Bands { 3 });
        g.click (2, kCmd);
        g.click (4, kShift);
        expect (g.display.getSelectedBands() == Bands { 2, 3, 4 });
        expectEquals (g.display.getSelectedBand(), 3);
        g.click (3, kCmd);
        expect (g.display.getSelectedBands() == Bands { 2, 4 });
        expect (g.display.getSelectedBand() != 3, "the focus stays inside the selection");
        g.click (4);
        expect (g.display.getSelectedBands() == Bands { 4 }, "a click on one of several keeps only that one");
        g.click (4, kCmd);
        expect (g.display.getSelectedBands() == Bands { 4 }, "one band always has the focus");

        // Around the two bells
        const auto a = g.display.getDotPosition (2), b = g.display.getDotPosition (3);
        g.drag ({ a.x - 20.0f, 20.0f }, { b.x - a.x + 40.0f, 270.0f });
        expect (g.display.getSelectedBands() == Bands { 2, 3 });
        g.press ('A', kCmdKey);
        expect (g.display.getSelectedBands() == Bands { 0, 2, 3, 4 });
        g.press (juce::KeyPress::escapeKey);
        expectEquals ((int) g.display.getSelectedBands().size(), 1);
        expect (! g.p.getUndoManager().canUndo(), "selecting changes nothing");
    }

    void testDragging()
    {
        beginTest ("Dragging one of several bands moves all, as one undo step");
        {
            Graph g;
            g.display.selectBands ({ 0, 2, 3 });
            const auto before = std::array { g.bands.get (0), g.bands.get (2), g.bands.get (3) };
            const float octave = (float) g.display.getWidth() / std::log2 (Constants::kMaxFrequency / Constants::kMinFrequency);
            const float threeDb = 300.0f * 3.0f / 36.0f;
            g.drag (g.display.getDotPosition (2), { octave, -threeDb });
            int i = 0;
            for (int band : { 0, 2, 3 })
            {
                auto expected = before[(size_t) i++];
                expected.freq *= 2.0f;
                if (expected.shape == Band::Bell)
                    expected.gain += 3.0f;
                expectBand (g.bands.get (band), expected, "band " + juce::String (band));
            }
            expect (g.undo());
            i = 0;
            for (int band : { 0, 2, 3 })
                expectBand (g.bands.get (band), before[(size_t) i++], "undone, band " + juce::String (band));
            expect (! g.p.getUndoManager().canUndo(), "one step");
        }

        beginTest ("Shift is fine, Alt keeps to one direction, Cmd changes the Q");
        {
            Graph g;
            const auto before = g.bands.get (2);
            const auto dot = g.display.getDotPosition (2);
            g.drag (dot, { 0.0f, -100.0f }, kShift);
            expectWithinAbsoluteError (g.bands.get (2).gain, before.gain + 12.0f * 0.15f, 0.06f);
            g.undo();
            g.press (juce::KeyPress::escapeKey);
            g.drag (dot, { 10.0f, -50.0f }, kAlt);
            expectWithinAbsoluteError (g.bands.get (2).freq, before.freq, 1.0f);
            expectWithinAbsoluteError (g.bands.get (2).gain, before.gain + 6.0f, 0.06f);
            expect (g.bands.get (2).on, "an Alt-drag is not an Alt-click");
            g.undo();
            g.drag (dot, { 0.0f, -100.0f }, kCmd);
            expectWithinAbsoluteError (g.bands.get (2).q, 2.0f * before.q, 0.02f);
            expectWithinAbsoluteError (g.bands.get (2).gain, before.gain, 0.01f);
        }

        beginTest ("Alt-click switches all selected bands, Cmd-Alt-click changes the shape");
        {
            Graph g;
            g.display.selectBands ({ 2, 3 });
            g.click (3, kAlt);
            expect (! g.bands.get (2).on && ! g.bands.get (3).on && g.bands.get (4).on);
            expect (g.display.getSelectedBands() == Bands { 2, 3 });
            g.click (3, kAlt);
            expect (g.bands.get (2).on && g.bands.get (3).on);
            g.click (3, kCmd.withFlags (juce::ModifierKeys::altModifier));
            expectEquals (g.bands.get (2).shape, (int) Band::LowShelf);
            expectEquals (g.bands.get (3).shape, (int) Band::LowShelf);
        }
    }

    void testWheelAndKeys()
    {
        beginTest ("Wheel: Q, slope and gain of the selection");
        {
            Graph g;
            g.display.selectBands ({ 0, 2, 3 });
            g.wheel (g.display.getDotPosition (2), 0.5f);
            expectWithinAbsoluteError (g.bands.get (2).q, 2.0f, 0.02f);
            expectWithinAbsoluteError (g.bands.get (3).q, 4.0f, 0.04f);
            expectEquals (g.bands.get (0).slope, 1, "the wheel on a bell leaves the slope alone");
            g.wheel (g.display.getDotPosition (2), 1.0f, kCmdKey);
            expectWithinAbsoluteError (g.bands.get (2).gain, -3.0f, 0.06f);
            expectWithinAbsoluteError (g.bands.get (3).gain, 7.0f, 0.06f);
            g.display.selectBand (0);
            g.wheel (g.display.getDotPosition (0), 0.2f);
            expectEquals (g.bands.get (0).slope, 2);
            for (int i = 0; i < 5; ++i)
                g.wheel (g.display.getDotPosition (0), 0.02f);
            expectEquals (g.bands.get (0).slope, 2, "small moves of a trackpad add up to a step");
            g.wheel (g.display.getDotPosition (0), 0.03f);
            expectEquals (g.bands.get (0).slope, 3);
        }

        beginTest ("Arrow keys and Delete");
        {
            Graph g;
            g.display.selectBands ({ 2, 3 });
            g.press (juce::KeyPress::upKey);
            expectWithinAbsoluteError (g.bands.get (2).gain, -5.5f, 0.06f);
            expectWithinAbsoluteError (g.bands.get (3).gain, 4.5f, 0.06f);
            g.press (juce::KeyPress::rightKey);
            expectWithinAbsoluteError (g.bands.get (2).freq, 500.0f * std::exp2 (1.0f / 12.0f), 1.0f);
            g.press (juce::KeyPress::downKey, kCmdKey);
            expectWithinAbsoluteError (g.bands.get (3).q, 2.0f / 1.1f, 0.02f);
            g.press (juce::KeyPress::deleteKey);
            expect (! g.bands.get (2).on && ! g.bands.get (3).on);
            expect (g.undo());
            expect (g.bands.get (2).on && g.bands.get (3).on, "one step");
        }
    }

    void testTyping()
    {
        beginTest ("Double-click on a dot types values, Tab goes on");
        {
            Graph g;
            g.doubleClick (g.display.getDotPosition (3));
            auto* editor = g.valueEditor();
            expect (editor != nullptr);
            expectEquals (editor->getText(), juce::String ("2000 Hz"));
            editor->setText ("1.5k", false);
            expect (editor->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)));
            expectWithinAbsoluteError (g.bands.get (3).freq, 1500.0f, 1.0f);
            expectEquals (g.valueEditor()->getText(), juce::String ("4.0 dB"));
            g.valueEditor()->setText ("-7", false);
            expect (g.valueEditor()->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)));
            expectWithinAbsoluteError (g.bands.get (3).gain, -7.0f, 0.05f);
            g.type ("3.5");
            expectWithinAbsoluteError (g.bands.get (3).q, 3.5f, 0.02f);
            expect (g.valueEditor() == nullptr);

            g.press (juce::KeyPress::returnKey);
            g.valueEditor()->setText ("300", false);
            g.valueEditor()->onEscapeKey();
            expectWithinAbsoluteError (g.bands.get (3).freq, 1500.0f, 1.0f, "Escape leaves the value");
            g.bands.set (3, Editor::freq, 1500.4f);
            g.press (juce::KeyPress::returnKey);
            expectEquals (g.valueEditor()->getText(), juce::String ("1500 Hz"));
            g.valueEditor()->onReturnKey();
            expectWithinAbsoluteError (g.bands.get (3).freq, 1500.4f, 0.05f, "untouched text does not round the value");
            g.press (juce::KeyPress::returnKey);
            g.type ("loud");
            expectWithinAbsoluteError (g.bands.get (3).freq, 1500.0f, 1.0f, "nonsense leaves the value");
        }

        beginTest ("Double-click elsewhere still adds a band");
        {
            Graph g;
            g.doubleClick ({ 300.0f, 100.0f });
            const int added = g.display.getSelectedBand();
            expect (added == 1 || added == 5);
            expect (g.bands.get (added).on);
            expectEquals (g.bands.get (added).shape, (int) Band::Bell);
            expect (g.undo());
            expect (g.bands.isUnused (added));
            expect (! g.p.getUndoManager().canUndo(), "one step");
        }

        beginTest ("Frequencies as text");
        const std::pair<const char*, float> texts[] = { { "100", 100.0f }, { "2k", 2000.0f }, { "2.5 kHz", 2500.0f }, { " 80hz ", 80.0f },
                                                        { "A4", 440.0f }, { "a3", 220.0f }, { "C4", 261.63f }, { "C#4", 277.18f }, { "Bb3", 233.08f },
                                                        { "", 0.0f }, { "k", 0.0f }, { "h4", 0.0f }, { "A", 0.0f }, { "12 dB", 0.0f } };
        for (const auto& [text, freq] : texts)
            expectWithinAbsoluteError (Editor::parseFrequency (text), freq, 0.01f, text);
    }

    void testClipboard()
    {
        beginTest ("Copy and paste into another instance");
        {
            Graph a;
            a.display.selectBands ({ 2, 3 });
            expect (a.press ('C', kCmdKey));

            AdvancedCompressorProcessor other;
            SidechainEQDisplay display { other };
            display.setSize (600, 300);
            Editor bands { other.getAPVTS(), other.getParameterUndo() };
            expect (display.keyPressed (juce::KeyPress ('V', kCmdKey, 0)));
            const auto pasted = display.getSelectedBands();
            expectEquals ((int) pasted.size(), 2);
            expectBand (bands.get (pasted[0]), a.bands.get (2), "first");
            expectBand (bands.get (pasted[1]), a.bands.get (3), "second");
            expect (other.getUndoManager().undo());
            expect (! other.getUndoManager().canUndo(), "one step");
        }

        beginTest ("Bands without room are left out, used ones stay");
        {
            Graph g;
            g.display.selectBands ({ 0, 2, 3, 4 });
            const auto before = std::array { g.bands.get (0), g.bands.get (2), g.bands.get (3), g.bands.get (4) };
            g.press ('C', kCmdKey);
            g.press ('V', kCmdKey);
            expect (g.display.getSelectedBands() == Bands { 1, 5 });
            int i = 0;
            for (int band : { 0, 2, 3, 4 })
                expectBand (g.bands.get (band), before[(size_t) i++], "band " + juce::String (band));
            expect (g.press ('V', kCmdKey), "nothing free: nothing happens");
        }

        beginTest ("Other text on the clipboard is not pasted");
        {
            Graph g;
            for (auto* text : { "hello", "AdvancedCompressorSidechainBands:", "AdvancedCompressorSidechainBands:[1, {\"freq\": 1e99}, null]" })
            {
                g.bands.addFromText (text);
                g.bands.replaceFromText (2, text);
                expect (std::isfinite (g.bands.get (2).freq) && g.bands.get (2).freq <= 20000.0f);
            }
            juce::SystemClipboard::copyTextToClipboard ("hello");
            expect (! g.press ('V', kCmdKey));
        }
    }
};

static SidechainGraphTests sidechainGraphTests;
