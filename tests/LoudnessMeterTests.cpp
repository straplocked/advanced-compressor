/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// Loudness meter against EBU Tech 3341 minimum-requirement cases.

#include <juce_core/juce_core.h>
#include "metering/LoudnessMeter.h"

namespace
{
    struct Segment { double dBFS; double seconds; };

    // Stereo 1 kHz sine segments in blocks of `block`; returns the meter.
    void run (LoudnessMeter& m, double sr, std::initializer_list<Segment> segs, int block = 512)
    {
        m.prepare (sr, 2);
        std::vector<float> l ((size_t) block), r ((size_t) block);
        long long n = 0;
        for (auto s : segs)
        {
            const double amp = std::pow (10.0, s.dBFS / 20.0);
            long long remaining = (long long) std::llround (s.seconds * sr);
            while (remaining > 0)
            {
                const int len = (int) std::min<long long> (block, remaining);
                for (int i = 0; i < len; ++i)
                    l[(size_t) i] = r[(size_t) i] = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) (n + i) / sr));
                const float* ptrs[2] = { l.data(), r.data() };
                m.pushBlock (ptrs, 2, len);
                n += len;
                remaining -= len;
            }
        }
    }
}

class LoudnessMeterTests : public juce::UnitTest
{
public:
    LoudnessMeterTests() : juce::UnitTest ("Loudness meter", "AdvancedCompressor") {}

    void runTest() override
    {
        beginTest ("EBU Tech 3341 case 1/2: stereo 1 kHz at -23 and -33 dBFS read -23 and -33 LUFS (M, S, I)");
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            for (double level : { -23.0, -33.0 })
            {
                LoudnessMeter m;
                run (m, sr, { { level, 20.0 } });
                expectWithinAbsoluteError (m.getMomentaryLUFS(), level, 0.1, "M @ " + juce::String (sr));
                expectWithinAbsoluteError (m.getShortTermLUFS(), level, 0.1, "S @ " + juce::String (sr));
                expectWithinAbsoluteError (m.getIntegratedLUFS(), level, 0.1, "I @ " + juce::String (sr));
            }
        }

        beginTest ("EBU Tech 3341 case 3: relative gate (-36 / -23 / -36 dBFS) integrates to -23 LUFS");
        {
            LoudnessMeter m;
            run (m, 48000.0, { { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 } });
            logMessage ("I = " + juce::String (m.getIntegratedLUFS(), 2));
            expectWithinAbsoluteError (m.getIntegratedLUFS(), -23.0, 0.1);
        }

        beginTest ("EBU Tech 3341 case 4: absolute + relative gate (-72/-36/-23/-36/-72) integrates to -23 LUFS");
        {
            LoudnessMeter m;
            run (m, 48000.0, { { -72.0, 10.0 }, { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 }, { -72.0, 10.0 } }, 37);
            logMessage ("I = " + juce::String (m.getIntegratedLUFS(), 2));
            expectWithinAbsoluteError (m.getIntegratedLUFS(), -23.0, 0.1);
        }

        beginTest ("Momentary follows a level step within 400 ms; silence reads the floor");
        {
            LoudnessMeter m;
            run (m, 48000.0, { { -36.0, 5.0 }, { -20.0, 0.5 } });
            expectWithinAbsoluteError (m.getMomentaryLUFS(), -20.0, 0.1);

            LoudnessMeter quiet;
            run (quiet, 48000.0, { { -10000.0, 5.0 } });   // amplitude 0
            expectEquals (quiet.getMomentaryLUFS(), -100.0);
            expectEquals (quiet.getIntegratedLUFS(), -100.0);
        }

        beginTest ("0 dBFS stereo 1 kHz sine reads 0.0 LUFS (K-weighting gain at 1 kHz cancels the -0.691 offset)");
        {
            LoudnessMeter full;
            run (full, 48000.0, { { 0.0, 3.5 } });
            expectWithinAbsoluteError (full.getShortTermLUFS(), 0.0, 0.02);
        }

        beginTest ("Block size does not change the result");
        {
            LoudnessMeter a, b;
            run (a, 48000.0, { { -30.0, 4.0 }, { -18.0, 4.0 } }, 1);
            run (b, 48000.0, { { -30.0, 4.0 }, { -18.0, 4.0 } }, 4096);
            expectWithinAbsoluteError (a.getShortTermLUFS(), b.getShortTermLUFS(), 1.0e-6);
            expectWithinAbsoluteError (a.getIntegratedLUFS(), b.getIntegratedLUFS(), 1.0e-6);
        }
    }
};

static LoudnessMeterTests loudnessMeterTests;
