/*
 * Advanced Compressor - Open-source dynamic range compressor plugin
 * Copyright (C) 2024-2026 Advanced Compressor contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Runs the shared conformance tests (pfs-core/test) on this plugin.
 */

#define PFS_TEST_IMPLEMENTATION 1
#include <pfs_test/pfs_test.h>
#include <pfs_test/TrackLink.h>
#include "PluginProcessor.h"
#include "parameters/ParameterIDs.h"

namespace
{
    using juce::AudioProcessor;
    using pfs::test::setParam;

    pfs::test::Config makeConfig()
    {
        pfs::test::Config c;
        c.category = "AdvancedCompressor";
        c.create = [] { return std::make_unique<AdvancedCompressorProcessor>(); };

        // Ratio 1:1 never changes the gain.
        auto neutral = [] (float lookaheadMs, int oversampling)
        {
            return [=] (AudioProcessor& p)
            {
                setParam (p, ParamIDs::kRatio, 1.0f);
                setParam (p, ParamIDs::kLookahead, lookaheadMs);
                setParam (p, ParamIDs::kOversample, (float) oversampling);
            };
        };
        c.neutral = { { "no latency", neutral (0.0f, 0) },
                      { "lookahead 5 ms", neutral (5.0f, 0) },
                      { "oversampling 4x", neutral (0.0f, 2) },
                      { "lookahead 5 ms + 32x", neutral (5.0f, 5) } };

        auto working = [] (int style, float mix)
        {
            return [=] (AudioProcessor& p)
            {
                setParam (p, ParamIDs::kThreshold, -30.0f);
                setParam (p, ParamIDs::kRatio, 6.0f);
                setParam (p, ParamIDs::kCompStyle, (float) style);
                setParam (p, ParamIDs::kMix, mix);
            };
        };
        c.busy = { { "clean", working (0, 100.0f) },
                   { "classic (feedback), mix 50%", working (1, 50.0f) },
                   { "opto", working (2, 100.0f) },
                   { "TTM", working (13, 100.0f) },
                   { "tube + sidechain EQ + 4x", [=] (AudioProcessor& p)
                   {
                       working (0, 100.0f) (p);
                       setParam (p, ParamIDs::kCharMode, 1.0f);
                       setParam (p, ParamIDs::kCharDrive, 12.0f);
                       setParam (p, ParamIDs::kSCLCOn, 1.0f);
                       setParam (p, ParamIDs::kOversample, 2.0f);
                       setParam (p, ParamIDs::kLookahead, 2.0f);
                   } } };

        c.sweepBase = working (0, 100.0f);
        // Attack jumps to its 5 microsecond minimum here: gain reduction then
        // lands within a sample, as asked. The rest are switches that change
        // what you hear at once, like in Pro-C.
        c.mayClick = { ParamIDs::kAttack, ParamIDs::kCompStyle, ParamIDs::kDelta, ParamIDs::kSCAudition, ParamIDs::kSCExternal,
                       ParamIDs::kMIDITrigger, ParamIDs::kHostSync, ParamIDs::kSyncDiv, ParamIDs::kSyncShape,
                       ParamIDs::kCharMode, ParamIDs::kStereoMode, ParamIDs::kAutoGain, ParamIDs::kAutoThresh,
                       ParamIDs::kSCLCOn, ParamIDs::kSCHCOn, ParamIDs::kSCLSOn, ParamIDs::kSCHSOn,
                       ParamIDs::kSCLCSlope, ParamIDs::kSCHCSlope };
        pfs::test::addFactoryPresets<AdvancedCompressorProcessor> (c);
        return c;
    }
}

static pfs::test::ConformanceTests conformanceTests (makeConfig());
static pfs::test::TrackLinkTests<AdvancedCompressorProcessor> trackLinkTests ("AdvancedCompressor");
